/* SPDX-License-Identifier: EUPL-1.2 */
static void emit_function_return(FILE *out);
static void parse_native_asm(FILE *out);
static FILE *compiler_stage(void);
static int retain_statement_fragment(FILE *file);
static void compiler_copy_stage(FILE *out,FILE *stage);
static int64_t parse_const_int(const char *what)
{
    int type;
    return parse_integer_constant_expression(what,&type);
}
static int64_t convert_constant(int64_t value,int type)
{
    enum type_kind kind=g_types[type].kind;
    if(kind==TY_BOOL) return value!=0;
    if(kind==TY_CHAR || kind==TY_UCHAR || kind==TY_SHORT || kind==TY_USHORT) {
        int64_t range=(kind==TY_SHORT || kind==TY_USHORT) ? 387420489 : 19683;
        int64_t limit=(range-1)/2;value%=range;
        if(kind==TY_UCHAR || kind==TY_USHORT) { if(value<0) value+=range; }
        else if(value>limit) value-=range;
        else if(value< -limit) value+=range;
    }
    return value;
}
static void constant_pointer_node(int n,int64_t *value,char *reference);
static void add_static_displacement(int64_t *value,const char *reference,int64_t delta)
{
    const int64_t limit=INT64_C(3812798742493),range=INT64_C(7625597484987);
    if(reference[0]) {
        if(g_wrap_pointers) { *value=constant_wrap(*value+delta);return; }
        if(delta>limit || delta< -limit || *value+delta>limit || *value+delta< -limit)
            type_error("static address addend exceeds native signed word range");
        *value+=delta;
    } else {
        if(g_wrap_pointers) { *value=constant_wrap(*value+delta);return; }
        int64_t address=*value<0 ? range+*value : *value;
        if(delta< -address || delta>=range-address)
            type_error("static address exceeds native logical namespace");
        address+=delta;*value=address>limit ? address-range : address;
    }
}
static void constant_object_address(int n,int64_t *value,char *reference)
{
    expression *e=&g_nodes[n];
    if(e->kind==EX_VARIABLE && !e->local) {
        snprintf(reference,MAX_IDENT+16,"g_%s",g_globals[e->reference]);return;
    }
    if(e->kind==EX_FUNCTION) {
        int target=find_function(e->name);
        g_functions[target].reachable=true;
        g_functions[target].address_taken=true;
        snprintf(reference,MAX_IDENT+16,"fn_%s",e->name);
        return;
    }
    if(e->kind==EX_STRING) { g_addressed_literal[e->value]=true;snprintf(reference,MAX_IDENT+16,"__str_%lld",(long long)e->value);return; }
    if(e->kind==EX_DEREFERENCE) { constant_pointer_node(e->left,value,reference);return; }
    if(e->kind==EX_MEMBER) {
        constant_object_address(e->left,value,reference);
        add_static_displacement(value,reference,e->value);return;
    }
    type_error("initializer does not name a static object address");
}
static void constant_pointer_node(int n,int64_t *value,char *reference)
{
    expression *e=&g_nodes[n];
    if(type_is_integer(value_type(n)) && evaluate_constant(n,value)) return;
    if(e->kind==EX_NUMBER) { *value=e->value;return; }
    if(e->kind==EX_CAST) {
        constant_pointer_node(e->left,value,reference);
        enum type_kind kind=g_types[e->type].kind;
        if(reference[0] && (kind==TY_CHAR || kind==TY_UCHAR || kind==TY_BOOL))
            type_error("narrowed address is not a static pointer constant");
        if(!reference[0]) *value=convert_constant(*value,e->type);
        return;
    }
    if(e->kind==EX_CONDITIONAL) {
        int64_t condition;
        if(!evaluate_constant(e->left,&condition)) type_error("nonconstant static pointer condition");
        constant_pointer_node(condition ? (e->omitted_middle ? e->left : e->right) : e->third,value,reference);
        return;
    }
    if(e->kind==EX_BINARY && (e->op==TOK_PLUS || e->op==TOK_MINUS)) {
        int pointer=e->left,index=e->right;
        if(!type_is_pointer(value_type(pointer))) { pointer=e->right;index=e->left; }
        if(!type_is_pointer(value_type(pointer)) || !type_is_integer(value_type(index)))
            type_error("static address arithmetic requires one pointer and one constant index");
        int64_t delta;
        if(!evaluate_constant(index,&delta)) type_error("static address index is not constant");
        if(!g_wrap_pointers && type_is_unsigned_word(value_type(index)) && delta<0)
            type_error("static address index exceeds native signed word range");
        int stride=pointer_stride(value_type(pointer));
        const int64_t limit=INT64_C(3812798742493);
        if(!stride) delta=0;
        else if(g_wrap_pointers) delta=constant_product(delta,stride);
        else {
            if(delta>limit/stride || delta< -limit/stride)
                type_error("static address stride exceeds native signed word range");
            delta*=stride;
        }
        if(e->op==TOK_MINUS) delta=-delta;
        constant_pointer_node(pointer,value,reference);
        add_static_displacement(value,reference,delta);return;
    }
    if(e->kind==EX_ADDRESS) { constant_object_address(e->left,value,reference);return; }
    if(e->kind==EX_FUNCTION || e->kind==EX_STRING ||
       (g_types[e->type].kind==TY_ARRAY && is_lvalue(n))) {
        constant_object_address(n,value,reference);return;
    }
    type_error("initializer is not a supported static pointer constant");
}
static void parse_pointer_initializer(int type,int64_t *value,char *reference)
{
    reset_expression_arena();int n=parse_assignment_node();
    if(!type_assignable(type,value_type(n))) type_error("incompatible static pointer initializer");
    constant_pointer_node(n,value,reference);
}
static void emit_local_store(FILE *out,int local,int offset)
{
    /* A constant subobject index belongs to the same allocated frame.
     * Fold it into the displacement before address formation. No encoded
     * pointer increment is needed, and r0 retains the initializer. */
    const var_symbol *slot=&g_locals[local];
    if(offset<0 || offset>=slot->size) type_error("initializer outside local frame slot");
    emit_integer_load(out,1,offset-slot->index-slot->size);
    fprintf(out,"    add r1, r3, r1\n    store r0, [r1]\n");
}
/* r1 addresses the source. r2 addresses a disjoint caller-frame
 * destination. Source objects can straddle the balanced address cut. */
