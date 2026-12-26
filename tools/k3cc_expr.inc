/* SPDX-License-Identifier: EUPL-1.2 */
/* Parse first, then emit. Lvalue addresses and value types survive postfix
 * chains, so stores, sizeof, qualifiers and pointer stepping share one model. */
enum expression_kind { EX_VA,EX_NUMBER,EX_STRING,EX_VARIABLE,EX_FUNCTION,EX_CALL,EX_INDIRECT_CALL,EX_DEREFERENCE,
    EX_OFFSET_INDEX,EX_STATEMENT,EX_ADDRESS,EX_MEMBER,EX_CAST,EX_UNARY,EX_BINARY,EX_ASSIGN,EX_INCREMENT,EX_CONDITIONAL };
typedef struct expression {
    enum expression_kind kind;
    token_type op;
    int type,line,left,right,third,reference,argc,height;
    int arguments[MAX_ARGS];
    int64_t value;
    bool unlikely,local,record_parameter,postfix,omitted_middle,statement_lvalue;
    char name[MAX_IDENT];
} expression;
static expression g_nodes[MAX_TOKENS];
static int g_node_count,g_expression_depth;
static int parse_statement_expression(void);
static void reset_expression_arena(void) { if(!g_statement_parse_depth) g_node_count=0; }
static int parse_assignment_node(void);
static int parse_comma_node(void);
static void emit_value(FILE *out,int node);
static void emit_address(FILE *out,int node);
static bool constant_query(int node);
static bool evaluate_constant(int node,int64_t *value);

static int new_expression(enum expression_kind kind,int type,int left,int right)
{
    if(g_node_count==MAX_TOKENS) type_error("expression node capacity exceeded");
    int height=1;
    if(left>=0) height=g_nodes[left].height+1;
    if(right>=0 && g_nodes[right].height>=height) height=g_nodes[right].height+1;
    if(height>256) type_error("expression is too deeply nested");
    int n=g_node_count++;
    g_nodes[n]=(expression){.kind=kind,.type=type,.line=cur_tok()->line,.left=left,.right=right,
                            .third=-1,.reference=-1,.height=height};
    return n;
}
static int value_type(int node) { return decay_type(g_nodes[node].type); }
#include "k3cc_attributes.inc"
static bool is_lvalue(int n)
{
    enum expression_kind k=g_nodes[n].kind;
    if(k==EX_MEMBER) return is_lvalue(g_nodes[n].left);
    return k==EX_VARIABLE || k==EX_DEREFERENCE || (k==EX_STATEMENT && g_nodes[n].statement_lvalue);
}
static bool direct_argument_matches(int destination,int source)
{
    if(g_types[destination].kind==TY_STRUCT)
        return unqualified_type(destination)==unqualified_type(source);
    return type_assignable(destination,source);
}
static void require_value(int n)
{
    enum type_kind k=g_types[value_type(n)].kind;
    if(!type_is_integer(value_type(n)) && k!=TY_POINTER) type_error("scalar value required (void or aggregate value used)");
}
static bool contains_const(int type)
{
    native_type t=g_types[type];
    if(t.qualifiers&T_CONST) return true;
    if(t.kind==TY_ARRAY) return contains_const(t.base);
    if(t.kind==TY_STRUCT) {
        struct_def *record=&g_structs[t.base];
        for(int i=0;i<record->field_count;i++)
            if(contains_const(record->fields[i].type)) return true;
    }
    return false;
}
static void require_writable(int n)
{
    native_type t=g_types[g_nodes[n].type];
    if(!is_lvalue(n) || (!type_is_integer(g_nodes[n].type) && t.kind!=TY_POINTER))
        type_error("assignment requires a scalar lvalue");
    if(t.qualifiers&T_CONST) type_error("assignment to const-qualified object");
}
/* GNU void offsets count addressable T27 cells. Never give void objects
 * storage or allow dereferences as a side effect of that extension. */
static int pointer_stride(int pointer)
{
    int base=g_types[pointer].base;
    if(g_gnu_void_arithmetic && g_types[base].kind==TY_VOID) return 1;
    return type_words(base);
}
static void require_incrementable(int n)
{
    require_writable(n);
    int type=value_type(n);
    if(type_is_pointer(type)) (void)pointer_stride(type);
}
static int number_node(int64_t value)
{
    int n=new_expression(EX_NUMBER,1,-1,-1);g_nodes[n].value=value;return n;
}
static int binary_node(token_type op,int left,int right)
{
    require_value(left);require_value(right);
    int a=value_type(left),b=value_type(right),type=1;
    bool ap=type_is_pointer(a),bp=type_is_pointer(b);
    if(!ap && !bp && (op==TOK_PLUS || op==TOK_MINUS || op==TOK_STAR || op==TOK_SLASH || op==TOK_PERCENT || op==TOK_SHL || op==TOK_SHR || op==TOK_AMP || op==TOK_BITOR))
        type=(op==TOK_SHL || op==TOK_SHR) ? integer_result_type(a,1) : integer_result_type(a,b);
    if(op==TOK_PLUS || op==TOK_MINUS) {
        if(ap && bp) {
            if(op==TOK_PLUS || unqualified_type(g_types[a].base)!=unqualified_type(g_types[b].base))
                type_error("invalid pointer arithmetic");
            (void)pointer_stride(a);
        } else if(ap || bp) {
            if(bp && op==TOK_MINUS) type_error("integer minus pointer is invalid");
            type=ap ? a : b;
            (void)pointer_stride(type);
        }
    } else if(op!=TOK_EQ && op!=TOK_NEQ && op!=TOK_LT && op!=TOK_LE && op!=TOK_GT &&
              op!=TOK_GE && op!=TOK_ANDAND && op!=TOK_OROR && op!=TOK_COMMA && (ap || bp))
        type_error("integer operator applied to pointer");
    if(op==TOK_COMMA) type=b;
    int n=new_expression(EX_BINARY,type,left,right);g_nodes[n].op=op;return n;
}
/* Static object size counts addressable cells. Recover the enclosing
 * object for modes 0/2 and the nearest field for 1/3. No code is emitted
 * for either argument. Unknown origins use the GCC mode-specific sentinel. */
static int known_object_cells(int node,bool address,bool field)
{
    expression *e=&g_nodes[node];
    native_type t=g_types[e->type];
    if(!address) {
        if(e->kind==EX_ADDRESS) return known_object_cells(e->left,true,field);
        if(e->kind==EX_CAST && type_is_pointer(value_type(e->left)))
            return known_object_cells(e->left,false,field);
        if(e->kind==EX_BINARY && (e->op==TOK_PLUS || e->op==TOK_MINUS)) {
            int ptr=e->left,index=e->right;
            if(!type_is_pointer(value_type(ptr))) { ptr=e->right;index=e->left; }
            int64_t step;
            if(!type_is_integer(value_type(index)) || !evaluate_constant(index,&step)) return -1;
            if(type_is_unsigned_word(value_type(index)) && step<0) return -1;
            if(e->op==TOK_MINUS) step=-step;
            int left=known_object_cells(ptr,false,field);
            if(left<0 || step<0) return -1;
            int stride=pointer_stride(value_type(ptr));
            if(!stride) return left;
            if(step>left/stride) return 0;
            return left-(int)step*stride;
        }
        if(t.kind!=TY_ARRAY) return -1;
    }
    if(e->kind==EX_DEREFERENCE) return known_object_cells(e->left,false,field);
    if(e->kind==EX_MEMBER) {
        int left=known_object_cells(e->left,true,field);
        if(left<0 || left<e->value) return -1;
        left-=(int)e->value;
        if(!field) return left;
        if(t.kind==TY_ARRAY && !t.count) return -1;
        int width=type_words(e->type);
        return width<left ? width : left;
    }
    if(e->kind!=EX_VARIABLE && e->kind!=EX_STRING) return -1;
    if((t.kind==TY_ARRAY && !t.count) || (t.kind==TY_STRUCT && !g_structs[t.base].complete) ||
       (t.kind==TY_ENUM && !g_enums[t.base].complete)) return -1;
    return type_words(e->type);
}
static int parse_unary_node(void);
static void emit_conversion(FILE *out,int type);
#include "k3cc_va.inc"
/* C11 generic selection. Check every association, but only generate the
 * selected expression. Function designators can name forced-inline
 * templates when the controlling selection is called directly. */
