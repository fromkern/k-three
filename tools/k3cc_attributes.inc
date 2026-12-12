/* SPDX-License-Identifier: EUPL-1.2 */
/* Function contracts supported by the native scalar ABI. Argument positions
 * are one-based, with zero denoting a forwarded printf argument list. */
/* Linux per-CPU declarations concatenate the base and suffix. Do not
 * modify token storage, since inline bodies can be parsed more than once. */
static void parse_section_name(char *name)
{
    int length=0;
    if(cur_tok()->type!=TOK_STR) type_error("expected section name");
    do {
        int index=(int)cur_tok()->val;
        if(g_string_wide[index] || g_string_lengths[index]>MAX_STR-1-length)
            type_error("invalid section literal");
        g_section_literal[index]=true;
        for(int i=0;i<g_string_lengths[index];i++) {
            int64_t c=g_string_values[index][i];
            if(c<1 || c>127) type_error("invalid section character");
            name[length++]=(char)c;
        }
        advance_tok();
    } while(cur_tok()->type==TOK_STR);
    name[length]=0;
}

static int format_index(void)
{
    token *number=cur_tok();
    expect_tok(TOK_NUM,"integer format parameter index");
    if(number->val<0 || number->val>MAX_ARGS+1) type_error("invalid format parameter index");
    return (int)number->val;
}

static void parse_attributes(function_contract *contract,bool internal_inline,int *cleanup)
{
    while(cur_tok()->type==TOK_IDENT && !strcmp(cur_tok()->text,"__attribute__")) {
        advance_tok();
        expect_tok(TOK_LPAREN,"'(' after attribute");
        expect_tok(TOK_LPAREN,"'(' before attribute list");
        do {
            token *name=cur_tok();
            expect_tok(TOK_IDENT,"function attribute");
            if(!strcmp(name->text,"__unused__") || !strcmp(name->text,"unused")) contract->maybe_unused=true;
            else if(!strcmp(name->text,"__cleanup__") || !strcmp(name->text,"cleanup")) {
                if(!cleanup || *cleanup) type_error("cleanup requires a unique automatic local");
                expect_tok(TOK_LPAREN,"'(' before cleanup function");
                token *fn=cur_tok();
                expect_tok(TOK_IDENT,"cleanup function name");
                int index=find_function(fn->text);
                if(index<0 || find_local(fn->text)>=0) type_error("expected declared cleanup function");
                *cleanup=index+1;
                expect_tok(TOK_RPAREN,"')' after cleanup function");
            }
            else if(!strcmp(name->text,"__malloc__") || !strcmp(name->text,"malloc"))
                contract->alloc_result=true;
            else if(!strcmp(name->text,"__noinline__") || !strcmp(name->text,"noinline"))
                contract->no_inline=true;
            else if(!strcmp(name->text,"__cold__") || !strcmp(name->text,"cold")) contract->cold=true;
            else if(!strcmp(name->text,"__warn_unused_result__") || !strcmp(name->text,"warn_unused_result"))
                contract->warn_unused=true;
            else if(!strcmp(name->text,"__noreturn__") || !strcmp(name->text,"noreturn")) contract->no_return=true;
            else if(!strcmp(name->text,"__section__") || !strcmp(name->text,"section")) {
                expect_tok(TOK_LPAREN,"'(' before section");
                char section[MAX_STR];
                parse_section_name(section);
                if(!strcmp(section,".init.text")) contract->init_text=true;
                else if(!strcmp(section,".init.data")) contract->init_data=true;
                else if(!strcmp(section,".data")) contract->explicit_data=true;
                else if(!strcmp(section,".data..once")) contract->once_data=true;
                else type_error("unsupported native section");
                expect_tok(TOK_RPAREN,"')' after section");
            }
            else if(!strcmp(name->text,"__format__") || !strcmp(name->text,"format")) {
                expect_tok(TOK_LPAREN,"'(' before format family");
                token *family=cur_tok();
                expect_tok(TOK_IDENT,"format family");
                bool scan=!strcmp(family->text,"scanf") || !strcmp(family->text,"__scanf__");
                if(!scan && strcmp(family->text,"printf") && strcmp(family->text,"__printf__"))
                    type_error("unsupported format family");
                expect_tok(TOK_COMMA,"',' before format position");
                int position=format_index();
                expect_tok(TOK_COMMA,"',' before first argument position");
                int first=format_index();
                expect_tok(TOK_RPAREN,"')' after format positions");
                if(!position) type_error("invalid format parameter index");
                if(contract->format && (contract->scan_format!=scan || position!=contract->format || first!=contract->first))
                    type_error("conflicting format attributes");
                contract->scan_format=scan;
                contract->format=position;
                contract->first=first;
            } else if(internal_inline && (!strcmp(name->text,"__always_inline__") ||
                                          !strcmp(name->text,"always_inline"))) {
                contract->force_inline=true;
            } else if(internal_inline) {
                if(strcmp(name->text,"__gnu_inline__") && strcmp(name->text,"__unused__") &&
                   strcmp(name->text,"__no_instrument_function__"))
                    type_error("unsupported static inline code-generation attribute");
            } else type_error("unsupported native function attribute");
        } while(match_tok(TOK_COMMA));
        expect_tok(TOK_RPAREN,"')' after function attribute list");
        expect_tok(TOK_RPAREN,"')' after function attribute");
    }
}

