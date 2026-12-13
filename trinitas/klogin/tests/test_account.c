/* SPDX-License-Identifier: EUPL-1.2 */
#include "klogin.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static struct tr_account account;
static int parse(const char *line)
{
    return tr_account_parse(line, (long)strlen(line), &account);
}
int main(void)
{
    char long_name[TR_LOGIN_NAME + 1];
    assert(!parse("root:x:0:0:root:/:/bin/ksh\n"));
    assert(account.uid == 0 && !strcmp(account.shell, "/bin/ksh"));
    assert(!parse("user:!:3812798742493:7::/home/user:/bin/ksh"));
    assert(account.uid == 3812798742493L);
    assert(parse("user:x:3812798742494:7::/:/bin/ksh") < 0);
    assert(parse("user:x:-1:0::/:/bin/ksh") < 0);
    assert(parse("user:x::0::/:/bin/ksh") < 0);
    assert(parse("user:x:1:0::relative:/bin/ksh") < 0);
    assert(parse("user:x:1:0::/:relative") < 0);
    assert(parse("user:x:1:0::/:/bin/ksh:extra") < 0);
    assert(parse("user:x:1:0::/\n:/bin/ksh") < 0);
    assert(!tr_login_name_valid("-root") && !tr_login_name_valid("../root"));
    memset(long_name, 'a', sizeof(long_name)); long_name[sizeof(long_name) - 1] = 0;
    assert(!tr_login_name_valid(long_name));
    assert(tr_account_parse("", 0, &account) < 0);
    assert(tr_account_parse("a", TR_LOGIN_LINE, &account) < 0);
    assert(!tr_login_authentication_available());
    puts("host klogin: account format, bounds, T27 IDs, fail-closed capability passed");
    return 0;
}