static void emit_record_copy(FILE *out,int type)
{
    if(type_words(type)<=0) type_error("empty aggregate copy is unsupported");
    int loop=++g_label_counter,done=++g_label_counter;
    fprintf(out,"    li r4, #%d\n.L%d:\n",type_words(type),loop);
    fprintf(out,"    load r0, [r1]\n    store r0, [r2]\n    addi r4, #-1\n    brz r4, .L%d\n",done);
    fprintf(out,"    addi r2, #1\n    ldi r0, #1\n");
    gen_index_addr(out);
    fprintf(out,K3_LOCAL_JUMP ".L%d:\n",loop,done);
}

static void record_source(FILE *out,int type,int node)
{
    if(unqualified_type(type)!=unqualified_type(g_nodes[node].type))
        type_error("incompatible aggregate result");
    emit_address(out,node);
}
static int complete_static_array(int type,size_t i);
#include "k3cc_init.inc"

/* A block-scope compound literal owns one slot for the enclosing block.
 * Re-evaluate its initializer each time control reaches the expression. */
static int parse_record_literal(int type)
{
    if(!g_in_function || !g_block_depth) type_error("compound literal requires block storage");
    if(g_statement_parse_depth>=64 || g_local_count==MAX_VARS) type_error("compound literal nesting exceeds capacity");
    int words=type_words(type);
    if((size_t)words>K3_MAX_WORDS-g_frame_words) type_error("compound literal exceeds frame capacity");
    int index=(int)g_local_count++;
    g_locals[index]=(var_symbol){.used=true,.index=(int)g_frame_words,.size=words,
                                .type=type,.struct_idx=g_types[type].base};
    g_frame_words+=(size_t)words;
    if(g_frame_words>g_frame_max) g_frame_max=g_frame_words;
    FILE *body=compiler_stage();
    initializer_target target={.out=body,.local=index};
    g_statement_parse_depth++;
    parse_object_initializer(&target,type,0,0);
    g_statement_parse_depth--;
    gen_local_addr(body,index);
    int result=new_expression(EX_STATEMENT,type,-1,-1);
    g_nodes[result].statement_lvalue=true;
    g_nodes[result].reference=retain_statement_fragment(body);
    return result;
}
static void diagnose_locals(size_t first)
{
    for(size_t i=first;i<g_local_count;i++) {
        var_symbol *local=&g_locals[i];
        if(local->diagnosed || local->used) continue;
        char detail[160];snprintf(detail,sizeof(detail),"unused %s '%s'",local->parameter ? "parameter" : "variable",local->name);
        native_diagnostic(local->parameter ? "unused-parameter" : "unused-variable",local->line,detail);
        local->diagnosed=true;
    }
}
static void parse_typedef_declaration(void)
{
    expect_tok(TOK_TYPEDEF,"typedef");int base=parse_type_specifier();
    do {
        token *name=NULL;
        int type;
        if(cur_tok()->type==TOK_LPAREN && g_token_pos+2<g_token_count &&
           g_tokens[g_token_pos+1].type==TOK_IDENT && g_tokens[g_token_pos+2].type==TOK_RPAREN) {
            advance_tok();name=cur_tok();advance_tok();advance_tok();type=base;
        } else type=parse_declarator_head(base,&name,false);
        if(cur_tok()->type==TOK_LPAREN) type=function_type_suffix(type);
        /* An omitted outer bound belongs to each object definition,
         * not to the alias. Parameters decay before storage is needed. */
        type=parse_array_declarator_mode(type,true);add_alias(name->text,type);
    } while(match_tok(TOK_COMMA));
    expect_tok(TOK_SEMI,"';' after typedef");
}
/* A cleanup is active only once its initializer has completed. The object
 * still lives at its frame-relative address on every outgoing edge. */
static bool has_cleanup(size_t first)
{
    for(size_t i=first;i<g_local_count;i++) if(g_locals[i].cleanup) return true;
    return false;
}

static void emit_cleanups(FILE *out,size_t first)
{
    if(!has_cleanup(first)) return;
    fprintf(out,"    push r0\n    push r1\n");
    for(size_t i=g_local_count;i>first;i--) {
        int target=g_locals[i-1].cleanup;
        if(!target) continue;
        gen_local_addr(out,(int)i-1);
        fprintf(out,"    mov r0, r1\n    push r6\n    push r3\n");
        emit_named_call(out,g_functions[target-1].name,NULL);
        fprintf(out,"    pop r3\n    pop r6\n");
    }
    fprintf(out,"    pop r1\n    pop r0\n");
}

static bool auto_declaration(void)
{
    return cur_tok()->type==TOK_IDENT && !strcmp(cur_tok()->text,"__auto_type");
}

