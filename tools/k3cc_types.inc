/* SPDX-License-Identifier: EUPL-1.2 */
static bool parse_static_assertion_if_present(void);
/* Native word types. No host size, address width or binary integer ABI leaks
 * into this table. Qualifiers belong to each declarator level, not its name. */
#define MAX_TYPES 4096
#define MAX_ALIASES 256
#define T_CONST 1u
#define T_VOLATILE 2u

enum type_kind { TY_INVALID, TY_WORD, TY_UNSIGNED_WORD, TY_CHAR, TY_UCHAR, TY_SHORT, TY_USHORT, TY_BOOL, TY_VOID, TY_POINTER, TY_ARRAY, TY_FUNCTION, TY_ENUM, TY_STRUCT };
typedef struct { enum type_kind kind; int base, count; unsigned qualifiers; } native_type;
/* Keep indices stable even when a nested declarator interns more types.
 * Kernel records, qualified aliases, arrays and pointers share a separate
 * descriptor pool bounded by the existing sectioned field budget. */
static native_type g_flat_types[MAX_TYPES] = {{TY_INVALID,0,0,0},{TY_WORD,0,0,0},{TY_VOID,0,0,0},
    {TY_CHAR,0,0,0},{TY_UCHAR,0,0,0},{TY_BOOL,0,0,0},{TY_UNSIGNED_WORD,0,0,0}};
static native_type *g_types=g_flat_types;
static int g_type_count=7;
static int g_type_limit=MAX_TYPES;

static bool prepare_section_types(void)
{
    if(!g_sections) return true;
    native_type *pool=calloc(FIELD_BUDGET,sizeof(*pool));
    if(!pool) return false;
    memcpy(pool,g_flat_types,(size_t)g_type_count*sizeof(*pool));
    g_types=pool;
    g_type_limit=FIELD_BUDGET;
    return true;
}
typedef struct { char name[MAX_IDENT]; int type; } type_alias;
static type_alias *g_aliases;
static int g_alias_capacity;

typedef struct { int result,count,parameters[MAX_ARGS]; bool variadic; } native_signature;
static native_signature g_signatures[MAX_FUNCTIONS];
static int g_signature_count;
static int g_alias_count;
#define MAX_ENUMS 128
#define MAX_ENUM_VALUES 2048
typedef struct { char name[MAX_IDENT];bool complete; } enum_tag;
typedef struct { char name[MAX_IDENT];int64_t value; } enum_constant;
static enum_tag *g_enums;
static int g_enum_capacity;
static enum_constant *g_enum_values;
static int g_enum_value_capacity;
static void free_type_names(void)
{
    if(g_types!=g_flat_types) free(g_types);
    free(g_aliases);free(g_enums);free(g_enum_values);
}
static int g_enum_count,g_enum_value_count;
static int find_enum_value(const char *name)
{
    for(int i=g_enum_value_count-1;i>=0;i--) if(strcmp(g_enum_values[i].name,name)==0) return i;
    return -1;
}
static int find_enum_tag(const char *name)
{
    for(int i=0;i<g_enum_count;i++) if(g_enums[i].name[0] && strcmp(g_enums[i].name,name)==0) return i;
    return -1;
}
static int parse_enum_specifier(void);
static int parse_typeof_type(void);
static int64_t parse_integer_constant_expression(const char *what,int *type);
static int g_current_return_type=1;
static bool g_current_variadic;
static int g_current_named_count;
static int g_va_record_type;
static int g_last_expression_type=1;