static int generic_selection(void)
{
    size_t first=g_call_count;
    int control=value_type(parse_assignment_node());
    expect_tok(TOK_COMMA,"',' after generic control");
    int selected=-1,fallback=-1,seen[128],count=0;
    size_t begin=0,end=0,default_begin=0,default_end=0;
    do {
        bool other=match_tok(TOK_DEFAULT),match=false;
        if(other) {
            if(fallback>=0) type_error("duplicate generic default");
        } else {
            token *unused=NULL;
            int type=parse_declarator_head(parse_type_specifier(),&unused,true);
            type=parse_array_declarator(type);
            if(unused || g_types[type].kind==TY_VOID || g_types[type].kind==TY_FUNCTION)
                type_error("expected complete generic association type");
            (void)type_words(type);
            for(int i=0;i<count;i++) if(seen[i]==type) type_error("duplicate generic type");
            if(count==128) type_error("too many generic associations");
            seen[count++]=type;
            match=type==control;
        }
        expect_tok(TOK_COLON,"':' after generic association type");
        size_t start=g_call_count;
        token *tok=cur_tok();
        int node;
        int f=tok->type==TOK_IDENT ? find_function(tok->text) : -1;
        if(f>=0 && find_local(tok->text)<0 &&
           (g_tokens[g_token_pos+1].type==TOK_COMMA || g_tokens[g_token_pos+1].type==TOK_RPAREN)) {
            advance_tok();
            node=new_expression(EX_FUNCTION,declared_function_type(f),-1,-1);
            snprintf(g_nodes[node].name,MAX_IDENT,"%s",tok->text);
        } else node=parse_assignment_node();
        if(other) { fallback=node;default_begin=start;default_end=g_call_count; }
        if(match) { selected=node;begin=start;end=g_call_count; }
    } while(match_tok(TOK_COMMA));
    expect_tok(TOK_RPAREN,"')' after generic associations");
    if(selected<0) { selected=fallback;begin=default_begin;end=default_end; }
    if(selected<0) type_error("no matching generic association");
    for(size_t i=first;i<g_call_count;i++)
        if(i<begin || i>=end) g_calls[i].unevaluated=true;
    return selected;
}
static int parse_record_literal(int type);
static int parse_postfix_node(int n)
{
    if(n>=0) goto postfix_tail;
    token *tok=cur_tok();
    if(match_tok(TOK_NUM)) {
        n=number_node(tok->val);
        g_nodes[n].type=intern_type(tok->unsigned_literal ? TY_UNSIGNED_WORD : TY_WORD,0,tok->long_literal ? 1 : 0,0);
    }
    else if(match_tok(TOK_STR)) {
        int index=(int)tok->val;
        while(cur_tok()->type==TOK_STR) {
            int next=(int)cur_tok()->val;advance_tok();
            if(g_string_wide[index]!=g_string_wide[next]) type_error("mixed narrow/wide string concatenation is unsupported");
            if(g_string_lengths[index]>MAX_STR-1-g_string_lengths[next]) type_error("concatenated string literal too long");
            for(int c=0;c<g_string_lengths[next];c++)
                g_string_values[index][g_string_lengths[index]++]=g_string_values[next][c];
        }
        n=new_expression(EX_STRING,intern_type(TY_ARRAY,g_string_wide[index] ? 1 : 3,g_string_lengths[index]+1,0),-1,-1);
        g_nodes[n].value=index;
    } else if(match_tok(TOK_IDENT)) {
        char name[MAX_IDENT];snprintf(name,MAX_IDENT,"%s",tok->text);
        if(!strcmp(name,"__func__")) {
            if(!g_in_function) type_error("__func__ requires function scope");
            if(g_function_literal<0) {
                if(g_string_count>=MAX_STRINGS) type_error("function name literal capacity exceeded");
                g_function_literal=g_string_count++;
                int length=(int)strlen(g_function_name);
                g_string_lengths[g_function_literal]=length;
                g_string_wide[g_function_literal]=false;
                for(int i=0;i<length;i++) g_string_values[g_function_literal][i]=g_function_name[i];
            }
            int array=intern_type(TY_ARRAY,qualify_type(3,T_CONST),g_string_lengths[g_function_literal]+1,0);
            n=new_expression(EX_STRING,array,-1,-1);
            g_nodes[n].value=g_function_literal;
            goto postfix_tail;
        }
        if(cur_tok()->type==TOK_LPAREN && find_local(name)<0 && find_global(name)<0 && find_enum_value(name)<0) {
            advance_tok();
            if(!strcmp(name,"_Generic")) {
                n=generic_selection();
                if(g_nodes[n].kind==EX_FUNCTION) {
                    snprintf(name,MAX_IDENT,"%s",g_nodes[n].name);
                    if(match_tok(TOK_LPAREN)) goto direct_call;
                    int index=find_function(name);
                    if(g_functions[index].contract.force_inline)
                        type_error("cannot take address of forced inline template");
                    record_address_use(index);
                }
                goto postfix_tail;
            }
            if(va_builtin(name)) { n=parse_va_builtin(name);goto postfix_tail; }
            if(strcmp(name,"__builtin_k3_type_min")==0 || strcmp(name,"__builtin_k3_type_max")==0) {
                token *unused=NULL;
                int type=parse_declarator_head(parse_type_specifier(),&unused,true);
                if(unused || !type_is_integer(type)) type_error("native type bounds require an integer type");
                expect_tok(TOK_RPAREN,"')' after native type bound");
                enum type_kind kind=g_types[type].kind;
                bool natural=kind==TY_UCHAR || kind==TY_USHORT || kind==TY_UNSIGNED_WORD || kind==TY_BOOL;
                int64_t limit=kind==TY_BOOL ? 1 : (kind==TY_CHAR || kind==TY_UCHAR) ? 9841 :
                    (kind==TY_SHORT || kind==TY_USHORT) ? 193710244 : INT64_C(3812798742493);
                int64_t bound=strcmp(name,"__builtin_k3_type_min")==0 ? (natural ? 0 : -limit) :
                    (natural && kind!=TY_BOOL ? limit*2 : limit);
                if(bound>INT64_C(3812798742493)) bound-=INT64_C(7625597484987);
                n=number_node(bound);g_nodes[n].type=unqualified_type(type);return n;
            }
            if(strcmp(name,"__builtin_object_size")==0) {
                int ptr=parse_assignment_node();
                expect_tok(TOK_COMMA,"',' before object size mode");
                int mode=parse_assignment_node();
                expect_tok(TOK_RPAREN,"')' after object size");
                int64_t m;
                if(!type_is_pointer(value_type(ptr)) || !type_is_integer(value_type(mode)) ||
                   !evaluate_constant(mode,&m) || m<0 || m>3)
                    type_error("object size requires a pointer and constant mode 0..3");
                int size=known_object_cells(ptr,false,(m%2)!=0);
                n=number_node(size<0 && m>=2 ? 0 : size);
                g_nodes[n].type=intern_type(TY_UNSIGNED_WORD,0,1,0);
                return n;
            }
            if(strcmp(name,"__builtin_expect")==0) {
                int value=parse_assignment_node();
                expect_tok(TOK_COMMA,"',' before branch expectation");
                int expected=parse_assignment_node();
                expect_tok(TOK_RPAREN,"')' after branch expectation");
                int64_t prediction;
                if(!type_is_integer(value_type(value)) || !type_is_integer(value_type(expected)) ||
                   !constant_query(expected) || !evaluate_constant(expected,&prediction))
                    type_error("branch expectation requires an integer value and constant prediction");
                n=new_expression(EX_CAST,intern_type(TY_WORD,0,1,0),value,-1);
                g_nodes[n].unlikely=prediction==0;
                return n;
            }
            if(strcmp(name,"__builtin_k3_current_ip")==0) {
                if(!g_in_function) type_error("instruction address requires function scope");
                expect_tok(TOK_RPAREN,"')' after current instruction address");
                n=new_expression(EX_CALL,intern_type(TY_UNSIGNED_WORD,0,1,0),-1,-1);
                snprintf(g_nodes[n].name,MAX_IDENT,"%s",name);
                return n;
            }
            if(strcmp(name,"__builtin_k3_pointer_p")==0) {
                int operand=parse_assignment_node();
                expect_tok(TOK_RPAREN,"')' after native pointer predicate");
                int type=value_type(operand);
                if(!type_is_integer(type) && !type_is_pointer(type))
                    type_error("pointer predicate requires a pointer or integer");
                return number_node(type_is_pointer(type));
            }
            if(strcmp(name,"__builtin_types_compatible_p")==0) {
                token *unused=NULL;
                int first=parse_declarator_head(parse_type_specifier(),&unused,true);
                first=parse_array_declarator(first);
                if(unused) type_error("identifier in compatibility type query");
                expect_tok(TOK_COMMA,"',' between compatibility types");
                int second=parse_declarator_head(parse_type_specifier(),&unused,true);
                second=parse_array_declarator(second);
                if(unused) type_error("identifier in compatibility type query");
                expect_tok(TOK_RPAREN,"')' after compatibility types");
                return number_node(type_signature_equal(first,second));
            }
            if(strcmp(name,"__builtin_offsetof")==0) {
                int type;
                if(is_type_start()) type=parse_type_specifier();
                else {
                    token *tag=cur_tok();expect_tok(TOK_IDENT,"offsetof aggregate tag");
                    int si=find_struct(tag->text);
                    if(si<0) type_error("unknown offsetof type/field: unknown type");
                    type=intern_type(TY_STRUCT,si,0,0);
                }
                if(g_types[type].kind!=TY_STRUCT) type_error("offsetof requires an aggregate type");
                expect_tok(TOK_COMMA,"',' after offsetof type");
                int64_t offset=0;int dynamic=-1;
                for(;;) {
                    token *field=cur_tok();expect_tok(TOK_IDENT,"offsetof field");
                    if(g_types[type].kind!=TY_STRUCT) type_error("offsetof field requires an aggregate");
                    int si=g_types[type].base,fi=find_field(si,field->text);
                    if(fi<0) type_error("unknown offsetof type/field: unknown field");
                    offset+=g_structs[si].fields[fi].offset;type=g_structs[si].fields[fi].type;
                    if(offset>=C_WORD_RANGE) type_error("offsetof exceeds native address space");
                    while(match_tok(TOK_LBRACKET)) {
                        if(g_types[type].kind!=TY_ARRAY) type_error("offsetof subscript requires an array");
                        int sub=parse_assignment_node(),count=g_types[type].count;
                        if(!type_is_integer(value_type(sub))) type_error("offsetof subscript requires an integer");
                        expect_tok(TOK_RBRACKET,"']' after offsetof subscript");
                        type=g_types[type].base;
                        int64_t index;
                        if(evaluate_constant(sub,&index)) {
                            /* A flexible member has a known origin and element stride.
                             * Computing its offset performs no load from the tail. */
                            int stride=type_words(type);
                            if(index<0 && type_is_unsigned_word(value_type(sub))) index+=C_WORD_RANGE;
                            if(index<0 || (count && index>=count)) type_error("offsetof subscript outside object");
                            if(stride && index>(C_WORD_RANGE-1-offset)/stride)
                                type_error("offsetof exceeds native address space");
                            offset+=index*stride;
                        } else {
                            if(count<=0) type_error("dynamic offsetof requires a bounded array");
                            /* Each index is evaluated once. Retain its own bound
                             * even when a later member has a different stride. */
                            int checked=new_expression(EX_OFFSET_INDEX,1,sub,-1);
                            g_nodes[checked].value=count;
                            int term=binary_node(TOK_STAR,checked,number_node(type_words(type)));
                            dynamic=dynamic<0 ? term : binary_node(TOK_PLUS,dynamic,term);
                        }
                    }
                    if(!match_tok(TOK_DOT)) break;
                }
                expect_tok(TOK_RPAREN,"')' after offsetof");
                int fixed=number_node(offset>C_WORD_MAX ? offset-C_WORD_RANGE : offset);
                if(offset>C_WORD_MAX) g_nodes[fixed].type=intern_type(TY_UNSIGNED_WORD,0,1,0);
                return dynamic<0 ? fixed : binary_node(TOK_PLUS,dynamic,fixed);
            }
direct_call:
            /* No speculative elimination in the native backend. A reached
             * unreachable has no fallthrough, even if a trap returns. */
            if(!strcmp(name,"__builtin_unreachable")) strcpy(name,"__builtin_trap");
            n=new_expression(EX_CALL,1,-1,-1);
            snprintf(g_nodes[n].name,MAX_IDENT,"%s",name);
            int f=find_function(name);
            if(cur_tok()->type!=TOK_RPAREN) do {
                if(g_nodes[n].argc==MAX_ARGS) type_error("call argument capacity exceeded");
                int arg=parse_assignment_node();
                if(g_types[value_type(arg)].kind==TY_STRUCT) {
                    int index=g_nodes[n].argc;
                    if(f<0 || g_functions[f].variadic || index>=g_functions[f].arity ||
                       !direct_argument_matches(g_functions[f].parameter_types[index],value_type(arg)))
                        type_error("record argument requires a matching fixed prototype");
                } else require_value(arg);
                g_nodes[n].arguments[g_nodes[n].argc++]=arg;
            } while(match_tok(TOK_COMMA));
            expect_tok(TOK_RPAREN,"')' after function arguments");
            if(!strcmp(name,"__builtin_return_address") || !strcmp(name,"__builtin_frame_address")) {
                int64_t level;
                if(g_nodes[n].argc!=1 || !evaluate_constant(g_nodes[n].arguments[0],&level) || level!=0)
                    type_error("native frame and return addresses require constant level zero");
                g_nodes[n].type=pointer_type(2);
            } else if(strcmp(name,"print")==0 || strcmp(name,"putc")==0 || strcmp(name,"puts")==0 || strcmp(name,"halt")==0 || strcmp(name,"__builtin_trap")==0 || strcmp(name,"__builtin_k3_compiler_barrier")==0 || strcmp(name,"__builtin_constant_p")==0) {
                int count=(strcmp(name,"print")==0 || strcmp(name,"putc")==0 || strcmp(name,"puts")==0 || strcmp(name,"__builtin_constant_p")==0) ? 1 : 0;
                if(g_nodes[n].argc!=count) type_error("builtin argument count mismatch");
                if(strcmp(name,"puts")==0 && !type_is_pointer(value_type(g_nodes[n].arguments[0])))
                    type_error("puts() expects a string literal or pointer");
                g_nodes[n].type=strcmp(name,"__builtin_constant_p")==0 ? 1 : 2;
            } else {
                const char *label=NULL;
                int arity=u32_builtin(name,&label);
                if(arity>=0) {
                    if(!g_u32_runtime_path) type_error("u32 builtin requires --u32-runtime PATH");
                    if(g_nodes[n].argc!=arity) {
                        fprintf(stderr,"k3cc:%d: error: %s expects %d arguments\n",tok->line,name,arity);
                        exit(1);
                    }
                } else {
                    int arguments[MAX_ARGS];
                    for(int i=0;i<g_nodes[n].argc;i++) arguments[i]=value_type(g_nodes[n].arguments[i]);
                    if(f>=0) {
                        function_contract contract=g_functions[f].contract;
                        check_pointer_contracts(&g_nodes[n],contract);
                        if(contract.scan_format) check_scanf_call(&g_nodes[n],contract);
                        else check_printf_call(&g_nodes[n],contract);
                    }
                    record_call(name,g_nodes[n].argc,arguments,f<0,tok->line);
                    g_nodes[n].type=f<0 ? 1 : g_functions[f].result_type;
                }
            }
        } else {
            int local=find_local(name),global=find_global(name);
            if(local<0 && global<0 && find_enum_value(name)>=0) n=number_node(g_enum_values[find_enum_value(name)].value);
            else if(local<0 && global<0) {
                int f=find_function(name);
                if(f<0) { fprintf(stderr,"k3cc:%d: error: undeclared variable '%s'\n",tok->line,name);exit(1); }
                if(g_functions[f].contract.force_inline)
                    type_error("cannot take address of forced inline template");
                record_address_use(f);
                n=new_expression(EX_FUNCTION,declared_function_type(f),-1,-1);
                snprintf(g_nodes[n].name,MAX_IDENT,"%s",name);
            } else {
                if(local>=0 && g_locals[local].is_global) {
                    g_locals[local].used=true;
                    global=g_locals[local].index;
                    local=-1;
                }
                if(local>=0) g_locals[local].used=true;
                else { g_global_used[global]=true;g_global_uses[global]++; }
                int type=local>=0 ? g_locals[local].type : g_global_types[global];
                n=new_expression(EX_VARIABLE,type,-1,-1);
                g_nodes[n].local=local>=0;g_nodes[n].reference=local>=0 ? local : global;
                g_nodes[n].record_parameter=local>=0 && g_locals[local].parameter && g_types[type].kind==TY_STRUCT;
                if(local>=0) g_nodes[n].value=-(g_locals[local].index+g_locals[local].size);
            }
        }
    } else if(match_tok(TOK_LPAREN)) {
        n=cur_tok()->type==TOK_LBRACE ? parse_statement_expression() : parse_comma_node();
        expect_tok(TOK_RPAREN,"')' after expression");
    } else type_error("expected primary expression");

postfix_tail:
    for(;;) {
        if(match_tok(TOK_LPAREN)) {
            int pointer=value_type(n);
            if(!type_is_pointer(pointer) || g_types[g_types[pointer].base].kind!=TY_FUNCTION)
                type_error("called expression is not a function pointer");
            native_signature *signature=&g_signatures[g_types[g_types[pointer].base].base];
            bool records=g_types[signature->result].kind==TY_STRUCT;
            for(int i=0;i<signature->count;i++)
                records|=g_types[signature->parameters[i]].kind==TY_STRUCT;
            if(records && signature->variadic)
                type_error("aggregate function pointer calling convention requires a fixed prototype");
            if(g_nodes[n].kind==EX_VARIABLE && !g_nodes[n].local) {
                int id=g_nodes[n].reference;
                g_global_invocations[id]++;
                g_global_record_callback[id]=records;
            }
            int call=new_expression(EX_INDIRECT_CALL,signature->result,n,-1);
            if(cur_tok()->type!=TOK_RPAREN) do {
                if(g_nodes[call].argc==MAX_ARGS) type_error("indirect call argument capacity exceeded");
                int argument=parse_assignment_node();
                int index=g_nodes[call].argc++,actual=value_type(argument);
                if(g_types[actual].kind!=TY_STRUCT) require_value(argument);
                if((index>=signature->count && (!signature->variadic || g_types[actual].kind==TY_STRUCT)) ||
                   (index<signature->count && !direct_argument_matches(signature->parameters[index],actual)))
                    type_error("incompatible function pointer argument");
                g_nodes[call].arguments[index]=argument;
            } while(match_tok(TOK_COMMA));
            expect_tok(TOK_RPAREN,"')' after indirect call arguments");
            if(g_nodes[call].argc<signature->count || (!signature->variadic && g_nodes[call].argc!=signature->count)) type_error("function pointer argument count mismatch");
            n=call;
        } else if(match_tok(TOK_LBRACKET)) {
            int index=parse_comma_node();expect_tok(TOK_RBRACKET,"']' after array index");
            if(!type_is_integer(value_type(index))) type_error("array index must be a native integer");
            int base=value_type(n);
            if(!type_is_pointer(base)) {
                /* Legacy native scalar addresses are retained at this boundary. */
                if(!type_is_integer(base)) type_error("indexing requires a pointer");
                int cast=new_expression(EX_CAST,pointer_type(1),n,-1);n=cast;base=pointer_type(1);
            }
            int sum=binary_node(TOK_PLUS,n,index);
            n=new_expression(EX_DEREFERENCE,g_types[base].base,sum,-1);
        } else if(cur_tok()->type==TOK_DOT || cur_tok()->type==TOK_ARROW) {
            bool arrow=match_tok(TOK_ARROW);
            if(!arrow) advance_tok();
            int base=arrow ? value_type(n) : g_nodes[n].type;
            if(arrow) {
                if(!type_is_pointer(base)) type_error("'->' requires a struct pointer");
                base=g_types[base].base;
                n=new_expression(EX_DEREFERENCE,base,n,-1);
            }
            if(g_types[base].kind!=TY_STRUCT) type_error("member access requires a struct object");
            token *name=cur_tok();expect_tok(TOK_IDENT,"member name");
            int si=g_types[base].base,fi=find_field(si,name->text);
            if(fi<0) type_error("unknown struct field");
            field_def *field=&g_structs[si].fields[fi];
            int type=field->type;
            if(g_types[base].qualifiers) {
                if(g_types[type].kind==TY_ARRAY) {
                    native_type t=g_types[type];
                    type=intern_type(TY_ARRAY,qualify_type(t.base,g_types[base].qualifiers),t.count,t.qualifiers);
                } else type=qualify_type(type,g_types[base].qualifiers);
            }
            int member=new_expression(EX_MEMBER,type,n,-1);
            g_nodes[member].value=field->offset;n=member;
        } else if(cur_tok()->type==TOK_INC || cur_tok()->type==TOK_DEC) {
            token_type op=cur_tok()->type;advance_tok();require_incrementable(n);
            int next=new_expression(EX_INCREMENT,value_type(n),n,-1);
            g_nodes[next].op=op;g_nodes[next].postfix=true;n=next;
        } else break;
    }
    return n;
}
static unsigned g_typeof_depth;
static int parse_unary_node(void)
{
    if(++g_expression_depth>128) type_error("expression is too deeply nested");
    token_type op=cur_tok()->type;
    int n;
    if(op==TOK_SIZEOF || op==TOK_ALIGNOF) {
        advance_tok();int type;
        if(match_tok(TOK_LPAREN)) {
            if(cur_tok()->type==TOK_IDENT && strcmp(cur_tok()->text,"char")==0 && g_tokens[g_token_pos+1].type==TOK_RPAREN) {
                advance_tok();type=1; /* Historical storage query, not char typing. */
            } else if(is_type_start()) {
                token *unused=NULL;
                type=parse_declarator_head(parse_type_specifier(),&unused,true);
                if(unused) type_error("identifier in sizeof type");
                type=parse_array_declarator(type);
            } else {
                if(cur_tok()->type==TOK_IDENT && strcmp(cur_tok()->text,"__func__") && g_tokens[g_token_pos+1].type!=TOK_LPAREN &&
                   find_local(cur_tok()->text)<0 && find_global(cur_tok()->text)<0 && find_function(cur_tok()->text)<0 && find_enum_value(cur_tok()->text)<0)
                    type_error("unknown sizeof type/object");
                type=g_nodes[parse_comma_node()].type;
            }
            expect_tok(TOK_RPAREN,"')' after sizeof operand");
        } else type=g_nodes[parse_unary_node()].type;
        int words=type_words(type);
        n=number_node(op==TOK_ALIGNOF ? 1 : words);
    } else if(op==TOK_AMP || op==TOK_STAR || op==TOK_PLUS || op==TOK_MINUS || op==TOK_NOT || op==TOK_INC || op==TOK_DEC) {
        advance_tok();int child=parse_unary_node();
        if(op==TOK_AMP) {
            if(!is_lvalue(child) && g_nodes[child].kind!=EX_STRING && g_nodes[child].kind!=EX_FUNCTION) type_error("address-of requires an lvalue");
            n=new_expression(EX_ADDRESS,pointer_type(g_nodes[child].type),child,-1);
        } else if(op==TOK_STAR) {
            int type=value_type(child);
            if(!type_is_pointer(type)) {
                if(!type_is_integer(type)) type_error("dereference requires a pointer");
                type=pointer_type(1);
            }
            if(!g_typeof_depth && g_types[g_types[type].base].kind==TY_VOID) type_error("cannot dereference void pointer");
            n=new_expression(EX_DEREFERENCE,g_types[type].base,child,-1);
        } else if(op==TOK_INC || op==TOK_DEC) {
            require_incrementable(child);n=new_expression(EX_INCREMENT,value_type(child),child,-1);g_nodes[n].op=op;
        } else {
            require_value(child);
            if(op!=TOK_NOT && type_is_pointer(value_type(child))) type_error("integer unary operator applied to pointer");
            n=new_expression(EX_UNARY,op==TOK_NOT ? 1 : integer_result_type(value_type(child),1),child,-1);g_nodes[n].op=op;
        }
    } else if(op==TOK_LPAREN) {
        size_t saved=g_token_pos;advance_tok();
        if(is_type_start()) {
            token *unused=NULL;
            int type=parse_declarator_head(parse_type_specifier(),&unused,true);
            if(unused) type_error("identifier in cast type");
            expect_tok(TOK_RPAREN,"')' after native cast");
            if(g_types[type].kind==TY_STRUCT && cur_tok()->type==TOK_LBRACE) {
                n=parse_postfix_node(parse_record_literal(type));
                g_expression_depth--;
                return n;
            }
            int child=parse_unary_node();
            if(g_types[type].kind==TY_STRUCT || g_types[type].kind==TY_ARRAY) type_error("aggregate cast is unsupported");
            if(g_types[type].kind!=TY_VOID) require_value(child);
            n=new_expression(EX_CAST,type,child,-1);
        } else { g_token_pos=saved;n=parse_postfix_node(-1); }
    } else n=parse_postfix_node(-1);
    g_expression_depth--;return n;
}
static int operator_precedence(token_type op)
{
    switch(op) {
    case TOK_OROR:return 1;case TOK_ANDAND:return 2;
    case TOK_BITOR:return 3;case TOK_AMP:return 5;
    case TOK_EQ:case TOK_NEQ:return 6;
    case TOK_LT:case TOK_LE:case TOK_GT:case TOK_GE:return 7;
    case TOK_SHL:case TOK_SHR:return 8;
    case TOK_PLUS:case TOK_MINUS:return 9;
    case TOK_STAR:case TOK_SLASH:case TOK_PERCENT:return 10;
    default:return 0;
    }
}
static int parse_binary_node(int minimum)
{
    int left=parse_unary_node();
    for(;;) {
        token_type op=cur_tok()->type;int precedence=operator_precedence(op);
        if(precedence<minimum) return left;
        advance_tok();int right=parse_binary_node(precedence+1);
        left=binary_node(op,left,right);
    }
}
static int parse_assignment_node(void)
{
    if(++g_expression_depth>128) type_error("expression is too deeply nested");
    int left=parse_binary_node(1);
    if(match_tok(TOK_QUESTION)) {
        require_value(left);
        bool omitted=cur_tok()->type==TOK_COLON;
        int yes=omitted ? left : parse_comma_node();
        expect_tok(TOK_COLON,"':' in conditional expression");
        int no=parse_assignment_node(),type=value_type(yes);
        if(type_is_integer(type) && type_is_integer(value_type(no))) type=integer_result_type(type,value_type(no));
        else if(type_is_integer(type) && type_is_pointer(value_type(no))) type=value_type(no);
        if(!type_assignable(type,value_type(no))) {
            if(!type_assignable(value_type(no),type)) type_error("incompatible conditional operands");
            type=value_type(no);
        }
        int n=new_expression(EX_CONDITIONAL,type,left,yes);
        g_nodes[n].third=no;g_nodes[n].omitted_middle=omitted;left=n;
    }
    token_type op=cur_tok()->type;
    if(op==TOK_ASSIGN || op==TOK_PLUSEQ || op==TOK_MINUSEQ || op==TOK_STAREQ || op==TOK_SLASHEQ || op==TOK_PERCENTEQ || op==TOK_ANDEQ || op==TOK_OREQ) {
        advance_tok();
        int dest=g_nodes[left].type;
        if(op==TOK_ASSIGN && g_types[dest].kind==TY_STRUCT) {
            if(!is_lvalue(left) || contains_const(dest)) type_error("record assignment requires a modifiable lvalue");
        } else require_writable(left);
        int right=parse_assignment_node();
        if(!direct_argument_matches(dest,value_type(right))) type_error("incompatible assignment");
        if(op!=TOK_ASSIGN) {
            if(type_is_pointer(value_type(left)) && !type_is_integer(value_type(right)))
                type_error("pointer compound assignment requires an integer offset");
            token_type binary=op==TOK_PLUSEQ ? TOK_PLUS : op==TOK_MINUSEQ ? TOK_MINUS : op==TOK_STAREQ ? TOK_STAR : op==TOK_SLASHEQ ? TOK_SLASH : op==TOK_ANDEQ ? TOK_AMP : op==TOK_OREQ ? TOK_BITOR : TOK_PERCENT;
            (void)binary_node(binary,left,right);
        }
        int n=new_expression(EX_ASSIGN,value_type(left),left,right);g_nodes[n].op=op;left=n;
    }
    g_expression_depth--;return left;
}
/* Follow only paths whose result is discarded. A call feeding a condition,
 * assignment, return or another argument has a consumer. */
