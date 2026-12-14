/* SPDX-License-Identifier: EUPL-1.2 */
/* Constant expressions use exactly the native word domains. Products are
 * reduced trit by trit, so no host-wide multiplication can overflow. */
static int64_t convert_constant(int64_t value,int type);
#define C_WORD_MAX INT64_C(3812798742493)
#define C_WORD_RANGE INT64_C(7625597484987)
static int64_t constant_wrap(int64_t value)
{
    if(value>C_WORD_MAX) return value-C_WORD_RANGE;
    if(value< -C_WORD_MAX) return value+C_WORD_RANGE;
    return value;
}
static int64_t constant_natural(int64_t value) { return value<0 ? value+C_WORD_RANGE : value; }
static int64_t constant_product(int64_t first,int64_t second)
{
    int64_t result=0;
    while(second) {
        int64_t quotient=second/3,digit=second%3;
        if(digit==2) { quotient++;digit=-1; }
        if(digit== -2) { quotient--;digit=1; }
        result=constant_wrap(result+digit*first);
        first=constant_wrap(first*3);second=quotient;
    }
    return result;
}
/* Native C AND/OR use balanced-trit min/max, not host binary bitwise math. */
static int64_t constant_lattice(int64_t first,int64_t second,bool maximum)
{
    int64_t result=0,place=1;
    for(int i=0;i<27;i++) {
        int64_t a=first%3,b=second%3;
        if(a>1)a-=3;
        if(a< -1)a+=3;
        if(b>1)b-=3;
        if(b< -1)b+=3;
        first=(first-a)/3;second=(second-b)/3;
        result+=(maximum ? (a>b ? a : b) : (a<b ? a : b))*place;
        if(i<26)place*=3;
    }
    return result;
}
static bool g_constant_probe;
static bool evaluate_constant(int n,int64_t *value)
{
    expression *e=&g_nodes[n];int64_t first,second;
    if(e->kind==EX_CALL && strcmp(e->name,"__builtin_constant_p")==0) { *value=constant_query(e->arguments[0]);return true; }
    if(e->kind==EX_NUMBER) { *value=e->value;return true; }
    if(e->kind==EX_CAST) {
        if(!type_is_integer(e->type) || !evaluate_constant(e->left,&first)) return false;
        *value=convert_constant(first,e->type);return true;
    }
    if(e->kind==EX_UNARY) {
        if(!evaluate_constant(e->left,&first)) return false;
        *value=e->op==TOK_NOT ? first==0 : e->op==TOK_MINUS ? -first : first;
        return true;
    }
    if(e->kind==EX_CONDITIONAL) {
        if(!evaluate_constant(e->left,&first)) return false;
        if(first && e->omitted_middle) { *value=first;return true; }
        return evaluate_constant(first ? e->right : e->third,value);
    }
    if(e->kind!=EX_BINARY || !evaluate_constant(e->left,&first)) return false;
    if(e->op==TOK_ANDAND && !first) { *value=0;return true; }
    if(e->op==TOK_OROR && first) { *value=1;return true; }
    if(!evaluate_constant(e->right,&second)) return false;
    int left=value_type(e->left),right=value_type(e->right);
    bool natural=type_is_unsigned_word(left) || type_is_unsigned_word(right);
    int64_t a=natural ? constant_natural(first) : first;
    int64_t b=natural ? constant_natural(second) : second;
    switch(e->op) {
    case TOK_PLUS:*value=(natural || g_wrap_signed) ? constant_wrap(first+second) : first+second;break;
    case TOK_MINUS:*value=(natural || g_wrap_signed) ? constant_wrap(first-second) : first-second;break;
    case TOK_STAR:
        if(natural || g_wrap_signed) *value=constant_product(first,second);
        else {
            int64_t magnitude_first=first<0 ? -first : first;
            int64_t magnitude_second=second<0 ? -second : second;
            if(magnitude_first && magnitude_second>C_WORD_MAX/magnitude_first)
                { if(g_constant_probe) return false;type_error("signed constant multiplication overflows native word"); }
            *value=first*second;
        }
        break;
    case TOK_AMP:case TOK_BITOR:
        *value=constant_lattice(first,second,e->op==TOK_BITOR);break;
    case TOK_SLASH:case TOK_PERCENT:
        if(!second) { if(g_constant_probe) return false;type_error("division by zero in constant expression"); }
        *value=e->op==TOK_SLASH ? a/b : a%b;
        if(natural && *value>C_WORD_MAX) *value-=C_WORD_RANGE;
        break;
    case TOK_SHL:case TOK_SHR: {
        int64_t count=type_is_unsigned_word(right) ? constant_natural(second) : second;
        bool unsigned_left=type_is_unsigned_word(left);
        if(count<0 || count>=27) {
            if(unsigned_left) { *value=0;return true; }
            { if(g_constant_probe) return false;type_error("constant shift count outside native 0..26 range"); }
        }
        int64_t scale=1;
        for(int64_t i=0;i<count;i++) scale*=3;
        if(e->op==TOK_SHL) {
            if(unsigned_left) {
                *value=first;
                for(int64_t i=0;i<count;i++) *value=constant_wrap(*value*3);
            } else {
                int64_t magnitude=first<0 ? -first : first;
                if(magnitude>C_WORD_MAX/scale) { if(g_constant_probe) return false;type_error("signed constant shift overflows native word"); }
                *value=first*scale;
            }
        } else if(unsigned_left) {
            *value=constant_natural(first)/scale;
            if(*value>C_WORD_MAX) *value-=C_WORD_RANGE;
        }
        else {
            *value=first/scale;int64_t remainder=first%scale;
            if(remainder>scale/2) (*value)++;
            if(remainder< -scale/2) (*value)--;
        }
        break;
    }
    case TOK_EQ:*value=a==b;break;case TOK_NEQ:*value=a!=b;break;
    case TOK_LT:*value=a<b;break;case TOK_LE:*value=a<=b;break;
    case TOK_GT:*value=a>b;break;case TOK_GE:*value=a>=b;break;
    case TOK_ANDAND:*value=first!=0 && second!=0;break;
    case TOK_OROR:*value=first!=0 || second!=0;break;
    default:return false;
    }
    if(*value< -C_WORD_MAX || *value>C_WORD_MAX) { if(g_constant_probe) return false;type_error("signed constant outside native 27-trit range"); }
    return true;
}
static bool constant_query(int node)
{
    bool saved=g_constant_probe;g_constant_probe=true;
    int64_t value;bool result=evaluate_constant(node,&value);
    g_constant_probe=saved;return result;
}