static void parse_declaration(FILE *out,bool allow_cleanup)
{
    if(cur_tok()->type==TOK_TYPEDEF) { parse_typedef_declaration();return; }
    bool inferred=auto_declaration();
    int base=0;
    if(inferred) advance_tok();
    else {
        base=parse_type_specifier();
        if(match_tok(TOK_SEMI)) return;
    }
    do {
        token *name=NULL;
        int type,node=-1;
        if(inferred) {
            /* GNU __auto_type introduces the name after its initializer.
             * Parse once, with the enclosing scope and ordinary decay. */
            name=cur_tok();
            expect_tok(TOK_IDENT,"identifier after __auto_type");
            expect_tok(TOK_ASSIGN,"initializer for __auto_type");
            reset_expression_arena();
            node=parse_assignment_node();
            type=value_type(node);
            if(g_types[type].kind==TY_VOID) type_error("__auto_type requires a value");
            if(cur_tok()->type!=TOK_SEMI) type_error("__auto_type requires one declarator");
        } else {
            type=parse_declarator_head(base,&name,false);
            type=parse_array_declarator_mode(type,true);
        }
        function_contract attr={0};
        int cleanup=0;
        parse_attributes(&attr,false,allow_cleanup ? &cleanup : NULL,false);
        if(attr.param || attr.linux_notes || attr.modinfo || attr.setup || attr.init_rodata || attr.initial_thread || attr.sched_class || attr.initcall || attr.retain || attr.once_data || attr.alloc_result || attr.alloc_size || attr.nonnull || attr.no_inline || attr.cold || attr.weak || attr.no_instrument || attr.pure || attr.warn_unused || attr.no_return || attr.init_data || attr.explicit_data ||
           attr.sched_text || attr.noinstr_text || attr.cpuidle_text || attr.softirq_text || attr.ref_text || attr.init_text || attr.format) type_error("unsupported local object attribute");
        if(find_alias(name->text)>=0) type_error("typedef shadowing is unsupported");
        if((find_local(name->text)>=0 && (size_t)find_local(name->text)>=g_scope_local_start) || find_enum_value(name->text)>=0) type_error("variable already declared in this scope");
        if(g_local_count==MAX_VARS) type_error("too many local variables");
        if(!inferred && g_types[type].kind==TY_ARRAY && !g_types[type].count) {
            if(cur_tok()->type!=TOK_ASSIGN) type_error("missing local array initializer");
            type=complete_static_array(type,g_token_pos+1);
        }
        int words=type_words(type);
        if((size_t)words>K3_MAX_WORDS-g_frame_words) type_error("local frame exceeds compiler capacity");
        int index=(int)g_local_count++;
        var_symbol *local=&g_locals[index];
        *local=(var_symbol){.used=attr.maybe_unused,.line=name->line,.index=(int)g_frame_words,.size=words,.type=type,
                           .is_array=g_types[type].kind==TY_ARRAY,
                           .struct_idx=g_types[type].kind==TY_STRUCT ? g_types[type].base : -1};
        snprintf(local->name,MAX_IDENT,"%s",name->text);g_frame_words+=(size_t)words;
        if(g_frame_words>g_frame_max) g_frame_max=g_frame_words;
        if(inferred) {
            if(g_types[type].kind==TY_STRUCT) {
                emit_address(out,node);
                fprintf(out,"    push r1\n");
                gen_local_addr(out,index);
                fprintf(out,"    mov r2, r1\n    pop r1\n");
                if(words) emit_record_copy(out,type);
            } else {
                emit_value(out,node);
                emit_conversion(out,type);
                emit_local_store(out,index,0);
            }
            break;
        }
        if(words==1) { fprintf(out,"    ldi r0, #0\n");emit_local_store(out,index,0); }
        if(match_tok(TOK_ASSIGN)) {
            initializer_target target={.out=out,.local=index};
            parse_object_initializer(&target,type,0,0);
        } else if(g_types[type].kind==TY_STRUCT) {
            clear_local_cells(out,index,0,words);
        }
        if(cleanup) {
            function_symbol *fn=&g_functions[cleanup-1];
            int arg=pointer_type(type);
            if(fn->arity!=1 || fn->variadic || fn->contract.no_return ||
               g_types[fn->result_type].kind!=TY_VOID || !type_is_pointer(fn->parameter_types[0]) ||
               !type_assignable(fn->parameter_types[0],arg))
                type_error("cleanup requires a returning void function taking the object's address");
            record_call(fn->name,1,&arg,false,name->line);
            local->used=true;
            local->cleanup=cleanup;
            local->cleanup_token=g_token_pos+1;
        }
    } while(match_tok(TOK_COMMA));
    expect_tok(TOK_SEMI,"';' after variable declaration");
}
/* Infer a table's extent before allocating static storage. Do not
 * evaluate expressions here. The typed initializer parser runs exactly once.
 * Require braces for aggregate elements. Pointer elements occupy one slot. */