static void diagnose_discard_value(int node,bool explicit_void)
{
    expression *e=&g_nodes[node];
    if(e->kind==EX_CALL) {
        int f=find_function(e->name);
        if(f>=0 && g_functions[f].contract.warn_unused) {
            char message[160];
            snprintf(message,sizeof(message),"ignoring result of '%s' declared warn_unused_result",e->name);
            native_diagnostic("unused-result",e->line,message);
        } else if(f>=0 && g_functions[f].contract.pure && !explicit_void) {
            /* Keep argument effects and reads at -O0. The pure contract
             * makes an unconsumed result diagnosable at the call site. */
            native_diagnostic("unused-value",e->line,g_functions[f].contract.const_function ?
                              "discarded result of const function" : "discarded result of pure function");
        }
    } else if(e->kind==EX_CAST || (e->kind==EX_STATEMENT && e->left>=0)) {
        diagnose_discard_value(e->left,explicit_void || g_types[e->type].kind==TY_VOID);
    } else if(e->kind==EX_BINARY && e->op==TOK_COMMA) {
        diagnose_discard_value(e->right,explicit_void);
    } else if(e->kind==EX_CONDITIONAL) {
        if(!e->omitted_middle) diagnose_discard_value(e->right,explicit_void);
        diagnose_discard_value(e->third,explicit_void);
    }
}
static void diagnose_discard(int node) { diagnose_discard_value(node,false); }

