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

static int contract_index(void)
{
    token *arg=cur_tok();
    expect_tok(TOK_NUM,"parameter index");
    if(arg->val<1 || arg->val>MAX_ARGS) type_error("invalid attribute parameter index");
    return (int)arg->val;
}

static void parse_attributes(function_contract *contract,bool internal_inline,int *cleanup,bool object)
{
    while(cur_tok()->type==TOK_IDENT &&
          (!strcmp(cur_tok()->text,"__attribute__") || !strcmp(cur_tok()->text,"__attribute"))) {
        advance_tok();
        expect_tok(TOK_LPAREN,"'(' after attribute");
        expect_tok(TOK_LPAREN,"'(' before attribute list");
        do {
            token *name=cur_tok();
            if(name->type==TOK_CONST) advance_tok();
            else expect_tok(TOK_IDENT,"function attribute");
            if(!strcmp(name->text,"__unused__") || !strcmp(name->text,"unused")) contract->maybe_unused=true;
            else if(!strcmp(name->text,"__used__") || !strcmp(name->text,"used")) contract->retain=true;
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
            else if(!strcmp(name->text,"alloc_size") || !strcmp(name->text,"__alloc_size__")) {
                expect_tok(TOK_LPAREN,"'(' before allocation size");
                int size=contract_index(),count=match_tok(TOK_COMMA) ? contract_index() : 0;
                expect_tok(TOK_RPAREN,"')' after allocation size");
                if(contract->alloc_size && (size!=contract->alloc_size || count!=contract->alloc_count))
                    type_error("conflicting alloc_size attributes");
                contract->alloc_size=size;contract->alloc_count=count;
            }
            else if(!strcmp(name->text,"nonnull") || !strcmp(name->text,"__nonnull__")) {
                expect_tok(TOK_LPAREN,"'(' before nonnull indices");
                do { contract->nonnull |= 1u<<(contract_index()-1); } while(match_tok(TOK_COMMA));
                expect_tok(TOK_RPAREN,"')' after nonnull indices");
            }
            else if(!strcmp(name->text,"__malloc__") || !strcmp(name->text,"malloc"))
                contract->alloc_result=true;
            else if(!strcmp(name->text,"__noinline__") || !strcmp(name->text,"noinline"))
                contract->no_inline=true;
            else if(!strcmp(name->text,"__cold__") || !strcmp(name->text,"cold")) contract->cold=true;
            else if(!strcmp(name->text,"weak") || !strcmp(name->text,"__weak__")) contract->weak=true;
            else if(!strcmp(name->text,"__no_instrument_function__") ||
                    !strcmp(name->text,"no_instrument_function")) contract->no_instrument=true;
            else if(name->type==TOK_CONST || !strcmp(name->text,"__const__")) {
                /* A const function also satisfies the pure contract. Keep
                 * the stronger promise across redeclarations without
                 * folding calls or losing argument effects at -O0. */
                contract->pure=true;
                contract->const_function=true;
            }
            else if(!strcmp(name->text,"pure") || !strcmp(name->text,"__pure__")) contract->pure=true;
            else if(!strcmp(name->text,"__warn_unused_result__") || !strcmp(name->text,"warn_unused_result"))
                contract->warn_unused=true;
            else if(!strcmp(name->text,"__noreturn__") || !strcmp(name->text,"noreturn")) contract->no_return=true;
            else if(object && (!strcmp(name->text,"aligned") || !strcmp(name->text,"__aligned__"))) {
                expect_tok(TOK_LPAREN,"'(' after aligned");
                int type;
                if(parse_integer_constant_expression("native word alignment",&type)!=1)
                    type_error("only one-word aligned attributes are implemented");
                expect_tok(TOK_RPAREN,"')' after alignment");
            }
            else if(!strcmp(name->text,"__section__") || !strcmp(name->text,"section")) {
                expect_tok(TOK_LPAREN,"'(' before section");
                char section[MAX_STR];
                parse_section_name(section);
                if(!strcmp(section,".init.setup")) contract->setup=true;
                else if(!strcmp(section,"__param")) contract->param=true;
                else if(!strcmp(section,".k3.linux.notes")) contract->linux_notes=true;
                else if(!strcmp(section,".modinfo")) contract->modinfo=true;
                else if(!strcmp(section,".init.rodata")) contract->init_rodata=true;
                else if(!strcmp(section,".cpuidle.text")) contract->cpuidle_text=true;
                else if(!strcmp(section,".softirqentry.text")) contract->softirq_text=true;
                else if(!strcmp(section,".noinstr.text")) contract->noinstr_text=true;
                else if(!strcmp(section,".sched.text")) contract->sched_text=true;
                else if(!strcmp(section,".ref.text")) contract->ref_text=true;
                else if(!strcmp(section,".init.text")) contract->init_text=true;
                else if(!strcmp(section,".init.data")) contract->init_data=true;
                else if(!strcmp(section,".data") || !strcmp(section,".ref.data")) {
                    enum data_placement placement=!strcmp(section,".data") ? DATA_WRITABLE : DATA_REFERENCE;
                    if(contract->explicit_data && contract->explicit_data!=placement)
                        type_error("conflicting global data sections");
                    contract->explicit_data=placement;
                }
                else if(!strcmp(section,".data..once")) contract->once_data=true;
                else if(k3_class_index(section)) {
                    if(contract->sched_class) type_error("multiple scheduler class sections");
                    contract->sched_class=k3_class_index(section);
                }
                else if(k3_initcall_index(section)) {
                    if(contract->initcall) type_error("multiple initcall sections");
                    contract->initcall=k3_initcall_index(section);
                }
                else if(!strcmp(section,".data..init_thread_info")) contract->initial_thread=true;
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
                if(strcmp(name->text,"__gnu_inline__") && strcmp(name->text,"__unused__"))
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
    for(int i=0;i<MAX_ARGS;i++)
        if((contract.nonnull & (1u<<i)) &&
           (i>=symbol->arity || !type_is_pointer(symbol->parameter_types[i])))
            type_error("nonnull must name a pointer parameter");
    old->nonnull |= contract.nonnull;
    if(contract.alloc_size) {
        int size=contract.alloc_size,count=contract.alloc_count;
        int result=symbol->result_type;
        if(!type_is_pointer(result) || g_types[g_types[result].base].kind==TY_FUNCTION ||
           size>symbol->arity || !type_is_integer(symbol->parameter_types[size-1]) ||
           (count && (count>symbol->arity || !type_is_integer(symbol->parameter_types[count-1]))))
            type_error("alloc_size requires integer parameters and an object pointer result");
        if(old->alloc_size && (old->alloc_size!=size || old->alloc_count!=count))
            type_error("conflicting alloc_size attributes");
        old->alloc_size=size;old->alloc_count=count;
    }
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
    if((old->pure || contract.pure) && (old->no_return || contract.no_return ||
       g_types[symbol->result_type].kind==TY_VOID))
        type_error("pure function must return a value");
    /* T27 emits no profiling hooks and rejects -finstrument-functions.
     * Preserve this constraint across declarations, including inline bodies. */
    old->no_instrument |= contract.no_instrument;
    if(contract.weak && (symbol->internal || !g_sections || !g_link_symbols))
        type_error("weak functions require external linkage and sectioned relocatable output");
    old->weak |= contract.weak;
    old->pure |= contract.pure;
    old->const_function |= contract.const_function;
    old->no_return |= contract.no_return;
    if(contract.warn_unused && g_types[symbol->result_type].kind==TY_VOID)
        type_error("warn_unused_result requires a value");
    old->warn_unused |= contract.warn_unused;
    old->cold |= contract.cold;
    if(contract.retain) type_error("used function emission is unsupported");
    if(contract.param || contract.linux_notes || contract.modinfo || contract.setup || contract.init_rodata || contract.initial_thread || contract.sched_class || contract.initcall || contract.init_data || contract.explicit_data || contract.once_data) type_error("data section on a function");
    old->ref_text |= contract.ref_text;
    old->init_text |= contract.init_text;
    old->cpuidle_text |= contract.cpuidle_text;
    old->softirq_text |= contract.softirq_text;
    old->noinstr_text |= contract.noinstr_text;
    old->sched_text |= contract.sched_text;
    if(old->init_text + old->ref_text + old->sched_text + old->noinstr_text + old->cpuidle_text + old->softirq_text > 1) type_error("conflicting native text sections");
}

static void check_pointer_contracts(const expression *call,function_contract contract)
{
    int64_t value;
    for(int i=0;i<call->argc;i++) {
        if(!(contract.nonnull & (1u<<i))) continue;
        int arg=call->arguments[i];
        while(g_nodes[arg].kind==EX_CAST && type_is_pointer(g_nodes[arg].type))
            arg=g_nodes[arg].left;
        if(evaluate_constant(arg,&value) && !value)
            native_diagnostic("nonnull",call->line,"null argument to nonnull parameter");
    }
    if(!contract.alloc_size || contract.alloc_size>call->argc || contract.alloc_count>call->argc) return;
    int64_t size,count=1;
    if(!evaluate_constant(call->arguments[contract.alloc_size-1],&size) ||
       (contract.alloc_count && !evaluate_constant(call->arguments[contract.alloc_count-1],&count))) return;
    /* The largest representable T27 object difference is 3^27/2 rounded down. */
    if(size && count && (size<0 || count<0 || size>INT64_C(3812798742493)/count))
        native_diagnostic("alloc-size",call->line,"allocation exceeds native object range");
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
    parse_attributes(contract,internal_inline,NULL,false);
}