static void type_error(const char *message)
{
    fprintf(stderr,"k3cc:%d: error: %s\n",cur_tok()->line,message);
    exit(1);
}
static int intern_type(enum type_kind kind,int base,int count,unsigned qualifiers)
{
    for(int i=1;i<g_type_count;i++)
        if(g_types[i].kind==kind && g_types[i].base==base && g_types[i].count==count &&
           g_types[i].qualifiers==qualifiers) return i;
    if(g_type_count==g_type_limit) type_error("native type table exhausted");
    g_types[g_type_count]=(native_type){kind,base,count,qualifiers};
    return g_type_count++;
}
static int qualify_type(int type,unsigned qualifiers)
{
    native_type t=g_types[type];
    if(t.kind==TY_ARRAY) return intern_type(TY_ARRAY,qualify_type(t.base,qualifiers),t.count,t.qualifiers);
    return intern_type(t.kind,t.base,t.count,t.qualifiers|qualifiers);
}
static int unqualified_type(int type)
{
    native_type t=g_types[type];
    return intern_type(t.kind,t.base,t.count,0);
}
static int pointer_type(int base) { return intern_type(TY_POINTER,base,0,0); }
static bool type_is_integer(int type)
{
    enum type_kind k=g_types[type].kind;
    return k==TY_WORD || k==TY_UNSIGNED_WORD || k==TY_ENUM || k==TY_CHAR || k==TY_UCHAR || k==TY_SHORT || k==TY_USHORT || k==TY_BOOL;
}
static bool type_is_unsigned_word(int type) { return g_types[type].kind==TY_UNSIGNED_WORD; }
static int integer_result_type(int a,int b)
{
    int rank=g_types[a].count>g_types[b].count ? g_types[a].count : g_types[b].count;
    return intern_type(type_is_unsigned_word(a) || type_is_unsigned_word(b) ? TY_UNSIGNED_WORD : TY_WORD,0,rank,0);
}
static int integer_promotion_type(int type)
{
    enum type_kind k=g_types[type].kind;
    return k==TY_CHAR || k==TY_UCHAR || k==TY_SHORT || k==TY_USHORT || k==TY_BOOL || k==TY_ENUM ? 1 : type;
}
static bool type_is_pointer(int type) { return g_types[type].kind==TY_POINTER; }
static int decay_type(int type)
{
    if(g_types[type].kind==TY_ARRAY) return pointer_type(g_types[type].base);
    if(g_types[type].kind==TY_FUNCTION) return pointer_type(type);
    return unqualified_type(type);
}
/* Kernel records can be much larger than a flat program record.
 * Share the existing translation-unit budget among records on demand. */
static int new_record(void)
{
    /* Every record needs a distinct type. Keep the descriptors stable
     * through nested declarations, including incomplete forward tags. */
    int limit=g_sections ? MAX_TYPES : MAX_STRUCTS;
    if(g_struct_count==limit) type_error("too many aggregate definitions");
    if(!g_structs) {
        g_structs=calloc((size_t)limit,sizeof(*g_structs));
        if(!g_structs) type_error("cannot allocate aggregate table");
    }
    return g_struct_count++;
}

static void reserve_field(struct_def *record)
{
    if(record->field_count<record->field_capacity) return;
    int limit=g_sections ? K3_MAX_WORDS : MAX_FIELDS;
    int available=FIELD_BUDGET-g_field_capacity;
    int capacity=record->field_capacity ? record->field_capacity*2 : 8;
    if(capacity>limit) capacity=limit;
    if(capacity-record->field_capacity>available) capacity=record->field_capacity+available;
    if(capacity<=record->field_capacity) type_error("too many aggregate fields");
    field_def *fields=realloc(record->fields,(size_t)capacity*sizeof(*fields));
    if(!fields) type_error("cannot allocate aggregate field metadata");
    record->fields=fields;
    g_field_capacity+=capacity-record->field_capacity;
    record->field_capacity=capacity;
}

