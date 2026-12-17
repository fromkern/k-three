// SPDX-License-Identifier: GPL-2.0
#include <asm/k3_params.h>

int k3_params_ops(void)
{
    unsigned char byte = 0;
    unsigned short u = 0;
    short s = 0;
    __k3_u54 wide = { 0, 0 };
    char buf[28];
    const char *maximum = "58149737003040059690390168\n";
    int i;

    if (k3_param_byte("19682", 0, &byte) || byte != 19682 ||
        k3_param_byte("19683", 0, &byte) != -ERANGE || byte != 19682 ||
        k3_param_byte("-1", 0, &byte) != -EINVAL || byte != 19682)
        return 1;
    if (k3_param_ushort("387420488", 0, &u) || u != 387420488 ||
        k3_param_ushort("387420489", 0, &u) != -ERANGE || u != 387420488)
        return 2;
    if (k3_param_short("-193710244", 0, &s) || s != -193710244 ||
        k3_param_short("-193710245", 0, &s) != -ERANGE || s != -193710244 ||
        k3_param_short("193710244", 0, &s) || s != 193710244 ||
        k3_param_short("193710245", 0, &s) != -ERANGE || s != 193710244)
        return 3;
    if (k3_param_format54(buf, &wide) != 2 || buf[0] != '0' || buf[1] != '\n' || buf[2])
        return 4;
    if (kstrtoull(maximum, 0, &wide) ||
        kstrtoull("58149737003040059690390169", 0, &wide) != -ERANGE ||
        k3_param_format54(buf, &wide) != 27)
        return 5;
    for (i = 0; i < 28; i++)
        if (buf[i] != maximum[i])
            return 6;
    return 0;
}
