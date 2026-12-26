/* SPDX-License-Identifier: EUPL-1.2 */
/* Native basic assembly and constant-immediate extended assembly. All parsed
 * operands are validated before output; unsupported constraints fail closed.
 * Offset markers use actual native layout expressions, never host sizeof. */
static int asm_string_literal(void)
{
    if(cur_tok()->type!=TOK_STR) type_error("asm requires a string literal");
    int index=(int)cur_tok()->val;advance_tok();
    while(cur_tok()->type==TOK_STR) {
        int next=(int)cur_tok()->val;advance_tok();
        if(g_string_wide[index] || g_string_wide[next]) type_error("asm requires narrow string literals");
        if(g_string_lengths[index]>MAX_STR-1-g_string_lengths[next]) type_error("asm string exceeds compiler capacity");
        for(int i=0;i<g_string_lengths[next];i++) g_string_values[index][g_string_lengths[index]++]=g_string_values[next][i];
    }
    if(g_string_wide[index]) type_error("asm requires a narrow string template");
    return index;
}
static void parse_native_asm(FILE *out)
{
    if(g_expression_stack) g_expression_stack->needed=true;
    if(g_forcing_inline) type_error("assembly in forced inline body");
    (void)match_tok(TOK_VOLATILE);
    expect_tok(TOK_LPAREN,"'(' after asm");
    reset_expression_arena();
    int text=asm_string_literal(),count=0;int64_t values[MAX_ARGS];bool extended=false;
    if(match_tok(TOK_COLON)) {
        extended=true;
        /* No outputs: accepting an unimplemented register/memory constraint
         * would silently miscompile code, including kernel offset generators. */
        if(cur_tok()->type!=TOK_COLON && cur_tok()->type!=TOK_RPAREN)
            type_error("asm output operands are not implemented");
        if(match_tok(TOK_COLON)) {
            if(cur_tok()->type!=TOK_RPAREN && cur_tok()->type!=TOK_COLON) do {
                if(count==MAX_ARGS) type_error("too many asm immediate operands");
                int constraint=asm_string_literal();
                if(g_string_lengths[constraint]!=1 ||
                   (g_string_values[constraint][0]!='i' && g_string_values[constraint][0]!='n'))
                    type_error("asm supports only constant i/n input constraints");
                expect_tok(TOK_LPAREN,"'(' after asm constraint");
                int type;values[count++]=parse_integer_constant_expression("asm immediate operand",&type);
                expect_tok(TOK_RPAREN,"')' after asm operand");
            } while(match_tok(TOK_COMMA));
            if(match_tok(TOK_COLON) && cur_tok()->type!=TOK_RPAREN)
                type_error("asm clobbers and goto operands are not implemented");
        }
    }
    expect_tok(TOK_RPAREN,"')' after asm");expect_tok(TOK_SEMI,"';' after asm");
    /* An inline section change would redirect subsequent functions or data
     * behind the compiler's back. Only declaration attributes participate
     * in the grouped layout. The assembler's directive is case insensitive. */
    if(g_group_functions || g_group_data) {
        const char directive[]=".section";
        bool comment=false;
        for(int i=0;i<g_string_lengths[text];i++) {
            int64_t c=g_string_values[text][i];
            if(c=='\n') comment=false;
            if(c==';') comment=true;
            if(comment || c!='.' || (i>0 && !isspace((unsigned char)g_string_values[text][i-1]) &&
                                     g_string_values[text][i-1]!=':')) continue;
            int j=0;
            while(directive[j] && i+j<g_string_lengths[text] &&
                  tolower((unsigned char)g_string_values[text][i+j])==directive[j]) j++;
            if(!directive[j] && (i+j==g_string_lengths[text] ||
                                 isspace((unsigned char)g_string_values[text][i+j])))
                type_error("inline section switch conflicts with grouped sections");
        }
    }
    if(g_inline_caller>=0) g_functions[g_inline_caller].has_asm=true;
    /* Basic assembly can name local functions outside the C call graph. */
    for(int i=0;i+2<g_string_lengths[text];i++)
        if(g_string_values[text][i]=='f' && g_string_values[text][i+1]=='n' &&
           g_string_values[text][i+2]=='_') g_asm_function_refs=true;
    for(int i=0;i<g_string_lengths[text];i++) {
        int64_t unit=g_string_values[text][i];
        if(unit<=0 || unit>127) type_error("asm template must contain nonzero ASCII units");
        if(unit=='%' && extended) {
            if(++i==g_string_lengths[text]) type_error("incomplete asm operand substitution");
            int64_t next=g_string_values[text][i];
            if(next=='%') { fputc('%',out);continue; }
            bool negate=next=='n';
            if(next=='c' || negate) {
                if(++i==g_string_lengths[text]) type_error("incomplete asm operand modifier");
                next=g_string_values[text][i];
            }
            if(next<'0' || next>'9') type_error("unsupported asm operand substitution");
            int index=(int)(next-'0');
            if(i+1<g_string_lengths[text] && g_string_values[text][i+1]>='0' && g_string_values[text][i+1]<='9')
                index=index*10+(int)(g_string_values[text][++i]-'0');
            if(index>=count) type_error("asm substitution outside operand list");
            fprintf(out,"%lld",(long long)(negate ? -values[index] : values[index]));
        } else fputc((int)unit,out);
    }
    fputc('\n',out);
}
