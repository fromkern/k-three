/* SPDX-License-Identifier: EUPL-1.2 */
#include "klogin.h"
#include <stdio.h>
#include <string.h>
int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "--check-user")) {
        if (!tr_login_name_valid(argv[2])) {
            fputs("klogin: invalid account name\n", stderr);
            return 2;
        }
        puts("valid account name syntax (identity and credentials not checked)");
        return 0;
    }
    fputs("klogin: authentication/session creation unavailable; login denied\n", stderr);
    return 3;
}
