/* SPDX-License-Identifier: EUPL-1.2 */
#include "trentry.h"
#include <assert.h>
#include <stdio.h>
struct tr_entry_options *fixture_options(void);
int fixture_result(void);
int main(void)
{
    char *argv[] = {"probe", "argument", 0};
    char *envp[] = {"ENTRY=ternary", 0};
    struct tr_entry_options *options = fixture_options();
    assert(tr_entry_call(2, argv, envp, options) == 0);
    assert(fixture_result() == 42);
    assert(tr_entry_call(1, argv, envp, options) == TR_RUNTIME_INVALID);
    assert(tr_entry_call(2, argv, envp, 0) == TR_RUNTIME_INVALID);
    puts("host C ABI entry: argc argv envp dispatch, result and rejected malformed vector passed");
    return 0;
}