static int parse_comma_node(void)
{
    int n=parse_assignment_node();
    while(match_tok(TOK_COMMA)) {
        diagnose_discard(n);
        int right=parse_assignment_node();n=new_expression(EX_BINARY,value_type(right),n,right);g_nodes[n].op=TOK_COMMA;
    }
    return n;
}
static int parse_typeof_type(void)
{
    if(g_expression_depth==0) g_node_count=0;
    if(++g_expression_depth>128) type_error("typeof is too deeply nested");
    expect_tok(TOK_LPAREN,"'(' after typeof");
    int type;
    if(is_type_start()) {
        token *unused=NULL;type=parse_declarator_head(parse_type_specifier(),&unused,true);
        if(unused) type_error("identifier in typeof type");
        type=parse_array_declarator(type);
    } else {
        /* typeof(*p) can recover void without issuing a load from p. */
        g_typeof_depth++;
        type=g_nodes[parse_comma_node()].type;
        g_typeof_depth--;
    }
    expect_tok(TOK_RPAREN,"')' after typeof");
    g_expression_depth--;return type;
}
/* These private arithmetic leaves take their continuation in r5.
 * It follows the LI and branch in a non-wrapping image, so even at
 * base zero it cannot encode address zero. The helper saves the
 * frame pointer once in its shared body. No public C ABI change. */