static bool char_pointer(int type)
{
    return type_is_pointer(type) && g_types[g_types[type].base].kind==TY_CHAR;
}

static void merge_contract(function_symbol *symbol,function_contract contract)
{
    function_contract *old=&symbol->contract;
    if(contract.alloc_result) {
        int result=symbol->result_type;
        if(!type_is_pointer(result) || g_types[g_types[result].base].kind==TY_FUNCTION)
            type_error("malloc attribute requires an object or void pointer result");
        old->alloc_result=true;
    }
    if(contract.format) {
        if(contract.format>symbol->arity || !char_pointer(symbol->parameter_types[contract.format-1]))
            type_error("format must name a char pointer parameter");
        if(contract.first && (!symbol->variadic || contract.first!=symbol->arity+1))
            type_error("format arguments must start at the variadic boundary");
        if(old->format && (old->scan_format!=contract.scan_format || old->format!=contract.format || old->first!=contract.first))
            type_error("conflicting format attributes");
        old->scan_format=contract.scan_format;
        old->format=contract.format;
        old->first=contract.first;
    }
    if((contract.no_inline || old->no_inline) && (contract.force_inline || old->force_inline))
        type_error("noinline conflicts with always_inline");
    old->no_inline |= contract.no_inline;
    old->no_return |= contract.no_return;
    if(contract.warn_unused && g_types[symbol->result_type].kind==TY_VOID)
        type_error("warn_unused_result requires a value");
    old->warn_unused |= contract.warn_unused;
    old->cold |= contract.cold;
    if(contract.init_data || contract.explicit_data || contract.once_data) type_error("data section on a function");
    old->init_text |= contract.init_text;
}

/* scanf stores through the original pointers. Default scalar promotions
 * do not change their pointee types. */
static bool scan_destination(int type,int conversion,int rank)
{
    if(!type_is_pointer(type)) return false;
    native_type destination=g_types[g_types[type].base];
    if(destination.qualifiers&T_CONST) return false;
    if(conversion=='p')
        return destination.kind==TY_POINTER && g_types[destination.base].kind==TY_VOID;
    if(conversion=='s' || conversion=='c' || conversion=='[')
        return destination.kind==TY_CHAR;
    bool natural=strchr("uoxX",conversion)!=NULL;
    if(rank==-2) return destination.kind==(natural ? TY_UCHAR : TY_CHAR);
    if(rank==-1) return destination.kind==(natural ? TY_USHORT : TY_SHORT);
    return destination.kind==(natural ? TY_UNSIGNED_WORD : TY_WORD) && destination.count==rank;
}