static int64_t parse_integer_constant_expression(const char *what,int *type)
{
    if(g_expression_depth==0) g_node_count=0;
    int n=parse_assignment_node();int64_t value;
    *type=value_type(n);
    if(!type_is_integer(*type) || !evaluate_constant(n,&value)) {
        fprintf(stderr,"k3cc:%d: error: %s must be a constant integer\n",cur_tok()->line,what);exit(1);
    }
    return value;
}
static int parse_enum_specifier(void)
{
    expect_tok(TOK_ENUM,"enum");
    token *tag=cur_tok();bool named=match_tok(TOK_IDENT);
    int index=named ? find_enum_tag(tag->text) : -1;
    if(index<0) {
        if(named && find_struct(tag->text)>=0) type_error("enum tag conflicts with struct tag");
        /* The lexer can recycle a declaration window. Preserve tag identity
         * by table index through growth, including incomplete forward tags. */
        if(g_enum_count==g_enum_capacity) {
            int limit=g_sections ? MAX_TYPES : MAX_ENUMS;
            if(g_enum_count>=limit) type_error("enum tag capacity exceeded");
            int capacity=g_enum_capacity ? g_enum_capacity*2 : 64;
            if(capacity>limit) capacity=limit;
            enum_tag *tags=realloc(g_enums,(size_t)capacity*sizeof(*tags));
            if(!tags) type_error("cannot allocate enum tag table");
            g_enums=tags;g_enum_capacity=capacity;
        }
        index=g_enum_count++;
        g_enums[index]=(enum_tag){0};
        if(named) snprintf(g_enums[index].name,MAX_IDENT,"%s",tag->text);
    }
    int type=intern_type(TY_ENUM,index,0,0);
    if(!match_tok(TOK_LBRACE)) {
        if(!named) type_error("anonymous enum requires a definition");
        return type;
    }
    if(g_enums[index].complete) type_error("duplicate enum definition");
    int count=0;int64_t previous=0;
    while(cur_tok()->type!=TOK_RBRACE) {
        token *name=cur_tok();expect_tok(TOK_IDENT,"enumerator name");
        if(find_enum_value(name->text)>=0 || find_local(name->text)>=0 ||
           find_global(name->text)>=0 || find_function(name->text)>=0 || find_alias(name->text)>=0)
            type_error("enumerator conflicts with ordinary identifier");
        int64_t value;
        if(match_tok(TOK_ASSIGN)) {
            int initializer_type;
            value=parse_integer_constant_expression("enumerator value",&initializer_type);
            if(type_is_unsigned_word(initializer_type) && value<0)
                type_error("enumerator value exceeds native signed word range");
        } else {
            if(count && previous==C_WORD_MAX) type_error("implicit enumerator overflows native signed word");
            value=count ? previous+1 : 0;
        }
        if(g_enum_value_count==g_enum_value_capacity) {
            int limit=g_sections ? MAX_TOKENS : MAX_ENUM_VALUES;
            if(g_enum_value_count>=limit) type_error("enumerator capacity exceeded");
            int capacity=g_enum_value_capacity ? g_enum_value_capacity*2 : 64;
            if(capacity>limit) capacity=limit;
            enum_constant *values=realloc(g_enum_values,(size_t)capacity*sizeof(*values));
            if(!values) type_error("cannot allocate enumerator table");
            g_enum_values=values;g_enum_value_capacity=capacity;
        }
        enum_constant *constant=&g_enum_values[g_enum_value_count++];
        snprintf(constant->name,MAX_IDENT,"%s",name->text);constant->value=value;
        previous=value;count++;
        if(!match_tok(TOK_COMMA)) break;
    }
    expect_tok(TOK_RBRACE,"'}' after enum definition");
    if(!count) type_error("empty enum is unsupported");
    g_enums[index].complete=true;return type;
}
#undef C_WORD_MAX
#undef C_WORD_RANGE
/* C11 assertions are checked during parsing, including unevaluated branches. */
static bool parse_static_assertion_if_present(void)
{
    if(cur_tok()->type!=TOK_IDENT || strcmp(cur_tok()->text,"_Static_assert")!=0) return false;
    advance_tok();expect_tok(TOK_LPAREN,"'(' after _Static_assert");
    int type;int64_t value=parse_integer_constant_expression("static assertion",&type);
    char message[MAX_STR]="static assertion failed";
    if(match_tok(TOK_COMMA)) {
        int used=0;
        do {
            token *text=cur_tok();expect_tok(TOK_STR,"static assertion message");
            if(g_string_wide[text->val]) type_error("static assertion message requires an ordinary string literal");
            int length=g_string_lengths[text->val];
            for(int i=0;i<length && used<MAX_STR-1;i++) {
                int64_t c=g_string_values[text->val][i];message[used++]=(char)(c>=32 && c<127 ? c : '?');
            }
        } while(cur_tok()->type==TOK_STR);
        message[used]=0;
    }
    expect_tok(TOK_RPAREN,"')' after static assertion");
    expect_tok(TOK_SEMI,"';' after static assertion");
    if(!value) { fprintf(stderr,"k3cc:%d: error: static assertion failed: %s\n",cur_tok()->line,message);exit(1); }
    return true;
}