static int type_words(int type)
{
    native_type t=g_types[type];
    if(t.kind==TY_ENUM && !g_enums[t.base].complete) type_error("incomplete enum has no object size");
    if(type_is_integer(type) || t.kind==TY_POINTER) return 1;
    if(t.kind==TY_STRUCT) {
        if(!g_structs[t.base].complete) type_error("incomplete struct has no object size");
        return g_structs[t.base].total_size;
    }
    if(t.kind==TY_ARRAY) {
        int size=type_words(t.base);
        /* A sectioned zero-fill array needs no initializer pool. Keep the
         * existing stack, record and initialized-data checks at allocation. */
        int limit=g_sections ? K3_STATIC_LAYOUT_WORDS : K3_MAX_WORDS;
        if(t.count<=0 || size>limit/t.count) type_error("array exceeds compiler capacity");
        return size*t.count;
    }
    type_error("sizeof incomplete type or invalid object type");
    return 0;
}
static bool type_signature_equal(int first,int second)
{
    first=unqualified_type(first);second=unqualified_type(second);
    return first==second;
}
static bool type_assignable(int destination,int source)
{
    destination=decay_type(destination);source=decay_type(source);
    native_type d=g_types[destination],s=g_types[source];
    if(d.kind==TY_VOID || s.kind==TY_VOID) return d.kind==s.kind;
    if(d.kind==TY_STRUCT || s.kind==TY_STRUCT) return false;
    if(type_is_integer(destination) && type_is_integer(source)) return true;
    /* Preserve the existing explicit word-address profile's implicit native
     * word/pointer interchange. This is not ISO C integer/pointer typing. */
    if((type_is_integer(destination) && s.kind==TY_POINTER) || (d.kind==TY_POINTER && type_is_integer(source))) return true;
    if(d.kind!=TY_POINTER || s.kind!=TY_POINTER) return false;
    native_type db=g_types[d.base],sb=g_types[s.base];
    if((sb.qualifiers & ~db.qualifiers)!=0) return false;
    if(db.kind==TY_VOID || sb.kind==TY_VOID) return true;
    /* Historical native word views may inspect a struct's contiguous cells.
     * Preserve qualification checks above and do not generalize this to T**. */
    if((db.kind==TY_WORD && (sb.kind==TY_STRUCT || type_is_integer(s.base))) ||
       (sb.kind==TY_WORD && (db.kind==TY_STRUCT || type_is_integer(d.base)))) {
        bool ds= db.kind==TY_WORD || db.kind==TY_CHAR || db.kind==TY_SHORT;
        bool ss= sb.kind==TY_WORD || sb.kind==TY_CHAR || sb.kind==TY_SHORT;
        bool du= db.kind==TY_UNSIGNED_WORD || db.kind==TY_UCHAR || db.kind==TY_USHORT;
        bool su= sb.kind==TY_UNSIGNED_WORD || sb.kind==TY_UCHAR || sb.kind==TY_USHORT;
        if((ds && su) || (ss && du)) native_diagnostic("pointer-sign",cur_tok()->line,"native word-view pointer conversion changes integer signedness");
        return true;
    }
    /* Only the immediate referent may gain qualifiers. Allowing T** to become
     * const T** would let a caller overwrite a pointer to immutable storage. */
    return unqualified_type(d.base)==unqualified_type(s.base);
}
static int find_alias(const char *name)
{
    for(int i=0;i<g_alias_count;i++) if(strcmp(g_aliases[i].name,name)==0) return i;
    return -1;
}
/* va_list is an array of one opaque, three-word native cursor record.
 * It decays when passed to a helper, while va_copy creates an independent cursor. */
static int native_va_type(void)
{
    if(!g_va_record_type) {
        int si=new_record();
        g_structs[si]=(struct_def){.complete=true,.total_size=3};
        snprintf(g_structs[si].name,MAX_IDENT,".native.va.cursor");
        g_va_record_type=intern_type(TY_STRUCT,si,0,0);
    }
    return intern_type(TY_ARRAY,g_va_record_type,1,0);
}
static bool is_type_start(void)
{
    token_type k=cur_tok()->type;
    return k==TOK_ENUM || k==TOK_TYPEOF || k==TOK_CHAR || k==TOK_SHORT || k==TOK_UNSIGNED || k==TOK_SIGNED || k==TOK_LONG || k==TOK_BOOL || k==TOK_INT || k==TOK_VOID || k==TOK_STRUCT || k==TOK_UNION || k==TOK_CONST || k==TOK_VOLATILE ||
           (k==TOK_IDENT && (find_alias(cur_tok()->text)>=0 || strcmp(cur_tok()->text,"__builtin_va_list")==0));
}
static unsigned parse_qualifiers(void)
{
    unsigned q=0;
    while(cur_tok()->type==TOK_CONST || cur_tok()->type==TOK_VOLATILE) {
        q|=cur_tok()->type==TOK_CONST ? T_CONST : T_VOLATILE;
        advance_tok();
    }
    return q;
}
static int function_type(int result,int count,const int *parameters,bool variadic)
{
    int signature=-1;
    for(int i=0;i<g_signature_count;i++) {
        native_signature *candidate=&g_signatures[i];
        if(candidate->result!=unqualified_type(result) || candidate->count!=count || candidate->variadic!=variadic) continue;
        bool same=true;
        for(int a=0;a<count;a++) if(candidate->parameters[a]!=unqualified_type(parameters[a])) same=false;
        if(same) { signature=i;break; }
    }
    if(signature<0) {
        if(g_signature_count==MAX_FUNCTIONS) type_error("too many function signatures");
        signature=g_signature_count++;
        g_signatures[signature]=(native_signature){.result=unqualified_type(result),.count=count,.variadic=variadic};
        for(int a=0;a<count;a++) g_signatures[signature].parameters[a]=unqualified_type(parameters[a]);
    }
    return intern_type(TY_FUNCTION,signature,0,0);
}
static int declared_function_type(int index)
{
    function_symbol *f=&g_functions[index];
    return function_type(f->result_type,f->arity,f->parameter_types,f->variadic);
}
/* Native objects already have word alignment and no inter-field padding.
 * Accept only attributes whose actual layout is implemented. */