static void emit_arithmetic_leaf(FILE *out,const char *target)
{
    int done=++g_label_counter;
    fprintf(out,"    li r5, .L%d\n    brnz r5, %s\n.L%d:\n",done,target,done);
}
static void emit_division(FILE *out,bool remainder)
{
    g_uses_divmod=true;
    emit_arithmetic_leaf(out,"__k3_divmod");
    if(remainder) fprintf(out,"    mov r0, r1\n");
}
static void emit_truth_value(FILE *out)
{
    int done=++g_label_counter;
    fprintf(out,"    brz r0, .L%d\n    ldi r0, #1\n.L%d:\n",done,done);
}
/* Discard the high trits by subtracting their exact contribution.
 * The left shift restores only trits previously shifted out of position,
 * so even the extreme balanced words do not overflow. */
static void emit_projection(FILE *out,int width,bool natural)
{
    fprintf(out,"    mov r5, r0\n    shri r5, #%d\n    shli r5, #%d\n    sub r0, r0, r5\n",width,width);
    if(natural) {
        int done=++g_label_counter;
        fprintf(out,"    brp r0, .L%d\n    brz r0, .L%d\n",done,done);
        fprintf(out,"    li r5, #%d\n    add r0, r0, r5\n.L%d:\n",width==9 ? 19683 : 387420489,done);
    }
}
static void emit_conversion(FILE *out,int type)
{
    enum type_kind kind=g_types[type].kind;
    if(kind==TY_BOOL) {
        emit_truth_value(out);
    } else if(kind==TY_CHAR || kind==TY_UCHAR || kind==TY_SHORT || kind==TY_USHORT) {
        int width=(kind==TY_SHORT || kind==TY_USHORT) ? 18 : 9;
        bool natural=kind==TY_UCHAR || kind==TY_USHORT;
        if(g_sections && natural) {
            /* Zero is already canonical. The return PC is always relocated. */
            int done=++g_label_counter;
            if(width==9) g_project_u9=true;
            else g_project_u18=true;
            fprintf(out,"    li r5, .L%d\n    brnz r0, __k3_project_u%d\n.L%d:\n",done,width,done);
        } else emit_projection(out,width,natural);
    }
}
static void emit_unsigned_operation(FILE *out,token_type op)
{
    if(op==TOK_PLUS || op==TOK_MINUS) {
        if(op==TOK_MINUS) fprintf(out,"    neg r1, r1\n");
        gen_index_scratch(out);fprintf(out,"    mov r0, r1\n");return;
    }
    const char *name;
    switch(op) {
    case TOK_STAR: g_unsigned_ops|=UWORD_MUL;name="mul";break;
    case TOK_SHL: g_unsigned_ops|=UWORD_SHL;name="shl";break;
    case TOK_SHR: g_unsigned_ops|=UWORD_SHR;name="shr";break;
    default: g_unsigned_ops|=UWORD_DIV;name="divmod";break;
    }
    if(op==TOK_SLASH || op==TOK_PERCENT) fprintf(out,"    ldi r2, #%d\n",op==TOK_PERCENT ? 1 : 0);
    fprintf(out,"    push r6\n    push r3\n    call fn___k3u_%s\n    pop r3\n    pop r6\n",name);
}
/* Operands are r0=left and r1=right. */
static bool diagnostic_literal(int n,int64_t *value)
{
    expression *e=&g_nodes[n];
    if(type_is_unsigned_word(value_type(n))) return false;
    if(e->kind==EX_NUMBER) { *value=e->value;return true; }
    if(e->kind==EX_UNARY && e->op==TOK_MINUS && g_nodes[e->left].kind==EX_NUMBER) {
        *value=-g_nodes[e->left].value;return true;
    }
    return false;
}
static bool diagnostic_compare(token_type op,int64_t a,int64_t b)
{
    switch(op) {
    case TOK_LT:return a<b;case TOK_LE:return a<=b;case TOK_GT:return a>b;
    case TOK_GE:return a>=b;case TOK_EQ:return a==b;case TOK_NEQ:return a!=b;
    default:return false;
    }
}
static void diagnose_binary(int n)
{
    expression *e=&g_nodes[n];int64_t value;
    if(e->op==TOK_SHL && diagnostic_literal(e->left,&value) && value<0)
        native_diagnostic("shift-negative-value",e->line,"negative native operand in a ternary left shift");
    if(e->op!=TOK_LT && e->op!=TOK_LE && e->op!=TOK_GT && e->op!=TOK_GE && e->op!=TOK_EQ && e->op!=TOK_NEQ) return;
    int left=value_type(e->left),right=value_type(e->right);
    if(type_is_integer(left) && type_is_integer(right) && type_is_unsigned_word(left)!=type_is_unsigned_word(right))
        native_diagnostic("sign-compare",e->line,"comparison mixes signed and natural native word domains");
    enum type_kind kind=g_types[value_type(e->left)].kind;
    int64_t min,max;
    if(kind==TY_CHAR) { min=-9841;max=9841; }
    else if(kind==TY_UCHAR) { min=0;max=19682; }
    else if(kind==TY_SHORT) { min=-193710244;max=193710244; }
    else if(kind==TY_USHORT) { min=0;max=387420488; }
    else return;
    if(diagnostic_literal(e->right,&value) && diagnostic_compare(e->op,min,value)==diagnostic_compare(e->op,max,value))
        native_diagnostic("type-limits",e->line,"comparison has a constant result over the native narrow-type range");
}
static void emit_compare(FILE *out,token_type op,bool natural)
{
    fprintf(out,"    cmp r2, r0, r1\n");
    if(natural && op!=TOK_EQ && op!=TOK_NEQ) {
        int negative=++g_label_counter,done=++g_label_counter;
        fprintf(out,"    brn r0, .L%d\n    brp r1, .L%d\n    brz r1, .L%d\n    ldi r2, #-1\n" K3_LOCAL_JUMP,negative,done,done,done);
        fprintf(out,".L%d:\n    brn r1, .L%d\n    ldi r2, #1\n.L%d:\n",negative,done,done);
    }
}
static void emit_compare_jump(FILE *out,token_type op,int yes)
{
    if(op==TOK_EQ || op==TOK_LE || op==TOK_GE) fprintf(out,"    brz r2, .L%d\n",yes);
    if(op==TOK_NEQ) fprintf(out,"    brnz r2, .L%d\n",yes);
    if(op==TOK_LT || op==TOK_LE) fprintf(out,"    brn r2, .L%d\n",yes);
    if(op==TOK_GT || op==TOK_GE) fprintf(out,"    brp r2, .L%d\n",yes);
}
static void emit_binary_value(FILE *out,token_type op,int left_type,int right_type)
{
    bool ap=type_is_pointer(left_type),bp=type_is_pointer(right_type);
    bool natural=!ap && !bp && ((op==TOK_SHL || op==TOK_SHR) ? type_is_unsigned_word(left_type) :
                 (type_is_unsigned_word(left_type) || type_is_unsigned_word(right_type)));
    if(g_wrap_signed && !ap && !bp && (op==TOK_PLUS || op==TOK_MINUS || op==TOK_STAR)) {
        emit_unsigned_operation(out,op);
    } else if(natural && (op==TOK_PLUS || op==TOK_MINUS || op==TOK_STAR || op==TOK_SLASH || op==TOK_PERCENT || op==TOK_SHL || op==TOK_SHR)) {
        emit_unsigned_operation(out,op);
    } else if((op==TOK_PLUS || op==TOK_MINUS) && (ap || bp)) {
        int pointer=ap ? left_type : right_type;
        int size=pointer_stride(pointer);
        if(ap && bp && !size) type_error("pointer difference requires a nonzero element extent");
        if(ap) fprintf(out,"    mov r2, r0\n    mov r0, r1\n    mov r1, r2\n");
        if(op==TOK_MINUS) fprintf(out,"    neg r0, r0\n");
        if(!(ap && bp) && size!=1) {
            if(g_wrap_pointers) { fprintf(out,"    push r1\n    li r1, #%d\n",size);emit_unsigned_operation(out,TOK_STAR);fprintf(out,"    pop r1\n"); }
            else fprintf(out,"    li r2, #%d\n    mul r0, r0, r2\n",size);
        }
        gen_index_scratch(out);fprintf(out,"    mov r0, r1\n");
        if(ap && bp && size!=1) { fprintf(out,"    li r1, #%d\n",size);emit_division(out,false); }
    } else if(op==TOK_PLUS) fprintf(out,"    add r0, r0, r1\n");
    else if(op==TOK_MINUS) fprintf(out,"    sub r0, r0, r1\n");
    else if(op==TOK_STAR) fprintf(out,"    mul r0, r0, r1\n");
    else if(op==TOK_SLASH || op==TOK_PERCENT) emit_division(out,op==TOK_PERCENT);
    else if(op==TOK_AMP || op==TOK_BITOR) {
        g_uses_lattice=true;
        fprintf(out,"    ldi r2, #%d\n",op==TOK_BITOR ? 1 : 0);
        emit_arithmetic_leaf(out,"__k3_lattice");
    }
    else if(op==TOK_SHL || op==TOK_SHR) fprintf(out,"    %s r0, r0, r1\n",op==TOK_SHL ? "shl" : "shr");
    else {
        emit_compare(out,op,ap || bp || natural);
        int yes=++g_label_counter;
        fprintf(out,"    ldi r0, #1\n");
        emit_compare_jump(out,op,yes);
        fprintf(out,"    ldi r0, #0\n.L%d:\n",yes);
    }
}
/* Only a direct frame object or named storage has an address we can
 * form after evaluating a store's RHS. A by-value record parameter
 * contains an address rather than the record itself. */
