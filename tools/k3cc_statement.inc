/* SPDX-License-Identifier: EUPL-1.2 */
/* Stage function bodies and statement expressions without changing their
 * execution order. Slots belong to a fixed function frame; expression arenas
 * stay live while embedded statements are parsed. */
static FILE *compiler_stage(void)
{
    for(int i=0;i<MAX_STAGES;i++) if(!g_stages[i]) {
        FILE *file=compiler_temporary_file();
        if(!file) {
            char reason[256];
            snprintf(reason,sizeof(reason),"cannot stage native function or expression: %s",strerror(errno));
            type_error(reason);
        }
        g_stages[i]=file;return file;
    }
    type_error("compiler staging depth exceeded");return NULL;
}
static void close_compiler_stage(FILE *file)
{
    for(int i=0;i<MAX_STAGES;i++) if(g_stages[i]==file) {
        g_stages[i]=NULL;
        if(fclose(file)) type_error("cannot close staged native code");
        return;
    }
    type_error("internal unregistered staging file");
}
static void rewind_compiler_stage(FILE *file)
{
    if(ferror(file) || fflush(file) || fseek(file,0,SEEK_SET)) type_error("cannot read staged native code");
}
static void compiler_copy_stage(FILE *out,FILE *stage)
{
    rewind_compiler_stage(stage);
    char bytes[4096];size_t count;
    while((count=fread(bytes,1,sizeof(bytes),stage)))
        if(fwrite(bytes,1,count,out)!=count) type_error("cannot write staged native code");
    if(ferror(stage)) type_error("cannot read staged native code");
    close_compiler_stage(stage);
}
static int retain_statement_fragment(FILE *file)
{
    if(g_fragment_count==MAX_FRAGMENTS) type_error("too many statement expressions");
    long length=ftell(file);
    if(length<0 || (unsigned long)length>32ul*1024*1024-g_fragment_bytes)
        type_error("statement expression code exceeds compiler capacity");
    rewind_compiler_stage(file);
    char *code=malloc((size_t)length+1);
    if(!code) type_error("cannot allocate statement expression code");
    int index=g_fragment_count++;g_fragments[index]=code;g_fragment_bytes+=(size_t)length;
    if(fread(code,1,(size_t)length,file)!=(size_t)length) type_error("cannot read statement expression code");
    code[length]='\0';close_compiler_stage(file);return index;
}
static bool expression_statement_start(void)
{
    if(auto_declaration() || is_type_start() || (cur_tok()->type==TOK_IDENT && strcmp(cur_tok()->text,"_Static_assert")==0)) return false;
    switch(cur_tok()->type) {
    case TOK_GOTO:case TOK_ASM:case TOK_IF:case TOK_WHILE:case TOK_DO:case TOK_FOR:case TOK_SWITCH:
    case TOK_BREAK:case TOK_CONTINUE:case TOK_RETURN:case TOK_STATIC:
    case TOK_TYPEDEF:case TOK_LBRACE:case TOK_SEMI:return false;
    default:return true;
    }
}
/* A normal expression balances its temporaries. Only transfers back to
 * an enclosing loop/switch need that expression's entry SP. Keep the
 * original save and restore around opaque native assembly as well. */
struct expression_stack_scope {
    struct expression_stack_scope *outer;
    int marker;
    bool needed;
};
static struct expression_stack_scope *g_expression_stack;
static int parse_statement_expression(void)
{
    if(!g_in_function) type_error("statement expression requires a function scope");
    if(g_statement_parse_depth==64) type_error("statement expressions nested too deeply");
    size_t saved_locals=g_local_count,saved_words=g_frame_words,saved_scope=g_scope_local_start;
    int saved_aliases=g_alias_count,saved_enums=g_enum_value_count,saved_marker=g_statement_marker;
    if(g_frame_words==K3_MAX_WORDS) type_error("statement expression frame exceeds compiler capacity");
    int marker=(int)g_frame_words++;
    if(g_frame_words>g_frame_max) g_frame_max=g_frame_words;
    g_statement_marker=marker;g_statement_parse_depth++;g_scope_local_start=g_local_count;
    struct expression_stack_scope scope={g_expression_stack,marker,false};
    g_expression_stack=&scope;
    FILE *body=compiler_stage();

    expect_tok(TOK_LBRACE,"'{' in statement expression");
    int first=g_target_count,count=declare_local_labels();
    int type=2,last=-1;bool lvalue=false;
    while(cur_tok()->type!=TOK_RBRACE && cur_tok()->type!=TOK_EOF) {
        type=2;lvalue=false;
        parse_statement_labels(body);
        if(expression_statement_start()) {
            int node=parse_comma_node();expect_tok(TOK_SEMI,"';' in statement expression");
            if(cur_tok()->type==TOK_RBRACE) {
                last=node;type=g_nodes[node].type;lvalue=is_lvalue(node) && !has_cleanup(saved_locals);
                if(g_types[type].kind==TY_STRUCT && !type_words(type)) {
                    /* GNU empty records have no payload to preserve. Evaluate
                     * the expression for side effects before scope cleanup. */
                    emit_address(body,node);
                    lvalue=false;
                } else if(g_types[type].kind==TY_STRUCT) {
                    /* Capture the value before exiting the inner scope.
                     * Keep the copy live while evaluating sibling arguments. */
                    size_t offset=reserve_call_record(type);
                    emit_address(body,node);
                    fprintf(body,"    li r2, #-%zu\n    add r2, r3, r2\n    push r2\n",offset);
                    emit_record_copy(body,type);
                    fprintf(body,"    pop r1\n");
                    saved_words=g_frame_words;
                    lvalue=false;
                } else if(lvalue) emit_address(body,node);
                else emit_value(body,node);
            } else { diagnose_discard(node);emit_value(body,node); }
        } else parse_statement(body,true);
    }
    expect_tok(TOK_RBRACE,"'}' in statement expression");
    expire_local_labels(first,count);
    emit_cleanups(body,saved_locals);
    g_expression_stack=scope.outer;
    if(scope.needed) {
        FILE *wrapped=compiler_stage();
        emit_integer_load(wrapped,1,-marker-1);
        fprintf(wrapped,"    add r1, r3, r1\n    store r7, [r1]\n");
        compiler_copy_stage(wrapped,body);
        body=wrapped;
        /* Preserve a final scalar in r0 or lvalue address in r1. */
        emit_integer_load(body,2,-marker-1);
        fprintf(body,"    add r2, r3, r2\n    load r7, [r2]\n");
    }
    int fragment=retain_statement_fragment(body);
    g_statement_parse_depth--;g_statement_marker=saved_marker;
    g_scope_local_start=saved_scope;g_local_count=saved_locals;g_frame_words=saved_words;
    g_alias_count=saved_aliases;g_enum_value_count=saved_enums;
    int result=new_expression(EX_STATEMENT,type,last,-1);
    g_nodes[result].reference=fragment;g_nodes[result].statement_lvalue=lvalue;return result;
}