static void parse_word_layout_attributes(void)
{
    while(cur_tok()->type==TOK_IDENT &&
          (strcmp(cur_tok()->text,"__attribute__")==0 || strcmp(cur_tok()->text,"__attribute")==0)) {
        /* The external declarator owns placement and function contracts.
         * Keep layout handling here, including unsupported layout errors. */
        if(g_token_pos+3<g_token_count &&
           (g_tokens[g_token_pos+3].type==TOK_IDENT || g_tokens[g_token_pos+3].type==TOK_CONST)) {
            const char *name=g_tokens[g_token_pos+3].text;
            if(!strcmp(name,"unused") || !strcmp(name,"__unused__") ||
               !strcmp(name,"weak") || !strcmp(name,"__weak__") ||
               !strcmp(name,"noinline") || !strcmp(name,"__noinline__") ||
               !strcmp(name,"no_instrument_function") || !strcmp(name,"__no_instrument_function__") ||
               !strcmp(name,"const") || !strcmp(name,"__const__") ||
               !strcmp(name,"pure") || !strcmp(name,"__pure__") ||
               !strcmp(name,"alloc_size") || !strcmp(name,"__alloc_size__") ||
               !strcmp(name,"nonnull") || !strcmp(name,"__nonnull__") ||
               !strcmp(name,"section") || !strcmp(name,"__section__") ||
               !strcmp(name,"warn_unused_result") || !strcmp(name,"__warn_unused_result__") ||
               !strcmp(name,"cold") || !strcmp(name,"__cold__") ||
               !strcmp(name,"noreturn") || !strcmp(name,"__noreturn__") ||
               !strcmp(name,"format") || !strcmp(name,"__format__")) return;
        }
        advance_tok();expect_tok(TOK_LPAREN,"'(' after attribute");
        expect_tok(TOK_LPAREN,"'(' before attribute list");
        do {
            token *name=cur_tok();expect_tok(TOK_IDENT,"native layout attribute");
            if(strcmp(name->text,"aligned")==0 || strcmp(name->text,"__aligned__")==0) {
                expect_tok(TOK_LPAREN,"'(' after aligned");int type;
                int64_t alignment=parse_integer_constant_expression("native word alignment",&type);
                expect_tok(TOK_RPAREN,"')' after alignment");
                if(alignment!=1) type_error("only one-word aligned attributes are implemented");
            } else if(strcmp(name->text,"packed")!=0 && strcmp(name->text,"__packed__")!=0)
                type_error("unsupported native layout attribute");
        } while(match_tok(TOK_COMMA));
        expect_tok(TOK_RPAREN,"')' after attribute list");
        expect_tok(TOK_RPAREN,"')' after attribute");
    }
}
static int parse_type_specifier(void);
static int parse_pointer_declarator(int type)
{
    int depth=0;
    while(match_tok(TOK_STAR)) {
        if(++depth>32) type_error("pointer declarator is too deep");
        type=qualify_type(pointer_type(type),parse_qualifiers());
    }
    return type;
}
static int parse_array_declarator_mode(int type,bool allow_incomplete_outer)
{
    int counts[16],depth=0;
    while(match_tok(TOK_LBRACKET)) {
        if(g_types[type].kind==TY_VOID) type_error("array element cannot have void type");
        if(g_types[type].kind==TY_ARRAY && !g_types[type].count)
            type_error("array element cannot have incomplete array type");
        if(depth==16) type_error("array declarator is too deep");
        int bound_type;
        int64_t bound;
        if(allow_incomplete_outer && depth==0 && cur_tok()->type==TOK_RBRACKET) bound=0;
        else {
            bound=parse_integer_constant_expression("array bound",&bound_type);
            if(bound<=0 || bound>(g_sections ? K3_STATIC_LAYOUT_WORDS : K3_MAX_WORDS)) type_error("array size must be a positive constant within compiler capacity");
        }
        counts[depth++]=(int)bound;
        expect_tok(TOK_RBRACKET,"']' after array size");
    }
    while(depth) type=intern_type(TY_ARRAY,type,counts[--depth],0);
    return type;
}
static int parse_array_declarator(int type) { return parse_array_declarator_mode(type,false); }
static int parse_declarator_head(int base,token **name,bool abstract);
static int function_type_suffix(int result)
{
    if(!type_is_integer(result) && g_types[result].kind!=TY_POINTER && g_types[result].kind!=TY_VOID && g_types[result].kind!=TY_STRUCT)
        type_error("invalid function signature result type");
    expect_tok(TOK_LPAREN,"'(' in function pointer type");
    int parameters[MAX_ARGS],count=0;bool variadic=false;
    if(cur_tok()->type==TOK_VOID && g_tokens[g_token_pos+1].type==TOK_RPAREN) advance_tok();
    else if(cur_tok()->type!=TOK_RPAREN) do {
        if(match_tok(TOK_ELLIPSIS)) {
            if(!count) type_error("variadic signature requires a named parameter");
            variadic=true;break;
        }
        if(count==MAX_ARGS) type_error("function pointer parameter capacity exceeded");
        token *unused=NULL;
        int type=parse_declarator_head(parse_type_specifier(),&unused,true);
        type=parse_array_declarator_mode(type,true);
        type=decay_type(type);
        if(g_types[type].kind==TY_VOID)
            type_error("function pointer parameter cannot have void type");
        parameters[count++]=type;
    } while(match_tok(TOK_COMMA));
    expect_tok(TOK_RPAREN,"')' after function pointer parameters");
    return function_type(result,count,parameters,variadic);
}
static int replace_array_element(int shape,int type)
{
    if(g_types[shape].kind!=TY_ARRAY) return type;
    return intern_type(TY_ARRAY,replace_array_element(g_types[shape].base,type),g_types[shape].count,g_types[shape].qualifiers);
}
static int parse_declarator_head(int base,token **name,bool abstract)
{
    base=parse_pointer_declarator(base);
    if(match_tok(TOK_LPAREN)) {
        unsigned qualifiers[32];int depth=0;
        while(match_tok(TOK_STAR)) {
            if(depth==32) type_error("function pointer declarator is too deep");
            qualifiers[depth++]=parse_qualifiers();
        }
        if(!depth) type_error("unsupported parenthesized declarator");
        if(cur_tok()->type==TOK_IDENT) { *name=cur_tok();advance_tok(); }
        else if(!abstract) type_error("function pointer requires an identifier");
        int shape=parse_array_declarator(1);
        expect_tok(TOK_RPAREN,"')' after function pointer declarator");
        if(cur_tok()->type==TOK_LBRACKET) base=parse_array_declarator(base);
        else base=function_type_suffix(base);
        for(int i=0;i<depth;i++) base=qualify_type(pointer_type(base),qualifiers[i]);
        return replace_array_element(shape,base);
    }
    if(cur_tok()->type==TOK_IDENT) { *name=cur_tok();advance_tok(); }
    else if(!abstract) type_error("identifier in declaration");
    return base;
}
static int parse_type_specifier(void)
{
    unsigned qualifiers=parse_qualifiers();
    int type=0;
    if(cur_tok()->type==TOK_IDENT && strcmp(cur_tok()->text,"__builtin_va_list")==0) {
        advance_tok();type=native_va_type();
    } else if(cur_tok()->type==TOK_ENUM) type=parse_enum_specifier();
    else if(match_tok(TOK_TYPEOF)) type=parse_typeof_type();
    else if(match_tok(TOK_UNSIGNED)) {
        if(match_tok(TOK_CHAR)) type=4;
        else if(match_tok(TOK_SHORT)) { (void)match_tok(TOK_INT);type=intern_type(TY_USHORT,0,0,0); }
        else {
            bool wide=match_tok(TOK_LONG);
            if(cur_tok()->type==TOK_LONG) type_error("multiword long long ABI is not implemented");
            (void)match_tok(TOK_INT);type=wide ? intern_type(TY_UNSIGNED_WORD,0,1,0) : 6;
        }
    } else if(match_tok(TOK_SIGNED)) {
        if(match_tok(TOK_CHAR)) type=3;
        else if(match_tok(TOK_SHORT)) { (void)match_tok(TOK_INT);type=intern_type(TY_SHORT,0,0,0); }
        else {
            bool wide=match_tok(TOK_LONG);
            if(cur_tok()->type==TOK_LONG) type_error("multiword long long ABI is not implemented");
            (void)match_tok(TOK_INT);type=wide ? intern_type(TY_WORD,0,1,0) : 1;
        }
    } else if(match_tok(TOK_LONG)) {
        bool natural=match_tok(TOK_UNSIGNED);
        if(cur_tok()->type==TOK_LONG) type_error("multiword long long ABI is not implemented");
        (void)match_tok(TOK_INT);type=intern_type(natural ? TY_UNSIGNED_WORD : TY_WORD,0,1,0);
    } else if(match_tok(TOK_SHORT)) {
        bool natural=match_tok(TOK_UNSIGNED);
        if(!natural) (void)match_tok(TOK_SIGNED);
        (void)match_tok(TOK_INT);type=intern_type(natural ? TY_USHORT : TY_SHORT,0,0,0);
    } else if(match_tok(TOK_CHAR)) type=3;
    else if(match_tok(TOK_BOOL)) type=5;
    else if(match_tok(TOK_INT)) type=1;
    else if(match_tok(TOK_VOID)) type=2;
    else if(cur_tok()->type==TOK_STRUCT || cur_tok()->type==TOK_UNION) {
        bool is_union=match_tok(TOK_UNION);
        if(!is_union) advance_tok();
        token *tag=cur_tok();bool named=match_tok(TOK_IDENT);
        if(named && find_enum_tag(tag->text)>=0) type_error("aggregate tag conflicts with enum tag");
        int si=named ? find_struct(tag->text) : -1;
        if(si<0) {
            if(!named && cur_tok()->type!=TOK_LBRACE) type_error("anonymous aggregate requires a definition");
            si=new_record();
            if(named) snprintf(g_structs[si].name,MAX_IDENT,"%s",tag->text);
            g_structs[si].is_union=is_union;
        } else if(g_structs[si].is_union!=is_union) type_error("struct and union tag conflict");
        type=intern_type(TY_STRUCT,si,0,0);
        if(match_tok(TOK_LBRACE)) {
            if(g_structs[si].complete) type_error("duplicate aggregate definition");
            /* A referenced record layout consumes no frame or initializer
             * words. Its field offsets obey the same image bound as arrays. */
            int layout_limit=g_sections ? K3_STATIC_LAYOUT_WORDS : K3_MAX_WORDS;
            int last_member=0;
            while(cur_tok()->type!=TOK_RBRACE) {
                if(cur_tok()->type==TOK_EOF) type_error("unterminated aggregate definition");
                if(match_tok(TOK_SEMI)) continue; /* GNU empty member declaration */
                if(parse_static_assertion_if_present()) continue;
                int base=parse_type_specifier();
                if(match_tok(TOK_SEMI)) {
                    if(g_types[base].kind!=TY_STRUCT) type_error("anonymous member requires an aggregate");
                    struct_def *inner=&g_structs[g_types[base].base],*outer=&g_structs[si];
                    last_member=outer->field_count;
                    if(inner->name[0] || !inner->complete) type_error("anonymous member requires an unnamed definition");
                    int words=type_words(base),origin=outer->is_union ? 0 : outer->total_size;
                    if(words>layout_limit-origin) type_error("anonymous aggregate exceeds compiler capacity");
                    if(outer->is_union && !outer->field_count && !inner->is_union)
                        outer->first_arm_fields=inner->field_count;
                    for(int i=0;i<inner->field_count;i++) {
                        field_def field=inner->fields[i];
                        /* Preserve the complete first anonymous struct when
                         * promoting a union. Advance over all other arms
                         * once the last initializable child is consumed. */
                        if(inner->is_union) {
                            int first=inner->first_arm_fields ? inner->first_arm_fields : 1;
                            if(i>=first || (!inner->first_arm_fields && field.promoted))
                                field.initializer_span=0;
                            else if(i+field.initializer_span==first)
                                field.initializer_span=inner->field_count-i;
                        }
                        field.promoted=true;
                        if(find_field(si,field.name)>=0) type_error("duplicate promoted aggregate field");
                        reserve_field(outer);
                        field.offset+=origin;field.type=qualify_type(field.type,g_types[base].qualifiers);
                        outer->fields[outer->field_count++]=field;
                    }
                    if(origin+words>outer->total_size) outer->total_size=origin+words;
                    continue;
                }
                do {
                    token *name=NULL;
                    int member=parse_declarator_head(base,&name,false);
                    member=parse_array_declarator_mode(member,true);
                    parse_word_layout_attributes();
                    if(find_field(si,name->text)>=0) type_error("duplicate aggregate field");
                    struct_def *structure=&g_structs[si];
                    last_member=structure->field_count;
                    reserve_field(structure);
                    int words=(g_types[member].kind==TY_ARRAY && g_types[member].count==0) ? 0 : type_words(member);
                    int origin=structure->is_union ? 0 : structure->total_size;
                    if(words>layout_limit-origin) type_error("aggregate exceeds compiler capacity");
                    field_def *field=&structure->fields[structure->field_count++];
                    snprintf(field->name,MAX_IDENT,"%s",name->text);
                    field->initializer_span=1;field->promoted=false;field->type=member;field->size=words;field->offset=origin;
                    if(origin+words>structure->total_size) structure->total_size=origin+words;
                } while(match_tok(TOK_COMMA));
                expect_tok(TOK_SEMI,"';' after field declaration");
            }
            expect_tok(TOK_RBRACE,"'}' after aggregate definition");
            for(int i=0;i<g_structs[si].field_count;i++) {
                native_type field=g_types[g_structs[si].fields[i].type];
                /* A union may contain a struct with a flexible tail (GNU
                 * DECLARE_FLEX_ARRAY). Its promoted tail is not a direct
                 * union array. All arms of a final anonymous union belong
                 * to the same member, even after their names are promoted.
                 * Each nested struct has already checked its own tail. */
                if(field.kind==TY_ARRAY && field.count==0 &&
                   (g_structs[si].is_union ? !g_structs[si].fields[i].promoted :
                    (i==0 && !g_structs[si].fields[i].promoted) || i<last_member))
                    type_error("flexible array requires a final member after named storage in a struct");
            }
            /* GNU empty aggregates have zero storage; incomplete tags remain errors. */
            g_structs[si].complete=true;
        }
    } else if(cur_tok()->type==TOK_IDENT && find_alias(cur_tok()->text)>=0) {
        type=g_aliases[find_alias(cur_tok()->text)].type;
        advance_tok();
    } else type_error("type specifier (int, void, struct or declared typedef)");
    parse_word_layout_attributes();
    qualifiers|=parse_qualifiers();
    return qualify_type(type,qualifiers);
}
static void add_alias(const char *name,int type)
{
    if(find_local(name)>=0 || find_global(name)>=0 || find_function(name)>=0 || find_enum_value(name)>=0)
        type_error("typedef conflicts with an ordinary identifier");
    int old=find_alias(name);
    if(old>=0) {
        if(g_aliases[old].type!=type) type_error("conflicting typedef");
        return;
    }
    /* Alias names outlive a lexer window. Keep their storage bounded by
     * the native type table even for many aliases of a single type. */
    if(g_alias_count==g_alias_capacity) {
        int limit=g_sections ? MAX_TYPES : MAX_ALIASES;
        if(g_alias_count==limit) type_error("too many typedefs");
        int capacity=g_alias_capacity ? g_alias_capacity*2 : 64;
        if(capacity>limit) capacity=limit;
        type_alias *grown=realloc(g_aliases,(size_t)capacity*sizeof(*grown));
        if(!grown) type_error("cannot allocate typedef table");
        g_aliases=grown;g_alias_capacity=capacity;
    }
    snprintf(g_aliases[g_alias_count].name,MAX_IDENT,"%s",name);
    g_aliases[g_alias_count++].type=type;
}