static int complete_static_array(int type,size_t i)
{
    int element=g_types[type].base;
    bool aggregate=aggregate_type(element);
    bool braces=g_tokens[i].type==TOK_LBRACE;
    if(braces) i++;
    if(g_tokens[i].type==TOK_STR &&
       (g_types[element].kind==TY_CHAR || g_types[element].kind==TY_UCHAR ||
        (g_string_wide[g_tokens[i].val] && unqualified_type(element)==1))) {
        int count=1;
        while(i<g_token_count && g_tokens[i].type==TOK_STR) {
            int length=g_string_lengths[g_tokens[i++].val];
            if(length>K3_MAX_WORDS-count) type_error("static string exceeds array capacity");
            count+=length;
        }
        return intern_type(TY_ARRAY,element,count,0);
    }
    if(!braces) type_error("array requires a brace-enclosed initializer");
    int count=0,next=0,depth=0;
    bool first=true;
    for(;i<g_token_count;i++) {
        int t=g_tokens[i].type;
        if(!depth && t==TOK_RBRACE) {
            if(!count) type_error("cannot infer an empty array bound");
            return intern_type(TY_ARRAY,element,count,0);
        }
        if(!depth && t==TOK_COMMA) { first=true;continue; }
        if(first) {
            if(t==TOK_LBRACKET) {
                /* For a record or pointer table, [index] resets the next element,
                 * while the inferred extent remains the high-water mark.
                 * Leave expressions and scalar brace elision to sized arrays. */
                if((!aggregate && g_types[element].kind!=TY_POINTER) ||
                   i+4>=g_token_count || g_tokens[i+2].type!=TOK_RBRACKET ||
                   g_tokens[i+3].type!=TOK_ASSIGN)
                    type_error("inferred array designators are unsupported");
                token *index=&g_tokens[i+1];
                int id=index->type==TOK_IDENT ? find_enum_value(index->text) : -1;
                if(index->type!=TOK_NUM && id<0)
                    type_error("inferred table index must be a literal or enumerator");
                int64_t value=id<0 ? index->val : g_enum_values[id].value;
                if(value<0 || value>=K3_MAX_WORDS)
                    type_error("inferred table index exceeds array capacity");
                next=(int)value;
                i+=4;t=g_tokens[i].type;
            }
            if(aggregate && t!=TOK_LBRACE)
                type_error("inferred aggregate array requires braces around each element");
            if(++next>K3_MAX_WORDS) type_error("static table exceeds array capacity");
            if(next>count) count=next;
            first=false;
        }
        if(t==TOK_LPAREN || t==TOK_LBRACKET || t==TOK_LBRACE) depth++;
        if(t==TOK_RPAREN || t==TOK_RBRACKET || t==TOK_RBRACE) {
            if(!depth) break;
            depth--;
        }
    }
    type_error("unterminated inferred array initializer");
    return type;
}
static void parse_global_variable(FILE *out,const char *name,int type,bool internal,bool external,bool init_data,enum data_placement explicit_data)
{
    if(find_alias(name)>=0 || find_function(name)>=0 || find_enum_value(name)>=0) type_error("conflicting ordinary identifier");
    /* An extern incomplete tag needs an address/symbol, not storage layout.
     * sizeof, field access and definitions still require completion. */
    bool opaque_external=external && g_types[type].kind==TY_STRUCT &&
        !g_structs[g_types[type].base].complete;
    if(!external && g_types[type].kind==TY_ARRAY && !g_types[type].count)
    {
        if(cur_tok()->type!=TOK_ASSIGN) type_error("missing static array initializer");
        type=complete_static_array(type,g_token_pos+1);
    }
    bool unbounded=external && g_types[type].kind==TY_ARRAY && !g_types[type].count;
    if(unbounded) (void)type_words(g_types[type].base);
    if(external && cur_tok()->type==TOK_ASSIGN) type_error("extern initializers are unsupported");
    int words=(opaque_external || unbounded) ? 0 : type_words(type),index=find_global(name);
    if(!external) {
        int element=type;
        while(g_types[element].kind==TY_ARRAY) element=g_types[element].base;
        if(g_types[element].kind==TY_STRUCT && type_words(element)>K3_MAX_WORDS)
            type_error("aggregate storage exceeds compiler capacity");
    }
    if(index>=0) {
        if((explicit_data && g_explicit_data[index] && g_explicit_data[index]!=explicit_data) ||
           (init_data && g_explicit_data[index]) || (explicit_data && g_init_data[index]))
            type_error("conflicting global data sections");
        if(!g_global_external[index] && ((init_data && !g_init_data[index]) ||
                                         (explicit_data && !g_explicit_data[index])))
            type_error("section specified after object definition");
        if(init_data) g_init_data[index]=true;
        if(explicit_data) g_explicit_data[index]=explicit_data;
        if(g_global_internal[index] && external && !internal)
            internal=true; /* An extern declaration inherits prior internal linkage. */
        if(g_global_internal[index]!=internal)
            type_error("conflicting linkage for global object");
        native_type prior=g_types[g_global_types[index]];
        bool compatible_arrays=prior.kind==TY_ARRAY && g_types[type].kind==TY_ARRAY &&
            prior.base==g_types[type].base && (!prior.count || unbounded);
        if(g_global_types[index]!=type && !compatible_arrays)
            type_error("incompatible global redeclaration");
        /* C11 6.9.2: tentative declarations share storage with the
         * definition, including when they appear after its initializer. */
        if(!external && !g_global_external[index]) {
            if(cur_tok()->type!=TOK_ASSIGN) return;
            if(g_global_initialized[index]) type_error("multiple global initializers");
        }
        if(compatible_arrays && prior.count && unbounded) return;
        if(external && !g_global_external[index]) return;
    } else {
        if(g_global_count==MAX_GLOBALS) type_error("too many global variables");
        index=(int)g_global_count++;
        snprintf(g_globals[index],MAX_IDENT,"%s",name);
    }
    if(init_data && explicit_data) type_error("conflicting global data sections");
    if(explicit_data) g_explicit_data[index]=explicit_data;
    if(!external && g_explicit_data[index] && !g_sections) type_error("explicit data requires sectioned output");
    g_init_data[index] |= init_data;
    if(!external && g_init_data[index] && !g_sections) type_error("init data requires sectioned output");
    g_global_types[index]=type;g_global_sizes[index]=words;
    g_global_is_array[index]=g_types[type].kind==TY_ARRAY;
    g_global_struct_idx[index]=g_types[type].kind==TY_STRUCT ? g_types[type].base : -1;
    g_global_internal[index]=internal;
    if(external) {
        if(g_link_symbols && !internal) fprintf(out,".extern g_%s\n",name);
        g_global_external[index]=true;
        return;
    }
    g_global_external[index]=false;
    if(!match_tok(TOK_ASSIGN)) return;
    g_global_initialized[index]=true;
    if(aggregate_type(type)) {
        if(g_sections && words>K3_MAX_WORDS && g_types[type].kind==TY_ARRAY &&
           cur_tok()->type==TOK_LBRACE && g_tokens[g_token_pos+1].type==TOK_LBRACKET) {
            initializer_target target={.start=g_init_pool_used,.static_storage=true,.sparse=true};
            g_global_init_start[index]=target.start;
            g_sparse_init[index]=true;
            parse_object_initializer(&target,type,0,0);
            g_global_init_counts[index]=(int)(g_init_pool_used-target.start);
            return;
        }
        if((size_t)words>K3_MAX_WORDS-g_init_pool_used) type_error("too many static initializer words");
        size_t start=g_init_pool_used;
        g_global_init_start[index]=start;g_init_pool_used+=(size_t)words;
        g_global_init_counts[index]=words;
        initializer_target target={.start=start,.static_storage=true};
        parse_object_initializer(&target,type,0,0);
        g_global_sizes[index]+=target.tail_words;
        g_global_init_counts[index]+=target.tail_words;
    } else {
        /* Scalar braces share the typed initializer grammar and range checks. */
        if(g_init_pool_used==K3_MAX_WORDS) type_error("too many static initializer words");
        initializer_target target={.start=g_init_pool_used++,.static_storage=true};
        parse_object_initializer(&target,type,0,0);
        g_global_values[index]=g_init_pool[target.start];
        snprintf(g_global_references[index],MAX_IDENT+16,"%s",g_init_references[target.start]);
    }
}
/* Static storage has a translation-unit identity, but only the local
 * binding is visible to C expressions. The dot in the private symbol
 * cannot occur in a source identifier. */
static void parse_static_local(FILE *out)
{
    if(!g_sections) type_error("static local storage is not implemented for flat output");
    expect_tok(TOK_STATIC,"static");
    int base=parse_type_specifier();
    function_contract attr={0};
    function_attributes(&attr,false);
    token *name=NULL;
    int type=parse_declarator_head(base,&name,false);
    type=parse_array_declarator_mode(type,true);
    function_attributes(&attr,false);
    if(g_types[type].kind==TY_ARRAY && !g_types[type].count) {
        if(cur_tok()->type!=TOK_ASSIGN) type_error("missing static array initializer");
        type=complete_static_array(type,g_token_pos+1);
    }
    if(attr.param || attr.linux_notes || attr.modinfo || attr.setup || attr.init_rodata || attr.initial_thread || attr.retain || attr.sched_class || attr.initcall || attr.alloc_result || attr.alloc_size || attr.nonnull || attr.no_inline || attr.cold || attr.weak || attr.no_instrument || attr.pure || attr.warn_unused ||
       attr.no_return || attr.explicit_data || attr.sched_text || attr.noinstr_text || attr.cpuidle_text || attr.softirq_text || attr.ref_text || attr.init_text || attr.format)
        type_error("unsupported static local attribute");
    if(attr.once_data && attr.init_data) type_error("conflicting static local sections");
    if(attr.once_data && (g_types[type].qualifiers&T_CONST))
        type_error("once data must be writable");
    int previous=find_local(name->text);
    if((previous>=0 && (size_t)previous>=g_scope_local_start) ||
       find_alias(name->text)>=0 || find_enum_value(name->text)>=0)
        type_error("duplicate static local declaration");
    if(g_local_count==MAX_VARS || g_global_count==MAX_GLOBALS) type_error("static storage capacity exceeded");
    int global=(int)g_global_count;
    char storage[MAX_IDENT];
    snprintf(storage,sizeof(storage),".local.%d",global);
    var_symbol *local=&g_locals[g_local_count++];
    *local=(var_symbol){.is_global=true,.index=global,.line=name->line,.type=type,
                        .size=type_words(type),.used=attr.maybe_unused};
    snprintf(local->name,MAX_IDENT,"%s",name->text);
    parse_global_variable(out,storage,type,true,false,attr.init_data,false);
    g_once_data[global]=attr.once_data;
    g_global_used[global]=true; /* unused diagnostics belong to the local binding */
    expect_tok(TOK_SEMI,"';' after static local declaration");
}