static bool fixed_lvalue(int n)
{
    while(g_nodes[n].kind==EX_MEMBER) n=g_nodes[n].left;
    return g_nodes[n].kind==EX_VARIABLE && g_nodes[n].local && !g_nodes[n].record_parameter;
}
static void emit_address(FILE *out,int n)
{
    expression *e=&g_nodes[n];
    if(e->kind==EX_VARIABLE) {
        if(e->local) {
            emit_integer_load(out,1,e->value);
            fprintf(out,"    add r1, r3, r1\n");
        }
        else fprintf(out,"    li r1, g_%s\n",g_globals[e->reference]);
        if(e->record_parameter) fprintf(out,"    load r1, [r1]\n");
    } else if((e->kind==EX_CALL || e->kind==EX_INDIRECT_CALL || e->kind==EX_ASSIGN) && g_types[e->type].kind==TY_STRUCT) {
        emit_value(out,n);
        fprintf(out,"    mov r1, r0\n");
    } else if(e->kind==EX_STATEMENT && (e->statement_lvalue || g_types[e->type].kind==TY_STRUCT)) fputs(g_fragments[e->reference],out);
    else if(e->kind==EX_STRING) {
        g_addressed_literal[e->value]=true;
        fprintf(out,"    li r1, __str_%lld\n",(long long)e->value);
    }
    else if(e->kind==EX_FUNCTION) fprintf(out,"    li r1, fn_%s\n",e->name);
    else if(e->kind==EX_DEREFERENCE) { emit_value(out,e->left);fprintf(out,"    mov r1, r0\n"); }
    else if(e->kind==EX_MEMBER) {
        /* Fold nested field displacements, never the base evaluation.
         * Frame storage is contiguous within the checked stack range.
         * For all other bases use the full modulo-3^27 address helper. */
        int base=n;
        int64_t offset=0;
        do {
            offset+=g_nodes[base].value;
            base=g_nodes[base].left;
        } while(g_nodes[base].kind==EX_MEMBER);
        expression *root=&g_nodes[base];
        if(root->kind==EX_VARIABLE && root->local && !root->record_parameter) {
            emit_integer_load(out,1,root->value+offset);
            fprintf(out,"    add r1, r3, r1\n");
        } else {
            emit_address(out,base);
            if(offset) { emit_integer_load(out,0,offset);gen_index_scratch(out); }
        }
    } else type_error("expression has no lvalue address");
}
/* Arguments were evaluated left-to-right onto the stack. For a larger
 * call, reverse that block, then pop the register arguments. The remaining
 * ascending argument words start at callee entry+2, preserving the old ABI. */
static void emit_stack_arguments(FILE *out,int count)
{
    for(int i=0;i<count/2;i++) {
        fprintf(out,"    li r0, #%d\n    add r0, r7, r0\n",i);
        fprintf(out,"    li r1, #%d\n    add r1, r7, r1\n",count-1-i);
        fprintf(out,"    load r2, [r0]\n    load r4, [r1]\n    store r4, [r0]\n    store r2, [r1]\n");
    }
    fprintf(out,"    pop r0\n    pop r1\n    pop r2\n    pop r4\n");
}
static void emit_record_copy(FILE *out,int type);
static size_t reserve_call_record(int type)
{
    int words=type_words(type);
    if(!g_in_function || words<=0 || (size_t)words>K3_MAX_WORDS-g_frame_words)
        type_error("invalid aggregate call slot");
    g_frame_words+=(size_t)words;
    if(g_frame_words>g_frame_max) g_frame_max=g_frame_words;
    return g_frame_words;
}
static void emit_named_call(FILE *out,const char *name,const char *label)
{
    int direct=find_function(name);
    if(direct>=0 && g_functions[direct].contract.force_inline) {
        int id=g_functions[direct].template_id;
        if(id<0) type_error("recursive forced inline call");
        /* Generated .L labels are private to each expansion. Prefix both
         * references and definitions, including nested inline expansions.
         * User assembly is disallowed in templates. */
        const char *code=g_fragments[id],*next;
        int expansion=++g_label_counter;
        while((next=strstr(code,".L"))!=NULL) {
            size_t length=(size_t)(next-code);
            if(fwrite(code,1,length,out)!=length) type_error("cannot write inline expansion");
            fprintf(out,".Li%d_",expansion);
            code=next+2;
        }
        fputs(code,out);
    } else if(label) fprintf(out,"    call %s\n",label);
    else {
        if(g_link_symbols) fprintf(out,"    .extern fn_%s\n",name);
        /* A return PC inside a non-wrapping image is strictly positive
         * as an address, hence nonzero even above the balanced midpoint.
         * REL17 spans the image. Keep nullable weak imports absolute. */
        if(g_sections && g_link_symbols && direct>=0 && !g_functions[direct].contract.weak) {
            int resume=++g_label_counter;
            fprintf(out,"    li r6, .L%d\n    brnz r6, fn_%s\n.L%d:\n",resume,name,resume);
        } else fprintf(out,"    call fn_%s\n",name);
        int target=find_function(name);
        if(target>=0 && g_functions[target].contract.no_return) {
            int bad=++g_label_counter;
            fprintf(out,".L%d:\n    trap #-1\n" K3_LOCAL_JUMP,bad,bad);
            return;
        }
    }
}

static bool emit_result_slot(FILE *out,expression *e)
{
    /* A fixed aggregate return takes one caller-owned address
     * immediately beyond the existing stack arguments. Push it first so
     * all scalar registers and the SP+2 overflow convention stay intact. */
    bool aggregate=g_types[e->type].kind==TY_STRUCT;
    if(aggregate) {
        size_t offset=reserve_call_record(e->type);
        fprintf(out,"    li r1, #-%zu\n    add r1, r3, r1\n    push r1\n",offset);
    }
    return aggregate;
}

static void emit_record_argument(FILE *out,int arg,int type)
{
    /* Snapshot each record before evaluating the next argument.
     * Its private address consumes one normal argument slot. */
    /* GNU empty records still occupy one T27 argument slot. Give the
     * parameter a private address, evaluate the source once and copy no
     * cells. A one-cell anchor keeps simultaneous parameters distinct. */
    int words=type_words(type);
    size_t offset=reserve_call_record(words ? type : 1);
    emit_address(out,arg);
    fprintf(out,"    li r2, #-%zu\n    add r2, r3, r2\n    push r2\n",offset);
    if(words) emit_record_copy(out,type);
}

/* A suffix of simple arguments can be evaluated directly into ABI
 * registers. Do not commute loads (including volatile ones), and never
 * keep a register live across a nested call or a conversion helper. */
