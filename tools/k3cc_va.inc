/* SPDX-License-Identifier: EUPL-1.2 */
/* Native scalar variadic ABI. No host va_list layout or binary slot sizes. */
static bool va_builtin(const char *name)
{
    return !strcmp(name,"__builtin_va_start") || !strcmp(name,"__builtin_va_arg") ||
           !strcmp(name,"__builtin_va_copy") || !strcmp(name,"__builtin_va_end");
}
static void require_va_cursor(int node)
{
    (void)native_va_type();
    int type=value_type(node);
    if(!type_is_pointer(type) || unqualified_type(g_types[type].base)!=g_va_record_type ||
       (g_types[g_types[type].base].qualifiers&T_CONST))
        type_error("variadic operation requires a writable native va_list cursor");
}
static int parse_va_builtin(const char *name)
{
    int first=parse_assignment_node();require_va_cursor(first);
    int n=new_expression(EX_VA,2,first,-1);
    if(!strcmp(name,"__builtin_va_start")) {
        if(!g_in_function || !g_current_variadic) type_error("va_start requires a variadic function definition");
        expect_tok(TOK_COMMA,"',' before last named parameter");
        int last=parse_assignment_node();
        expression *e=&g_nodes[last];
        if(e->kind!=EX_VARIABLE || !e->local || e->reference!=g_current_named_count-1)
            type_error("va_start requires the last named parameter");
        g_nodes[n].reference=0;g_nodes[n].value=g_current_named_count;
    } else if(!strcmp(name,"__builtin_va_arg")) {
        expect_tok(TOK_COMMA,"',' before va_arg type");token *unused=NULL;
        int type=parse_declarator_head(parse_type_specifier(),&unused,true);
        type=parse_array_declarator(type);
        enum type_kind k=g_types[type].kind;
        if(!type_is_integer(type) && k!=TY_POINTER) type_error("native va_arg requires a supported scalar or pointer type");
        if(k==TY_CHAR || k==TY_UCHAR || k==TY_SHORT || k==TY_USHORT || k==TY_BOOL || k==TY_ENUM)
            type_error("va_arg type must match default integer promotions; use int");
        g_nodes[n].reference=1;g_nodes[n].type=type;
    } else if(!strcmp(name,"__builtin_va_copy")) {
        expect_tok(TOK_COMMA,"',' before source va_list");
        int second=parse_assignment_node();require_va_cursor(second);
        g_nodes[n].right=second;g_nodes[n].reference=2;
    } else g_nodes[n].reference=3;
    expect_tok(TOK_RPAREN,"')' after variadic builtin");return n;
}
/* r1=cursor+2. A poisoned cursor is -1; ending does not pretend to free
 * callee-owned registers/stack. Reuse requires an explicit va_start/copy. */
static void emit_va_cursor_check(FILE *out,int limit)
{
    int bad=++g_label_counter,good=++g_label_counter;
    fprintf(out,"    load r2, [r1]\n    brn r2, .L%d\n    li r4, #%d\n    sub r4, r4, r2\n    brp r4, .L%d\n.L%d:\n    trap #-1\n" K3_LOCAL_JUMP ".L%d:\n",bad,limit,good,bad,bad,good);
}
static void emit_va_value(FILE *out,expression *e)
{
    emit_value(out,e->left);fprintf(out,"    mov r1, r0\n");
    if(e->reference==0) {
        fprintf(out,"    push r1\n    mov r1, r3\n    li r0, #-4\n");gen_index_addr(out);
        fprintf(out,"    mov r2, r1\n    pop r1\n    store r2, [r1]\n    ldi r0, #1\n");gen_index_addr(out);
        fprintf(out,"    push r1\n    mov r1, r3\n    ldi r0, #2\n");gen_index_addr(out);
        fprintf(out,"    mov r2, r1\n    pop r1\n    store r2, [r1]\n    ldi r0, #1\n");gen_index_addr(out);
        fprintf(out,"    li r0, #%lld\n    store r0, [r1]\n",(long long)e->value);
    } else if(e->reference==2) {
        fprintf(out,"    push r1\n");emit_value(out,e->right);
        fprintf(out,"    push r0\n    mov r1, r0\n    ldi r0, #2\n");gen_index_addr(out);emit_va_cursor_check(out,MAX_ARGS+1);
        fprintf(out,"    pop r2\n    pop r4\n");
        for(int i=0;i<3;i++) {
            fprintf(out,"    mov r1, r2\n    li r0, #%d\n",i);gen_index_addr(out);
            fprintf(out,"    load r5, [r1]\n    mov r1, r4\n    li r0, #%d\n",i);gen_index_addr(out);
            fprintf(out,"    store r5, [r1]\n");
        }
    } else if(e->reference==3) {
        fprintf(out,"    ldi r0, #2\n");gen_index_addr(out);emit_va_cursor_check(out,MAX_ARGS+1);
        fprintf(out,"    ldi r0, #-1\n    store r0, [r1]\n");
    } else {
        fprintf(out,"    push r1\n    ldi r0, #2\n");gen_index_addr(out);emit_va_cursor_check(out,MAX_ARGS);
        fprintf(out,"    mov r0, r2\n    addi r0, #1\n    store r0, [r1]\n    pop r1\n");
        int stacked=++g_label_counter,load=++g_label_counter;
        fprintf(out,"    li r4, #4\n    sub r4, r2, r4\n    brz r4, .L%d\n    brp r4, .L%d\n    load r1, [r1]\n    mov r0, r2\n" K3_LOCAL_JUMP ".L%d:\n",stacked,stacked,load,stacked);
        fprintf(out,"    ldi r0, #1\n");gen_index_addr(out);
        fprintf(out,"    load r1, [r1]\n    mov r0, r4\n.L%d:\n",load);gen_index_addr(out);
        fprintf(out,"    load r0, [r1]\n");emit_conversion(out,e->type);
    }
}