static void parse_external_declaration(FILE *out)
{
    if(parse_static_assertion_if_present()) return;
    if(match_tok(TOK_ASM)) { parse_native_asm(out);return; }
    if(match_tok(TOK_SEMI)) return;
    if(cur_tok()->type==TOK_TYPEDEF) { parse_typedef_declaration();return; }
    function_contract contract={0};
    function_attributes(&contract,false);
    bool internal=match_tok(TOK_STATIC),external=match_tok(TOK_EXTERN);
    function_attributes(&contract,false);
    if(internal && external) type_error("conflicting storage classes");
    bool inline_hint=cur_tok()->type==TOK_IDENT &&
        (strcmp(cur_tok()->text,"inline")==0 || strcmp(cur_tok()->text,"__inline__")==0 || strcmp(cur_tok()->text,"__inline")==0);
    if(inline_hint) {
        advance_tok();
        if(!internal) type_error("external inline linkage semantics are not implemented");
        /* Forced definitions use a checked template below. */
        function_attributes(&contract,true);
    }
    int base=parse_type_specifier();
    function_attributes(&contract,false);
    int first_base=parse_pointer_declarator(base);
    function_attributes(&contract,false);
    bool annotated=contract.once_data || contract.alloc_result || contract.alloc_size || contract.nonnull || contract.no_inline || contract.weak || contract.no_instrument || contract.pure || contract.warn_unused || contract.cold || contract.no_return || contract.format || contract.sched_text || contract.noinstr_text || contract.cpuidle_text || contract.softirq_text || contract.ref_text || contract.init_text;
    if(match_tok(TOK_SEMI)) {
        if(contract.maybe_unused || contract.param || contract.linux_notes || contract.modinfo || contract.setup || contract.init_rodata || contract.initial_thread || contract.retain || contract.sched_class || contract.initcall || annotated || contract.init_data || contract.explicit_data) type_error("attribute requires a declarator");
        return;
    }
    token *name=NULL;
    int type=parse_declarator_head(first_base,&name,false);
    if(!g_parsing_unsigned_runtime && strncmp(name->text,"__k3u_",6)==0)
        type_error("reserved native unsigned runtime identifier");
    if(!match_tok(TOK_LPAREN)) {
        if(annotated) type_error("attribute requires a function");
        if(inline_hint) type_error("inline requires a function declaration");
        for(;;) {
            /* A function typedef may declare multiple prototypes in a
             * single declaration, interleaved with pointer objects. */
            if(g_types[type].kind==TY_FUNCTION) {
                if(contract.initial_thread || contract.param || contract.linux_notes || contract.modinfo || contract.setup || contract.init_rodata ||
                   contract.sched_class || contract.initcall || contract.once_data || contract.init_data ||
                   contract.explicit_data || contract.retain || contract.maybe_unused)
                    type_error("unsupported placement on a function typedef declaration");
                if(find_global(name->text)>=0 || find_enum_value(name->text)>=0 ||
                   find_alias(name->text)>=0)
                    type_error("function conflicts with ordinary identifier");
                if(!g_parsing_unsigned_runtime && strncmp(name->text,"__k3u_",6)==0)
                    type_error("reserved native unsigned runtime identifier");
                native_signature *sig=&g_signatures[g_types[type].base];
                record_function(name->text,sig->count,false,internal,sig->result,
                                sig->parameters,sig->variadic,name->line);
                if(g_link_symbols) fprintf(out,".extern fn_%s\n",name->text);
                if(!match_tok(TOK_COMMA)) break;
                name=NULL;type=parse_declarator_head(base,&name,false);
                continue;
            }
            type=parse_array_declarator_mode(type,true);
            function_contract object_attr=contract;
            parse_attributes(&object_attr,false,NULL,true);
            if(object_attr.once_data || object_attr.alloc_result || object_attr.alloc_size ||
               object_attr.nonnull || object_attr.no_inline || object_attr.no_instrument || object_attr.pure || object_attr.warn_unused ||
               object_attr.cold || object_attr.no_return || object_attr.format || object_attr.sched_text || object_attr.noinstr_text || object_attr.cpuidle_text || object_attr.softirq_text || object_attr.ref_text || object_attr.init_text)
                type_error("attribute requires a function");
            /* All file-scope definitions are emitted, even when their only
             * consumer is a linker-collected table. Keep attributes local
             * to this declarator, never the next one after a comma. */
            if(object_attr.retain && external) type_error("used requires a definition");
            if(object_attr.sched_class && (!g_sections || internal || external ||
               object_attr.param || object_attr.modinfo || object_attr.linux_notes ||
               object_attr.setup || object_attr.init_rodata || object_attr.initial_thread ||
               object_attr.init_data || object_attr.explicit_data || object_attr.initcall ||
               cur_tok()->type!=TOK_ASSIGN || g_types[type].kind!=TY_STRUCT ||
               !(g_types[type].qualifiers&T_CONST) || type_words(type)<=0 ||
               strcmp(name->text,k3_class_names[object_attr.sched_class]+2)))
                type_error("scheduler class requires a matching public constant record");
            if(object_attr.linux_notes) {
                if(!g_sections || !internal || !object_attr.retain || external ||
                   object_attr.param || object_attr.modinfo || object_attr.setup ||
                   object_attr.init_rodata || object_attr.initial_thread || object_attr.initcall ||
                   object_attr.init_data || object_attr.explicit_data || cur_tok()->type!=TOK_ASSIGN ||
                   g_types[type].kind!=TY_STRUCT || !(g_types[type].qualifiers&T_CONST))
                    type_error("Linux notes require a private retained constant record");
                for(size_t i=0;i<g_global_count;i++)
                    if(g_linux_notes[i]) type_error("duplicate Linux notes");
            }
            if(object_attr.param || object_attr.modinfo) {
                if(!g_sections || external || !internal || !object_attr.retain ||
                   object_attr.param==object_attr.modinfo || object_attr.setup ||
                   object_attr.init_rodata || object_attr.initial_thread || object_attr.initcall ||
                   object_attr.init_data || object_attr.explicit_data || cur_tok()->type!=TOK_ASSIGN)
                    type_error("invalid built-in parameter section placement");
                if(object_attr.param && (g_types[type].kind!=TY_STRUCT || type_words(type)!=7))
                    type_error("kernel parameter requires a seven-cell record");
                if(object_attr.modinfo && (g_types[type].kind!=TY_ARRAY ||
                   g_types[g_types[type].base].kind!=TY_CHAR ||
                   !(g_types[g_types[type].base].qualifiers&T_CONST) || g_tokens[g_token_pos+1].type!=TOK_STR))
                    type_error("module metadata requires a constant string");
            }
            if(object_attr.setup || object_attr.init_rodata) {
                if(!g_sections || external || object_attr.setup==object_attr.init_rodata ||
                   object_attr.initial_thread || object_attr.once_data || object_attr.initcall ||
                   object_attr.init_data || object_attr.explicit_data || cur_tok()->type!=TOK_ASSIGN)
                    type_error("invalid init section placement");
                if(object_attr.setup && (!internal || !object_attr.retain ||
                   g_types[type].kind!=TY_STRUCT || type_words(type)!=3))
                    type_error("setup table requires retained private three-cell records");
                int element=type;
                while(g_types[element].kind==TY_ARRAY) element=g_types[element].base;
                if(object_attr.init_rodata && !(g_types[element].qualifiers&T_CONST))
                    type_error("init rodata must be const");
            }
            if(object_attr.initial_thread && (!g_sections || internal || external ||
               object_attr.initcall || object_attr.init_data || object_attr.explicit_data ||
               g_types[type].kind!=TY_STRUCT || g_types[type].qualifiers&T_CONST ||
               cur_tok()->type!=TOK_ASSIGN))
                type_error("initial thread section requires an exported initialized record");
            if(object_attr.initcall && (!g_sections || !internal || external ||
               object_attr.init_data || object_attr.explicit_data || !type_is_pointer(type) ||
               g_types[g_types[type].base].kind!=TY_FUNCTION || cur_tok()->type!=TOK_ASSIGN))
                type_error("initcall requires a static initialized function pointer and sectioned output");
            if(object_attr.initcall) {
                native_signature *sig=&g_signatures[g_types[g_types[type].base].base];
                if(sig->count || sig->variadic || sig->result!=1)
                    type_error("initcall requires int (*)(void)");
            }
            /* A weak marker may precede an initialized definition, including
             * an array whose bound only becomes known at the definition.
             * Defer storage, but keep ordinary redeclaration type checks. */
            if(object_attr.weak && (!g_sections || !g_link_symbols || internal || object_attr.initial_thread))
                type_error("weak data requires external linkage and sectioned output");
            /* GNU C permits a private table declaration before the
             * initializer that determines its bound. Never import it. */
            bool private_array=internal && g_types[type].kind==TY_ARRAY && !g_types[type].count;
            bool pending=(object_attr.weak || private_array) && cur_tok()->type!=TOK_ASSIGN;
            parse_global_variable(out,name->text,type,internal,external || pending,
                                  object_attr.init_data,object_attr.explicit_data);
            int object=find_global(name->text);
            g_global_weak[object] |= object_attr.weak;
            if(object_attr.initcall && !g_global_references[object][0])
                type_error("initcall requires a symbolic function address");
            g_param[object] |= object_attr.param;
            g_linux_notes[object] |= object_attr.linux_notes;
            g_modinfo[object] |= object_attr.modinfo;
            g_setup[object] |= object_attr.setup;
            g_init_rodata[object] |= object_attr.init_rodata;
            g_initial_thread[object] |= object_attr.initial_thread;
            if(object_attr.sched_class) g_sched_class[object]=object_attr.sched_class;
            if(object_attr.initcall) g_initcall[object]=object_attr.initcall;
            g_global_line[object]=name->line;
            g_global_used[object] |= object_attr.maybe_unused || object_attr.retain;
            if(!match_tok(TOK_COMMA)) break;
            name=NULL;type=parse_declarator_head(base,&name,false);
        }
        expect_tok(TOK_SEMI,"';' after global declaration");return;
    }
    if(!g_parsing_unsigned_runtime && strncmp(name->text,"__k3u_",6)==0)
        type_error("reserved native unsigned runtime identifier");
    if(find_global(name->text)>=0 || find_enum_value(name->text)>=0) type_error("function conflicts with ordinary identifier");
    if(!type_is_integer(type) && g_types[type].kind!=TY_POINTER && g_types[type].kind!=TY_VOID &&
       g_types[type].kind!=TY_STRUCT) type_error("invalid function result type");
    char function_name[MAX_IDENT];snprintf(function_name,MAX_IDENT,"%s",name->text);
    int saved_parameter_enums=g_enum_value_count;
    g_local_count=0;g_frame_words=0;
    int count=0,parameters[MAX_ARGS];bool named[MAX_ARGS],variadic=false;
    if(cur_tok()->type==TOK_RPAREN) native_diagnostic("strict-prototypes",name->line,"empty parameter list; use (void) for a zero-argument prototype");
    if(cur_tok()->type==TOK_VOID && g_tokens[g_token_pos+1].type==TOK_RPAREN) advance_tok();
    else if(cur_tok()->type!=TOK_RPAREN) do {
        if(match_tok(TOK_ELLIPSIS)) {
            if(!count) type_error("variadic function requires a named parameter");
            variadic=true;break;
        }
        if(count==MAX_ARGS) type_error("parameter capacity exceeded");
        token *pn=NULL;
        int parameter=parse_declarator_head(parse_type_specifier(),&pn,true);
        named[count]=pn!=NULL;
        parameter=parse_array_declarator_mode(parameter,true);
        parameter=decay_type(parameter);
        if(g_types[parameter].kind==TY_VOID) type_error("invalid void parameter");
        var_symbol *local=&g_locals[g_local_count++];
        *local=(var_symbol){.line=pn ? pn->line : name->line,.parameter=true,.index=count,.size=1,.struct_idx=-1,.type=parameter};
        if(named[count]) {
            for(int i=0;i<count;i++) if(strcmp(g_locals[i].name,pn->text)==0) type_error("duplicate parameter name");
            snprintf(local->name,MAX_IDENT,"%s",pn->text);
        } else snprintf(local->name,MAX_IDENT,"__parameter_%d",count);
        parameters[count++]=parameter;g_frame_words++;
    } while(match_tok(TOK_COMMA));
    expect_tok(TOK_RPAREN,"')' after parameters");
    function_attributes(&contract,false);
    bool declaration=match_tok(TOK_SEMI);
    for(int i=0;i<count;i++) if(g_types[parameters[i]].kind==TY_STRUCT) {
        if(variadic || !strcmp(function_name,"main"))
            type_error("aggregate parameters require a fixed direct function");
        if(!declaration) (void)type_words(parameters[i]); /* require a complete type */
    }
    if(g_types[type].kind==TY_STRUCT) {
        if(!strcmp(function_name,"main")) type_error("main cannot return an aggregate");
        if(variadic) type_error("variadic aggregate returns are unsupported");
        if(!declaration && !type_words(type)) type_error("empty aggregate return is unsupported");
    }
    if(!declaration && !internal && find_function(function_name)<0) {
        native_diagnostic("missing-prototypes",name->line,"external function definition has no previous prototype");
        native_diagnostic("missing-declarations",name->line,"external function definition has no previous declaration");
    }
    if(contract.force_inline && contract.no_inline) type_error("noinline conflicts with always_inline");
    if(contract.force_inline && (declaration || variadic || !inline_hint ||
       g_types[type].kind==TY_STRUCT || contract.no_return || contract.cold ||
       contract.sched_text || contract.noinstr_text || contract.cpuidle_text || contract.softirq_text || contract.ref_text || contract.init_text || find_function(function_name)>=0))
        type_error("unsupported static inline contract: expected a first, fixed scalar or void definition");
    record_function(function_name,count,!declaration,internal,type,parameters,variadic,name->line);
    function_symbol *symbol=&g_functions[find_function(function_name)];
    merge_contract(symbol,contract);
    if(symbol->contract.weak) fprintf(out,".weak fn_%s\n",function_name);
    if(declaration) {
        if(g_link_symbols) fprintf(out,".extern fn_%s\n",function_name);
        g_local_count=0;g_frame_words=0;g_enum_value_count=saved_parameter_enums;return;
    }
    if(symbol->contract.noinstr_text) {
        if(!g_sections || contract.force_inline) type_error("noinstr text requires sectioned out-of-line code");
        if(!g_noinstr_code) g_noinstr_code=compiler_stage();
        out=g_noinstr_code;
    } else if(symbol->contract.sched_text) {
        if(!g_sections || contract.force_inline) type_error("scheduler text requires sectioned out-of-line code");
        if(!g_sched_code) g_sched_code=compiler_stage();
        out=g_sched_code;
    } else if(symbol->contract.cpuidle_text) {
        if(!g_sections || contract.force_inline) type_error("cpuidle text requires sectioned out-of-line code");
        if(!g_cpuidle_code) g_cpuidle_code=compiler_stage();
        out=g_cpuidle_code;
    } else if(symbol->contract.softirq_text) {
        if(!g_sections || contract.force_inline) type_error("softirq text requires sectioned out-of-line code");
        if(!g_softirq_code) g_softirq_code=compiler_stage();
        out=g_softirq_code;
    } else if(symbol->contract.ref_text) {
        if(!g_sections || contract.force_inline) type_error("reference text requires sectioned out-of-line code");
        if(!g_ref_code) g_ref_code=compiler_stage();
        out=g_ref_code;
    } else if(symbol->contract.init_text) {
        if(!g_sections) type_error("init text requires sectioned output");
        if(!g_init_code) g_init_code=compiler_stage();
        out=g_init_code;
    } else if(symbol->contract.cold) {
        if(!g_cold_code) g_cold_code=compiler_stage();
        out=g_cold_code;
    }
    if(contract.force_inline) {
        symbol->contract.force_inline=true;
        symbol->template_id=-1;
        g_forcing_inline=true;
        g_inline_caller=(int)(symbol-g_functions);
        out=compiler_stage();
    } else if((inline_hint || (g_sections && g_link_symbols && symbol->internal && !g_parsing_unsigned_runtime)) &&
              !symbol->contract.noinstr_text && !symbol->contract.sched_text && !symbol->contract.cpuidle_text && !symbol->contract.softirq_text &&
              !symbol->contract.ref_text && !symbol->contract.init_text) {
        if(!g_inline_code) g_inline_code=compiler_stage();
        out=g_inline_code;
        symbol->deferred=true;
        symbol->begin=ftell(out);
        if(symbol->begin<0) type_error("cannot position inline stage");
        g_inline_caller=(int)(symbol-g_functions);
    }
    g_current_noreturn=symbol->contract.no_return;
    for(int i=0;i<count;i++) if(!named[i]) type_error("function definition requires named parameters");
    if(g_link_symbols && !g_functions[find_function(function_name)].internal) fprintf(out,".global fn_%s\n",function_name);
    if(!g_forcing_inline) fprintf(out,"fn_%s:\n",function_name);
    /* Capture all incoming argument registers before frame construction or
     * narrow named-parameter conversions can clobber them. Fixed calls retain
     * their existing ABI; only variadic callee frames gain four hidden cells. */
    int hidden=variadic ? 4 : 0;
    if(variadic) {
        fprintf(out,"    push r4\n    push r2\n    push r1\n    push r0\n");
        for(int i=0;i<count;i++) g_locals[i].index+=hidden;
        g_frame_words+=hidden;
    }
    static const int registers[5]={0,1,2,4,5};
    if(count<=5) {
        if(count==5) fprintf(out,"    mov r5, r7\n    addi r5, #%d\n    load r5, [r5]\n",2+hidden);
        for(int i=0;i<count;i++) fprintf(out,"    push r%d\n",registers[i]);
    } else {
        for(int i=0;i<4;i++) fprintf(out,"    push r%d\n",registers[i]);
        for(int i=4;i<count;i++) {
            /* i parameters are already pushed below the entry stack pointer.
             * Argument i starts at entry+(i-4)+2, hence
             * SP+(2*i-2+hidden) after any variadic register saves. */
            fprintf(out,"    li r5, #%d\n    add r5, r7, r5\n    load r5, [r5]\n    push r5\n",2*i-2+hidden);
        }
    }
    if(count+hidden) {
        emit_integer_load(out,1,count+hidden);
        fprintf(out,"    add r3, r7, r1\n");
    } else fprintf(out,"    mov r3, r7\n");
    for(int i=0;i<count;i++) {
        enum type_kind kind=g_types[parameters[i]].kind;
        if(kind==TY_CHAR || kind==TY_UCHAR || kind==TY_SHORT || kind==TY_USHORT || kind==TY_BOOL) {
            gen_local_addr(out,i);fprintf(out,"    load r0, [r1]\n");
            emit_conversion(out,parameters[i]);gen_local_addr(out,i);fprintf(out,"    store r0, [r1]\n");
        }
    }
    g_current_variadic=variadic;g_current_named_count=count;
    g_current_return_type=type;g_frame_max=g_frame_words;g_frame_label=++g_label_counter;
    int fragment_base=g_fragment_count;
    g_in_function=true;g_function_name=function_name;g_function_literal=-1;
    FILE *body=compiler_stage();
    g_target_count=0;g_label_definitions=0;
    parse_block(body);
    for(int i=0;i<g_target_count;i++)
        if(g_targets[i].used && !g_targets[i].defined) type_error("goto to undefined statement label");
    if(g_types[type].kind==TY_STRUCT && g_last_statement_falls)
        type_error("possible fallthrough in aggregate return function");
    if(g_current_noreturn && g_last_statement_falls) type_error("possible fallthrough in noreturn function");
    if(g_last_statement_falls && g_types[type].kind!=TY_VOID) native_diagnostic("return-type",name->line,"control may reach the end of a non-void native function");
    diagnose_locals(0);
    if(g_frame_max>g_frame_warning) native_diagnostic("frame-larger-than",name->line,"native frame exceeds requested word-cell limit");
    if(g_forcing_inline) {
        if(g_last_statement_falls && g_types[type].kind!=TY_VOID)
            type_error("possible fallthrough in forced inline function");
        fprintf(body,".Lexit%d:\n    mov r7, r3\n",g_frame_label);
    }
    else if(!g_current_noreturn && g_last_statement_falls) emit_function_return(body);
    g_current_noreturn=false;
    g_in_function=false;g_function_name=NULL;
    int64_t extra=(int64_t)g_frame_max-count-hidden;
    if(extra>0 && extra<=40) fprintf(out,"    subi r7, #%lld\n",(long long)extra);
    else if(extra) {
        emit_integer_load(out,1,extra);
        fprintf(out,"    sub r7, r7, r1\n");
    }
    if(!g_forcing_inline) fprintf(out,".equ __frame_%d, %zu\n",g_frame_label,g_frame_max);
    if(g_verbose_asm) {
        fprintf(out,"; native T27 %s: arguments=%d, frame=%zu words, signed_wrap=%d, pointer_wrap=%d\n",function_name,count,g_frame_max,g_wrap_signed,g_wrap_pointers);
        for(int i=0;i<count;i++) fprintf(out,"; parameter %s: frame word %d, type %d\n",g_locals[i].name,g_locals[i].index,g_locals[i].type);
    }
    compiler_copy_stage(out,body);fprintf(out,"\n");
    /* All body expressions have now been copied into the staged function.
     * Keep earlier inline templates and retain this template only after
     * releasing its temporary statement expressions. */
    while(g_fragment_count>fragment_base) {
        char *fragment=g_fragments[--g_fragment_count];
        g_fragment_bytes-=strlen(fragment);
        free(fragment);
    }
    if(g_forcing_inline) {
        int id=retain_statement_fragment(out);
        /* Break and continue restore the fixed frame, whose final size is
         * known only now. Resolve local constants before template reuse. */
        char key[64],immediate[32];
        snprintf(key,sizeof(key),"li r1, __frame_%d\n",g_frame_label);
        snprintf(immediate,sizeof(immediate),"li r1, #%zu\n",g_frame_max);
        size_t old=strlen(key),replacement=strlen(immediate);
        if(replacement>old) type_error("invalid forced inline frame size");
        char *read=g_fragments[id],*write=read,*match;
        while((match=strstr(read,key))!=NULL) {
            size_t length=(size_t)(match-read);
            memmove(write,read,length);write+=length;
            memcpy(write,immediate,replacement);write+=replacement;
            read=match+old;
        }
        memmove(write,read,strlen(read)+1);
        g_inline_caller=-1;
        symbol->template_id=id;
        g_forcing_inline=false;
    }
    if(symbol->deferred) {
        symbol->end=ftell(out);
        if(symbol->end<=symbol->begin) type_error("cannot measure inline stage");
        g_inline_caller=-1;
    }
    g_local_count=0;g_frame_words=0;g_enum_value_count=saved_parameter_enums;
}

