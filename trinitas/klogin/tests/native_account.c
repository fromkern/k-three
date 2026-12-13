/* SPDX-License-Identifier: EUPL-1.2 */
#include "klogin.h"
static struct tr_account account;
int main(void)
{
    const char *line = "user:x:3812798742493:0::/:/bin/ksh";
    int n = 0;
    while (line[n]) n++;
    if (tr_account_parse(line, n, &account)) return -1;
    if (account.uid != 3812798742493L || account.gid != 0) return -2;
    if (tr_login_name_valid("../root")) return -3;
    if (tr_login_authentication_available()) return -4;
    return 42;
}