static bool direct_operand(int n)
{
    expression *arg=&g_nodes[n];
    if(arg->kind==EX_NUMBER || arg->kind==EX_STRING || arg->kind==EX_FUNCTION) return true;
    if(arg->kind==EX_ADDRESS) return g_nodes[arg->left].kind==EX_VARIABLE;
    if(arg->kind!=EX_VARIABLE) return false;
    enum type_kind kind=g_types[arg->type].kind;
    return kind==TY_WORD || kind==TY_UNSIGNED_WORD || kind==TY_POINTER ||
           kind==TY_ENUM || kind==TY_ARRAY;
}
static bool direct_argument(expression *call,int i,int f)
{
    if(f>=0 && i<g_functions[f].arity) {
        enum type_kind dest=g_types[g_functions[f].parameter_types[i]].kind;
        if(dest!=TY_WORD && dest!=TY_UNSIGNED_WORD && dest!=TY_POINTER && dest!=TY_ENUM)
            return false;
    }
    return direct_operand(call->arguments[i]);
}
static void emit_direct_argument(FILE *out,int n,int reg)
{
    expression *arg=&g_nodes[n];
    if(arg->kind==EX_NUMBER) { emit_integer_load(out,reg,arg->value);return; }
    if(arg->kind==EX_STRING) {
        g_addressed_literal[arg->value]=true;
        fprintf(out,"    li r%d, __str_%lld\n",reg,(long long)arg->value);
        return;
    }
    if(arg->kind==EX_FUNCTION) { fprintf(out,"    li r%d, fn_%s\n",reg,arg->name);return; }
    bool address=arg->kind==EX_ADDRESS;
    if(address) arg=&g_nodes[arg->left];
    if(arg->local) {
        emit_integer_load(out,reg,arg->value);
        fprintf(out,"    add r%d, r3, r%d\n",reg,reg);
    } else fprintf(out,"    li r%d, g_%s\n",reg,g_globals[arg->reference]);
    if(arg->record_parameter || (!address && g_types[arg->type].kind!=TY_ARRAY))
        fprintf(out,"    load r%d, [r%d]\n",reg,reg);
}
static void emit_call_value(FILE *out,expression *e)
{
    if(!strcmp(e->name,"__builtin_frame_address")) {
        /* r3 points at the caller frame and link saved at function entry. */
        fprintf(out,"    mov r0, r3\n");return;
    }
    if(!strcmp(e->name,"__builtin_return_address")) {
        /* T27 callers save and restore the link register around nested calls. */
        fprintf(out,"    mov r0, r6\n");return;
    }
    if(strcmp(e->name,"__builtin_k3_current_ip")==0) {
        int label=++g_label_counter;
        fprintf(out,".Lip%d:\n    li r0, .Lip%d\n",label,label);
        return;
    }
    if(strcmp(e->name,"__builtin_constant_p")==0) {
        fprintf(out,"    li r0, #%d\n",constant_query(e->arguments[0]));return;
    }
    bool aggregate=emit_result_slot(out,e);
    static const int registers[5]={0,1,2,4,5};
    int f=find_function(e->name),prefix=e->argc;
    if(prefix<=4) {
        while(prefix>1 && direct_argument(e,prefix-1,f)) prefix--;
    }
    bool tail_register=prefix>0 && prefix<=4 &&
        g_types[value_type(e->arguments[prefix-1])].kind!=TY_STRUCT;
    for(int i=0;i<prefix;i++) {
        int arg=e->arguments[i],type=value_type(arg);
        if(g_types[type].kind==TY_STRUCT) {
            emit_record_argument(out,arg,type);
            continue;
        }
        emit_value(out,arg);
        if(f>=0) emit_conversion(out,i<g_functions[f].arity ? g_functions[f].parameter_types[i] : integer_promotion_type(value_type(e->arguments[i])));
        if(!tail_register || i+1!=prefix) fprintf(out,"    push r0\n");
    }
    if(strcmp(e->name,"print")==0 || strcmp(e->name,"putc")==0 || strcmp(e->name,"puts")==0) {
        if(!tail_register) fprintf(out,"    pop r0\n");
        fprintf(out,"    trap #%d\n",strcmp(e->name,"print")==0 ? 3 : strcmp(e->name,"puts")==0 ? 4 : 1);
        if(strcmp(e->name,"print")==0) fprintf(out,"    ldi r0, #10\n    trap #1\n");
        return;
    }
    if(strcmp(e->name,"halt")==0) { fprintf(out,"    halt\n");return; }
    if(strcmp(e->name,"__builtin_k3_compiler_barrier")==0) {
        fprintf(out,"    nop ; native ordered compiler barrier\n");return;
    }
    if(strcmp(e->name,"__builtin_trap")==0) {
        int label=++g_label_counter;
        fprintf(out,".L%d:\n    trap #-1\n" K3_LOCAL_JUMP,label,label);return;
    }
    const char *label=NULL;
    if(u32_builtin(e->name,&label)>=0) g_uses_u32=true;
    if(e->argc>5) emit_stack_arguments(out,e->argc);
    else {
        if(tail_register && prefix>1)
            fprintf(out,"    mov r%d, r0\n",registers[prefix-1]);
        for(int i=prefix;i<e->argc;i++) emit_direct_argument(out,e->arguments[i],registers[i]);
        for(int i=prefix-1-tail_register;i>=0;i--) fprintf(out,"    pop r%d\n",registers[i]);
        if(e->argc==5) fprintf(out,"    push r5\n");
    }
    fprintf(out,"    push r6\n    push r3\n");
    emit_named_call(out,e->name,label);
    fprintf(out,"    pop r3\n    pop r6\n");
    if(e->argc>=5) fprintf(out,"    addi r7, #%d\n",e->argc-4);
    if(aggregate) fprintf(out,"    pop r0\n");
}
static void emit_binary_rhs(FILE *out,expression *e)
{
    if(direct_operand(e->right)) emit_direct_argument(out,e->right,1);
    else {
        fprintf(out,"    push r0\n");emit_value(out,e->right);fprintf(out,"    mov r1, r0\n    pop r0\n");
    }
}

/* Branch-only contexts do not need a materialized C Boolean. Split
 * short circuits before evaluating the right operand. Preserve the
 * natural ordering correction across the T27 signed representation cut. */
