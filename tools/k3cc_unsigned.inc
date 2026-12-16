/* SPDX-License-Identifier: EUPL-1.2 */
/* Each definition is a separate C11-sized string. The native frontend compiles
 * it only when unsigned multiply/divide/shift operations need the runtime. */
#define K3_UWORD_SOURCE(users, ...) {users, #__VA_ARGS__},
static const struct { unsigned users; const char *source; } g_unsigned_definitions[]={
#include "../runtime/uword.c"
};
#undef K3_UWORD_SOURCE

static void append_unsigned_runtime(FILE *out)
{
    int aliases=g_alias_count,enum_values=g_enum_value_count;
    bool wrap_signed=g_wrap_signed,wrap_pointers=g_wrap_pointers;
    /* Runtime algorithms use proven bounded, checked primitive arithmetic.
     * Lowering their multiplications back to themselves would recurse. */
    g_wrap_signed=false;g_wrap_pointers=false;
    g_alias_count=0;g_enum_value_count=0;g_parsing_unsigned_runtime=true;
    for(size_t i=0;i<sizeof(g_unsigned_definitions)/sizeof(g_unsigned_definitions[0]);i++) {
        if(!(g_unsigned_definitions[i].users & g_unsigned_ops)) continue;
        lex(g_unsigned_definitions[i].source,NULL);g_token_pos=0;
        while(cur_tok()->type!=TOK_EOF) parse_external_declaration(out);
    }
    g_parsing_unsigned_runtime=false;g_alias_count=aliases;g_enum_value_count=enum_values;
    g_wrap_signed=wrap_signed;g_wrap_pointers=wrap_pointers;
}
