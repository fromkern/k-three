/* SPDX-License-Identifier: EUPL-1.2 */
static void emit_function_return(FILE *out);
static int64_t parse_const_int(const char *what)
{
    int type;
    return parse_integer_constant_expression(what,&type);
}
static int64_t convert_constant(int64_t value,int type)
{
    enum type_kind kind=g_types[type].kind;
    if(kind==TY_BOOL) return value!=0;
    if(kind==TY_CHAR || kind==TY_UCHAR) {
        value%=19683;
        if(kind==TY_UCHAR) { if(value<0) value+=19683; }
        else if(value>9841) value-=19683;
        else if(value< -9841) value+=19683;
    }
    return value;
}
static void constant_pointer_node(int n,int64_t *value,char *reference)
{
    expression *e=&g_nodes[n];
    if(e->kind==EX_NUMBER) { *value=e->value;return; }
    if(e->kind==EX_CAST) {
        constant_pointer_node(e->left,value,reference);
        enum type_kind kind=g_types[e->type].kind;
        if(reference[0] && (kind==TY_CHAR || kind==TY_UCHAR || kind==TY_BOOL))
            type_error("narrowed address is not a static pointer constant");
        if(!reference[0]) *value=convert_constant(*value,e->type);
        return;
    }
    if(e->kind==EX_UNARY && (e->op==TOK_MINUS || e->op==TOK_PLUS)) {
        constant_pointer_node(e->left,value,reference);
        if(reference[0]) type_error("unsupported static address arithmetic");
        if(e->op==TOK_MINUS) *value=-*value;
        return;
    }
    if(e->kind==EX_ADDRESS) {
        expression *target=&g_nodes[e->left];
        if(target->kind==EX_VARIABLE && !target->local) {
            snprintf(reference,MAX_IDENT+16,"g_%s",g_globals[target->reference]);return;
        }
        if(target->kind==EX_FUNCTION) {
            snprintf(reference,MAX_IDENT+16,"fn_%s",target->name);return;
        }
        type_error("unsupported static address initializer");
    }
    if(e->kind==EX_FUNCTION) { snprintf(reference,MAX_IDENT+16,"fn_%s",e->name);return; }
    if(e->kind==EX_STRING) { snprintf(reference,MAX_IDENT+16,"__str_%lld",(long long)e->value);return; }
    if(e->kind==EX_VARIABLE && !e->local && g_types[e->type].kind==TY_ARRAY) {
        snprintf(reference,MAX_IDENT+16,"g_%s",g_globals[e->reference]);return;
    }
    type_error("initializer is not a supported static pointer constant");
}
static void parse_pointer_initializer(int type,int64_t *value,char *reference)
{
    g_node_count=0;int n=parse_assignment_node();
    if(!type_assignable(type,value_type(n))) type_error("incompatible static pointer initializer");
    constant_pointer_node(n,value,reference);
}
static void emit_local_store(FILE *out,int local,int offset)
{
    fprintf(out,"    push r0\n");gen_local_addr(out,local);
    if(offset) { fprintf(out,"    li r0, #%d\n",offset);gen_index_addr(out); }
    fprintf(out,"    pop r0\n    store r0, [r1]\n");
}
static void parse_typedef_declaration(void)
{
    expect_tok(TOK_TYPEDEF,"typedef");int base=parse_type_specifier();
    do {
        token *name=NULL;
        int type=parse_declarator_head(base,&name,false);
        type=parse_array_declarator(type);add_alias(name->text,type);
    } while(match_tok(TOK_COMMA));
    expect_tok(TOK_SEMI,"';' after typedef");
}
static void parse_declaration(FILE *out)
{
    if(cur_tok()->type==TOK_TYPEDEF) { parse_typedef_declaration();return; }
    int base=parse_type_specifier();
    if(match_tok(TOK_SEMI)) return;
    do {
        token *name=NULL;
        int type=parse_declarator_head(base,&name,false);
        type=parse_array_declarator(type);
        if(find_alias(name->text)>=0) type_error("typedef shadowing is unsupported");
        if(find_local(name->text)>=0 || find_enum_value(name->text)>=0) type_error("variable already declared in this scope");
        if(g_local_count==MAX_VARS) type_error("too many local variables");
        int words=type_words(type);
        if(g_frame_words>K3_MAX_WORDS-(size_t)words) type_error("local frame exceeds compiler capacity");
        int index=(int)g_local_count++;
        var_symbol *local=&g_locals[index];
        *local=(var_symbol){.index=(int)g_frame_words,.size=words,.type=type,
                           .is_array=g_types[type].kind==TY_ARRAY,
                           .struct_idx=g_types[type].kind==TY_STRUCT ? g_types[type].base : -1};
        snprintf(local->name,MAX_IDENT,"%s",name->text);g_frame_words+=(size_t)words;
        if(words==1) fprintf(out,"    ldi r0, #0\n    push r0\n");
        else fprintf(out,"    li r1, #%d\n    sub r7, r7, r1\n",words);
        if(match_tok(TOK_ASSIGN)) {
            if(g_types[type].kind==TY_ARRAY) {
                int element=g_types[type].base;
                if(type_words(element)!=1) type_error("nested aggregate initializers are unsupported");
                expect_tok(TOK_LBRACE,"brace-enclosed array initializer");
                int count=0;
                if(cur_tok()->type!=TOK_RBRACE) do {
                    if(count==words) type_error("too many array initializers");
                    int64_t value=convert_constant(parse_const_int("array initializer element"),element);
                    fprintf(out,"    li r0, #%lld\n",(long long)value);
                    emit_local_store(out,index,count++);
                    if(cur_tok()->type==TOK_RBRACE) break;
                } while(match_tok(TOK_COMMA));
                expect_tok(TOK_RBRACE,"'}' after array initializer");
                while(count<words) { fprintf(out,"    ldi r0, #0\n");emit_local_store(out,index,count++); }
            } else {
                parse_initializer_value(out,type);emit_local_store(out,index,0);
            }
        } else if(g_types[type].kind==TY_STRUCT) {
            for(int w=0;w<words;w++) { fprintf(out,"    ldi r0, #0\n");emit_local_store(out,index,w); }
        }
    } while(match_tok(TOK_COMMA));
    expect_tok(TOK_SEMI,"';' after variable declaration");
}
static void parse_global_variable(FILE *out,const char *name,int type,bool internal,bool external)
{
    if(find_alias(name)>=0 || find_function(name)>=0 || find_enum_value(name)>=0) type_error("conflicting ordinary identifier");
    int words=type_words(type),index=find_global(name);
    if(index>=0) {
        if(g_global_types[index]!=type || (!external && !g_global_external[index])) type_error("global already declared");
        if(external && !g_global_external[index]) return;
    } else {
        if(g_global_count==MAX_VARS) type_error("too many global variables");
        index=(int)g_global_count++;
        snprintf(g_globals[index],MAX_IDENT,"%s",name);
    }
    g_global_types[index]=type;g_global_sizes[index]=words;
    g_global_is_array[index]=g_types[type].kind==TY_ARRAY;
    g_global_struct_idx[index]=g_types[type].kind==TY_STRUCT ? g_types[type].base : -1;
    g_global_internal[index]=internal;
    if(external) {
        if(g_link_symbols) fprintf(out,".extern g_%s\n",name);
        g_global_external[index]=true;
        if(cur_tok()->type==TOK_ASSIGN) type_error("extern initializers are unsupported");
        return;
    }
    g_global_external[index]=false;
    if(!match_tok(TOK_ASSIGN)) return;
    if(g_types[type].kind==TY_ARRAY) {
        if(type_words(g_types[type].base)!=1) type_error("nested aggregate initializers are unsupported");
        expect_tok(TOK_LBRACE,"brace-enclosed array initializer");
        int count=0;g_global_init_start[index]=g_init_pool_used;
        if(cur_tok()->type!=TOK_RBRACE) do {
            if(count==words) type_error("too many initializers for global array");
            if(g_init_pool_used==K3_MAX_WORDS) type_error("too many global initializer words");
            int element=g_types[type].base;
            int64_t value=0;
            if(type_is_pointer(element)) parse_pointer_initializer(element,&value,g_init_references[g_init_pool_used]);
            else value=convert_constant(parse_const_int("array initializer element"),element);
            g_init_pool[g_init_pool_used++]=value;count++;
            if(cur_tok()->type==TOK_RBRACE) break;
        } while(match_tok(TOK_COMMA));
        expect_tok(TOK_RBRACE,"'}' after array initializer");g_global_init_counts[index]=count;
    } else if(type_is_pointer(type)) {
        parse_pointer_initializer(type,&g_global_values[index],g_global_references[index]);
    } else {
        if(g_types[type].kind==TY_STRUCT) type_error("aggregate initializers are unsupported");
        g_global_values[index]=convert_constant(parse_const_int("global initializer"),type);
    }
}
static void parse_external_declaration(FILE *out)
{
    if(match_tok(TOK_SEMI)) return;
    if(cur_tok()->type==TOK_TYPEDEF) { parse_typedef_declaration();return; }
    bool internal=match_tok(TOK_STATIC),external=match_tok(TOK_EXTERN);
    if(internal && external) type_error("conflicting storage classes");
    int base=parse_type_specifier();
    if(match_tok(TOK_SEMI)) return;
    token *name=NULL;
    int type=parse_declarator_head(base,&name,false);
    if(!g_parsing_unsigned_runtime && strncmp(name->text,"__k3u_",6)==0)
        type_error("reserved native unsigned runtime identifier");
    if(!match_tok(TOK_LPAREN)) {
        for(;;) {
            type=parse_array_declarator(type);
            parse_global_variable(out,name->text,type,internal,external);
            if(!match_tok(TOK_COMMA)) break;
            name=NULL;type=parse_declarator_head(base,&name,false);
        }
        expect_tok(TOK_SEMI,"';' after global declaration");return;
    }
    if(!g_parsing_unsigned_runtime && strncmp(name->text,"__k3u_",6)==0)
        type_error("reserved native unsigned runtime identifier");
    if(find_global(name->text)>=0 || find_enum_value(name->text)>=0) type_error("function conflicts with ordinary identifier");
    if(!type_is_integer(type) && g_types[type].kind!=TY_POINTER && g_types[type].kind!=TY_VOID)
        type_error("function result must be a scalar, pointer or void");
    char function_name[MAX_IDENT];snprintf(function_name,MAX_IDENT,"%s",name->text);
    int saved_parameter_enums=g_enum_value_count;
    g_local_count=0;g_frame_words=0;
    int count=0,parameters[MAX_ARGS];bool named[MAX_ARGS];
    if(cur_tok()->type==TOK_VOID && g_tokens[g_token_pos+1].type==TOK_RPAREN) advance_tok();
    else if(cur_tok()->type!=TOK_RPAREN) do {
        if(count==MAX_ARGS) type_error("parameter capacity exceeded");
        token *pn=NULL;
        int parameter=parse_declarator_head(parse_type_specifier(),&pn,true);
        named[count]=pn!=NULL;
        parameter=parse_array_declarator(parameter);
        if(g_types[parameter].kind==TY_ARRAY) parameter=pointer_type(g_types[parameter].base);
        if(g_types[parameter].kind==TY_VOID || g_types[parameter].kind==TY_STRUCT)
            type_error("parameter requires a scalar or pointer type");
        var_symbol *local=&g_locals[g_local_count++];
        *local=(var_symbol){.index=count,.size=1,.struct_idx=-1,.type=parameter};
        if(named[count]) {
            for(int i=0;i<count;i++) if(strcmp(g_locals[i].name,pn->text)==0) type_error("duplicate parameter name");
            snprintf(local->name,MAX_IDENT,"%s",pn->text);
        } else snprintf(local->name,MAX_IDENT,"__parameter_%d",count);
        parameters[count++]=parameter;g_frame_words++;
    } while(match_tok(TOK_COMMA));
    expect_tok(TOK_RPAREN,"')' after parameters");
    bool declaration=match_tok(TOK_SEMI);
    record_function(function_name,count,!declaration,internal,type,parameters,name->line);
    if(declaration) {
        if(g_link_symbols) fprintf(out,".extern fn_%s\n",function_name);
        g_local_count=0;g_frame_words=0;g_enum_value_count=saved_parameter_enums;return;
    }
    for(int i=0;i<count;i++) if(!named[i]) type_error("function definition requires named parameters");
    if(g_link_symbols && !g_functions[find_function(function_name)].internal) fprintf(out,".global fn_%s\n",function_name);
    fprintf(out,"fn_%s:\n",function_name);
    static const int registers[5]={0,1,2,4,5};
    if(count<=5) {
        if(count==5) fprintf(out,"    mov r5, r7\n    addi r5, #2\n    load r5, [r5]\n");
        for(int i=0;i<count;i++) fprintf(out,"    push r%d\n",registers[i]);
    } else {
        for(int i=0;i<4;i++) fprintf(out,"    push r%d\n",registers[i]);
        for(int i=4;i<count;i++) {
            /* i parameters are already pushed below the entry stack pointer.
             * Argument i starts at entry+(i-4)+2, hence SP+(2*i-2). */
            fprintf(out,"    li r5, #%d\n    add r5, r7, r5\n    load r5, [r5]\n    push r5\n",2*i-2);
        }
    }
    fprintf(out,"    li r1, #%d\n    add r3, r7, r1\n",count);
    for(int i=0;i<count;i++) {
        enum type_kind kind=g_types[parameters[i]].kind;
        if(kind==TY_CHAR || kind==TY_UCHAR || kind==TY_BOOL) {
            gen_local_addr(out,i);fprintf(out,"    load r0, [r1]\n");
            emit_conversion(out,parameters[i]);gen_local_addr(out,i);fprintf(out,"    store r0, [r1]\n");
        }
    }
    g_current_return_type=type;parse_block(out);emit_function_return(out);fprintf(out,"\n");
    g_local_count=0;g_frame_words=0;g_enum_value_count=saved_parameter_enums;
}