static void check_scanf_call(expression *call,function_contract contract)
{
    if(call->argc<contract.format) return;
    expression *fmt=&g_nodes[call->arguments[contract.format-1]];
    if(fmt->kind!=EX_STRING) return;
    int literal=(int)fmt->value;
    int64_t *text=g_string_values[literal];
    int length=g_string_lengths[literal],arg=contract.first-1;
    for(int i=0;i<length && text[i];i++) {
        if(text[i]!='%') continue;
        i++;
        if(i<length && text[i]=='%') continue;
        bool suppress=i<length && text[i]=='*';
        if(suppress) i++;
        int width=i;
        bool positive=false;
        while(i<length && text[i]>='0' && text[i]<='9') {
            if(text[i]!='0') positive=true;
            i++;
        }
        if(i!=width && !positive) {
            native_diagnostic("format",call->line,"zero scanf width");
            return;
        }
        int rank=0;
        if(i<length && text[i]=='l') { rank=1;i++; }
        else if(i<length && text[i]=='h') {
            rank=-1;i++;
            if(i<length && text[i]=='h') { rank=-2;i++; }
        }
        if(i>=length || text[i]<=0 || text[i]>=128 || !strchr("diuoxXcspn[",(int)text[i]) ||
           (rank && strchr("csp[",(int)text[i]))) {
            native_diagnostic("format",call->line,"invalid or unsupported native scanf conversion");
            return;
        }
        int conversion=(int)text[i];
        if(conversion=='[') {
            i++;
            if(i<length && text[i]=='^') i++;
            if(i<length && text[i]==']') i++;
            while(i<length && text[i] && text[i]!=']') i++;
            if(i>=length || text[i]!=']') {
                native_diagnostic("format",call->line,"unterminated scanf scanset");
                return;
            }
        }
        if(suppress || !contract.first) continue;
        if(arg>=call->argc) {
            native_diagnostic("format",call->line,"missing scanf destination");
            return;
        }
        int node=call->arguments[arg++];
        if(g_nodes[node].kind==EX_STRING || !scan_destination(value_type(node),conversion,rank))
            native_diagnostic("format",call->line,"scanf requires a writable destination of the matching type");
    }
    if(contract.first && arg<call->argc)
        native_diagnostic("format",call->line,"extra scanf argument");
}

/* Literal-only checking. A runtime format has no statically knowable
 * argument list. For vprintf-style declarations validate only the syntax. */
static void check_printf_call(expression *call, function_contract contract)
{
    if(!contract.format || call->argc<contract.format) return;
    expression *fmt=&g_nodes[call->arguments[contract.format-1]];
    if(fmt->kind!=EX_STRING) {
        if(contract.first && call->argc<contract.first)
            native_diagnostic("format-security",call->line,"nonliteral printf format without arguments");
        return;
    }
    int literal=(int)fmt->value;
    int64_t *text=g_string_values[literal];
    int length=g_string_lengths[literal],arg=contract.first-1;
    for(int i=0;i<length && text[i];i++) {
        if(text[i]!='%') continue;
        i++;
        if(i<length && text[i]=='%') continue;
        while(i<length && text[i]>0 && text[i]<128 && strchr("#0- +",(int)text[i])) i++;
        for(int part=0;part<2;part++) {
            if(part && (i>=length || text[i]!='.')) break;
            if(part) i++;
            if(i<length && text[i]=='*') {
                if(contract.first && (arg>=call->argc ||
                   integer_promotion_type(value_type(call->arguments[arg++]))!=1)) {
                    native_diagnostic("format",call->line,"printf width or precision requires int");
                    return;
                }
                i++;
            } else while(i<length && text[i]>='0' && text[i]<='9') i++;
        }
        int rank=0;
        if(i<length && text[i]=='l') { rank=1;i++; }
        else if(i<length && text[i]=='h') {
            rank=-1;i++;
            if(i<length && text[i]=='h') { rank=-2;i++; }
        }
        if(i>=length || text[i]<=0 || text[i]>=128 || !strchr("diuoxXcsp",(int)text[i]) ||
           (rank && strchr("csp",(int)text[i]))) {
            native_diagnostic("format",call->line,"invalid or unsupported native printf conversion");
            return;
        }
        if(!contract.first) continue;
        if(arg>=call->argc) {
            native_diagnostic("format",call->line,"missing printf argument");
            return;
        }
        int type=integer_promotion_type(value_type(call->arguments[arg++]));
        int conversion=(int)text[i];
        bool valid;
        if(conversion=='s') valid=char_pointer(type);
        else if(conversion=='p') valid=type_is_pointer(type);
        else {
            bool natural=rank>=0 && strchr("uoxX",conversion)!=NULL;
            valid=g_types[type].kind==(natural ? TY_UNSIGNED_WORD : TY_WORD) &&
                  g_types[type].count==(rank>0 ? 1 : 0);
        }
        if(!valid) native_diagnostic("format",call->line,"printf argument type mismatch");
    }
    if(contract.first && arg<call->argc)
        native_diagnostic("format",call->line,"extra printf argument");
}

static void function_attributes(function_contract *contract,bool internal_inline)
{
    parse_attributes(contract,internal_inline,NULL);
}