static void emit_test_jump(FILE *out,int n,bool when_true,int label)
{
    expression *e=&g_nodes[n];
    token_type op=e->op;
    if(e->kind==EX_UNARY && op==TOK_NOT) {
        emit_test_jump(out,e->left,!when_true,label);
        return;
    }
    if(e->kind==EX_BINARY && (op==TOK_ANDAND || op==TOK_OROR)) {
        bool shortcut=op==TOK_OROR;
        int64_t left;
        if(g_sections && constant_query(e->left) && evaluate_constant(e->left,&left)) {
            if((left!=0)!=shortcut) emit_test_jump(out,e->right,when_true,label);
            else if(shortcut==when_true) fprintf(out,K3_LOCAL_JUMP,label);
            return;
        }
        int skip=shortcut==when_true ? label : ++g_label_counter;
        emit_test_jump(out,e->left,shortcut,skip);
        emit_test_jump(out,e->right,when_true,label);
        if(shortcut!=when_true) fprintf(out,".L%d:\n",skip);
        return;
    }
    if(e->kind==EX_BINARY && (op==TOK_EQ || op==TOK_NEQ || op==TOK_LT ||
                              op==TOK_LE || op==TOK_GT || op==TOK_GE)) {
        diagnose_binary(n);
        emit_value(out,e->left);
        if(!when_true) {
            switch(op) {
            case TOK_EQ: op=TOK_NEQ;break;
            case TOK_NEQ: op=TOK_EQ;break;
            case TOK_LT: op=TOK_GE;break;
            case TOK_LE: op=TOK_GT;break;
            case TOK_GT: op=TOK_LE;break;
            default: op=TOK_LT;break;
            }
        }
        expression *rhs=&g_nodes[e->right];
        if((op==TOK_EQ || op==TOK_NEQ) && rhs->kind==EX_NUMBER && !rhs->value) {
            emit_cond_jump(out,op==TOK_EQ ? "brz" : "brnz",label);
            return;
        }
        emit_binary_rhs(out,e);
        int a=value_type(e->left),b=value_type(e->right);
        emit_compare(out,op,type_is_pointer(a) || type_is_pointer(b) ||
                     type_is_unsigned_word(a) || type_is_unsigned_word(b));
        emit_compare_jump(out,op,label);
        return;
    }
    emit_value(out,n);
    emit_cond_jump(out,when_true ? "brnz" : "brz",label);
}
static void emit_value(FILE *out,int n)
{
    expression *e=&g_nodes[n];
    switch(e->kind) {
    case EX_OFFSET_INDEX: {
        int bad=++g_label_counter,good=++g_label_counter;
        emit_value(out,e->left);
        /* Natural indices in the negative half of the T27 encoding
         * also exceed every representable object bound. */
        fprintf(out,"    brn r0, .L%d\n    li r1, #%lld\n    sub r1, r1, r0\n",bad,(long long)e->value);
        fprintf(out,"    brp r1, .L%d\n.L%d:\n    trap #-1\n" K3_LOCAL_JUMP ".L%d:\n",good,bad,bad,good);
        break;
    }
    case EX_VA:emit_va_value(out,e);break;
    case EX_NUMBER:emit_integer_load(out,0,e->value);break;
    case EX_STRING:case EX_FUNCTION:emit_address(out,n);fprintf(out,"    mov r0, r1\n");break;
    case EX_VARIABLE:case EX_DEREFERENCE:case EX_MEMBER:
        emit_address(out,n);
        if(g_types[e->type].kind==TY_ARRAY || g_types[e->type].kind==TY_FUNCTION) fprintf(out,"    mov r0, r1\n");
        else {
            if(g_types[e->type].kind==TY_STRUCT) type_error("aggregate values require an address; by-value structs are unsupported");
            fprintf(out,"    load r0, [r1]\n");emit_conversion(out,e->type);
        }
        break;
    case EX_STATEMENT:
        fputs(g_fragments[e->reference],out);
        if(e->statement_lvalue && g_types[e->type].kind!=TY_STRUCT) {
            if(g_types[e->type].kind==TY_ARRAY || g_types[e->type].kind==TY_FUNCTION) fprintf(out,"    mov r0, r1\n");
            else { fprintf(out,"    load r0, [r1]\n");emit_conversion(out,e->type); }
        }
        break;
    case EX_ADDRESS:emit_address(out,e->left);fprintf(out,"    mov r0, r1\n");break;
    case EX_CAST:
        if(g_types[e->type].kind==TY_VOID &&
           g_types[g_nodes[e->left].type].kind==TY_STRUCT && !type_words(g_nodes[e->left].type))
            emit_address(out,e->left);
        else { emit_value(out,e->left);emit_conversion(out,e->type); }
        break;
    case EX_CALL:emit_call_value(out,e);break;
    case EX_INDIRECT_CALL: {
        native_signature *signature=&g_signatures[g_types[g_types[value_type(e->left)].base].base];
        fprintf(out,"    push r6\n");emit_value(out,e->left);fprintf(out,"    push r0\n");
        bool aggregate=emit_result_slot(out,e);
        for(int i=0;i<e->argc;i++) {
            int arg=e->arguments[i],type=value_type(arg);
            if(g_types[type].kind==TY_STRUCT) {
                emit_record_argument(out,arg,type);
                continue;
            }
            emit_value(out,arg);
            emit_conversion(out,i<signature->count ? signature->parameters[i] : integer_promotion_type(type));
            fprintf(out,"    push r0\n");
        }
        static const int registers[4]={0,1,2,4};
        if(e->argc>4) emit_stack_arguments(out,e->argc);
        else for(int i=e->argc-1;i>=0;i--) fprintf(out,"    pop r%d\n",registers[i]);
        /* Target sits above the overflow slots and optional result address. */
        int spill=e->argc>4 ? e->argc-4 : 0;
        fprintf(out,"    li r5, #%d\n    add r5, r7, r5\n    load r5, [r5]\n",spill+aggregate);
        fprintf(out,"    push r6\n    push r3\n    call r5\n    pop r3\n    pop r6\n");
        if(spill) fprintf(out,"    addi r7, #%d\n",spill);
        if(aggregate) fprintf(out,"    pop r0\n");
        fprintf(out,"    pop r5\n");
        fprintf(out,"    pop r6\n");break;
    }
    case EX_UNARY:
        emit_value(out,e->left);
        if(e->op==TOK_MINUS) fprintf(out,"    neg r0, r0\n");
        if(e->op==TOK_NOT) {
            int yes=++g_label_counter,done=++g_label_counter;
            fprintf(out,"    brz r0, .L%d\n    ldi r0, #0\n" K3_LOCAL_JUMP ".L%d:\n    ldi r0, #1\n.L%d:\n",yes,done,yes,done);
        }
        break;
    case EX_INCREMENT:
        /* The index leaf saves r2/r4 and scalar conversion only uses r5.
         * Keep the lvalue and old value live without touching the stack. */
        emit_address(out,e->left);fprintf(out,"    mov r2, r1\n    load r0, [r1]\n");
        if(e->postfix) fprintf(out,"    mov r4, r0\n");
        if(type_is_pointer(e->type) || type_is_unsigned_word(e->type) || g_wrap_signed) {
            int step=(type_is_pointer(e->type) ? pointer_stride(e->type) : 1)*(e->op==TOK_INC ? 1 : -1);
            fprintf(out,"    mov r1, r0\n");emit_integer_load(out,0,step);gen_index_scratch(out);fprintf(out,"    mov r0, r1\n");
        } else fprintf(out,"    addi r0, #%d\n",e->op==TOK_INC ? 1 : -1);
        emit_conversion(out,e->type);
        fprintf(out,"    store r0, [r2]\n");
        if(e->postfix) fprintf(out,"    mov r0, r4\n");
        break;
    case EX_ASSIGN:
        if(e->op==TOK_ASSIGN && g_types[e->type].kind!=TY_STRUCT && direct_operand(e->right)) {
            emit_address(out,e->left);
            emit_direct_argument(out,e->right,0);
            emit_conversion(out,e->type);
            fprintf(out,"    store r0, [r1]\n");
            break;
        }
        if(e->op==TOK_ASSIGN && g_types[e->type].kind!=TY_STRUCT &&
           (g_nodes[e->left].kind==EX_VARIABLE || fixed_lvalue(e->left))) {
            emit_value(out,e->right);
            emit_conversion(out,e->type);
            emit_address(out,e->left);
            fprintf(out,"    store r0, [r1]\n");
            break;
        }
        emit_address(out,e->left);fprintf(out,"    push r1\n");
        if(g_types[e->type].kind==TY_STRUCT) {
            /* Both operands execute even for GNU empty structures. */
            emit_address(out,e->right);
            fprintf(out,"    pop r2\n    push r2\n");
            if(type_words(e->type)) emit_record_copy(out,e->type);
            fprintf(out,"    pop r0\n");
            break;
        }
        if(e->op==TOK_ASSIGN) emit_value(out,e->right);
        else {
            fprintf(out,"    load r0, [r1]\n");
            emit_binary_rhs(out,e);
            token_type op=e->op==TOK_PLUSEQ ? TOK_PLUS : e->op==TOK_MINUSEQ ? TOK_MINUS : e->op==TOK_STAREQ ? TOK_STAR : e->op==TOK_SLASHEQ ? TOK_SLASH : e->op==TOK_ANDEQ ? TOK_AMP : e->op==TOK_OREQ ? TOK_BITOR : TOK_PERCENT;
            emit_binary_value(out,op,value_type(e->left),value_type(e->right));
        }
        emit_conversion(out,e->type);
        fprintf(out,"    pop r1\n    store r0, [r1]\n");break;
    case EX_CONDITIONAL: {
        int64_t folded;
        if(constant_query(e->left) && evaluate_constant(e->left,&folded)) {
            emit_value(out,folded ? (e->omitted_middle ? e->left : e->right) : e->third);
            break;
        }
        int no=++g_label_counter,done=++g_label_counter;
        if(e->omitted_middle) {
            emit_value(out,e->left);emit_cond_jump(out,"brz",no);
        } else {
            emit_test_jump(out,e->left,false,no);
            emit_value(out,e->right);
        }
        fprintf(out,K3_LOCAL_JUMP ".L%d:\n",done,no);emit_value(out,e->third);fprintf(out,".L%d:\n",done);break;
    }
    case EX_BINARY:
        diagnose_binary(n);
        if(g_sections && (e->op==TOK_ANDAND || e->op==TOK_OROR)) {
            int64_t left;
            if(constant_query(e->left) && evaluate_constant(e->left,&left)) {
                if((left!=0)==(e->op==TOK_OROR)) emit_integer_load(out,0,left!=0);
                else { emit_value(out,e->right);emit_truth_value(out); }
                break;
            }
        }
        emit_value(out,e->left);
        if(e->op==TOK_COMMA) { emit_value(out,e->right);break; }
        if(e->op==TOK_ANDAND || e->op==TOK_OROR) {
            int shortcut=++g_label_counter;
            emit_cond_jump(out,e->op==TOK_ANDAND ? "brz" : "brnz",shortcut);
            emit_value(out,e->right);
            fprintf(out,".L%d:\n",shortcut);
            emit_truth_value(out);
        } else {
            emit_binary_rhs(out,e);
            emit_binary_value(out,e->op,value_type(e->left),value_type(e->right));
        }
        break;
    }
}
static int parse_expression_mode(FILE *out,bool discard)
{
    reset_expression_arena();int n=parse_comma_node();
    if(discard) diagnose_discard(n);
    g_last_expression_type=value_type(n);
    g_expression_noreturn=false;
    if(g_nodes[n].kind==EX_CALL) {
        const char *name=g_nodes[n].name;
        int target=find_function(name);
        g_expression_noreturn=!strcmp(name,"__builtin_trap") || !strcmp(name,"halt") ||
            (target>=0 && g_functions[target].contract.no_return);
    }
    emit_value(out,n);
    return g_last_expression_type;
}
static int parse_expression_value(FILE *out) { return parse_expression_mode(out,false); }
static void parse_expression(FILE *out) { (void)parse_expression_value(out); }
static void parse_discarded_expression(FILE *out) { (void)parse_expression_mode(out,true); }
static int parse_initializer_value(FILE *out,int destination)
{
    reset_expression_arena();int n=parse_assignment_node();
    if(!type_assignable(destination,value_type(n))) type_error("incompatible initializer");
    emit_value(out,n);emit_conversion(out,destination);return n;
}