static void close_compiler_stage(FILE *file);
static void rewind_compiler_stage(FILE *file);

/* Sectioned objects also defer ordinary internal functions. A static
 * helper in a header can otherwise import providers even if all callers
 * are unreachable. Keep address-taken definitions, explicit linker sets
 * and native asm targets. All bodies still undergo type checking. */
static void emit_reachable_inlines(FILE *out,FILE **private_code)
{
    if(!g_inline_code) return;
    for(size_t i=0;i<g_function_count;i++)
        if(!strcmp(g_functions[i].name,"main")) g_functions[i].reachable=true;
    for(size_t i=0;i<g_call_count;i++) g_calls[i].callee=find_function(g_calls[i].name);
    bool changed;
    do {
        changed=false;
        for(size_t i=0;i<g_address_count;i++) {
            address_use use=g_address_uses[i];
            if(g_functions[use.owner].reachable && !g_functions[use.target].reachable) {
                g_functions[use.target].reachable=true;
                changed=true;
            }
        }
        for(size_t i=0;i<g_call_count;i++) {
            function_call *call=&g_calls[i];
            if(call->unevaluated || call->callee<0 || g_functions[call->callee].reachable) continue;
            if(call->caller<0 || g_functions[call->caller].reachable) {
                g_functions[call->callee].reachable=true;
                changed=true;
            }
        }
    } while(changed);
    rewind_compiler_stage(g_inline_code);
    for(size_t i=0;i<g_function_count;i++) {
        function_symbol *f=&g_functions[i];
        if(!f->deferred || (!f->reachable && !g_asm_function_refs)) continue;
        if(f->contract.cold && !g_cold_code) g_cold_code=compiler_stage();
        FILE *target=f->contract.cold ? g_cold_code : out;
        /* Only ordinary private C bodies have compiler-controlled boundaries.
         * The linker checks address escapes and compares all relocation edges. */
        if(g_sections && g_link_symbols && f->internal && !f->contract.cold &&
           !f->address_taken && !f->has_asm && !g_asm_function_refs && !f->contract.retain) {
            if(!*private_code) *private_code=compiler_stage();
            target=*private_code;
        }
        if(fseek(g_inline_code,f->begin,SEEK_SET)) type_error("cannot seek inline stage");
        long left=f->end-f->begin;
        int last=0;
        while(left) {
            char buffer[4096];
            size_t size=left>(long)sizeof(buffer) ? sizeof(buffer) : (size_t)left;
            if(fread(buffer,1,size,g_inline_code)!=size || fwrite(buffer,1,size,target)!=size)
                type_error("cannot copy inline stage");
            left-=(long)size;
            if(target==*private_code) {
                while(size && isspace((unsigned char)buffer[size-1])) size--;
                if(size) last=buffer[size-1];
            }
        }
        /* A join after two non-returning arms can leave a label exactly
         * at the next function or section. Keep that PC inside this body. */
        if(last==':') {
            int label=++g_label_counter;
            fprintf(target,".L%d:\n    trap #-1\n" K3_LOCAL_JUMP,label,label);
        }
    }
    close_compiler_stage(g_inline_code);
    g_inline_code=NULL;
}
