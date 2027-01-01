/* SPDX-License-Identifier: EUPL-1.2 */
/* Standalone T27X. Independent wire vectors, no ping or KNet encoder. */
#include "trlinux.h"

static int check_packets(void)
{
    int p[37] = {
        69, 0, 0, 37, 161, 94, 0, 0, 22, 1, 3, 27, 127, 0, 0, 1, 127, 3, 2, 91,
        8, 0, 106, 32, 205, 234, 255, 254, 0, 255, 254, 3, 27, 9, 0, 233, 165
    };
    const int expected[37] = {
        69, 0, 0, 37, 0, 1, 64, 0, 64, 1, 58, 120, 127, 3, 2, 91, 127, 0, 0, 1,
        0, 0, 114, 32, 205, 234, 255, 254, 0, 255, 254, 3, 27, 9, 0, 233, 165
    };
    int reply[37], i;
    long fd = tr_syscall(__NR_open, (long)"/dev/knet", 2, 0);
    long other = tr_syscall(__NR_open, (long)"/dev/knet", 2, 0);
    if (fd < 0 || other < 0)
        return 1;
    if (tr_syscall(__NR_write, fd, (long)p, 27) != -90)
        return 2;
    p[11]++;
    if (tr_syscall(__NR_write, fd, (long)p, 37) != -74)
        return 3;
    p[11]--;
    p[36]--;
    if (tr_syscall(__NR_write, fd, (long)p, 37) != -74)
        return 4;
    p[36] = -1;
    if (tr_syscall(__NR_write, fd, (long)p, 37) != -22)
        return 5;
    p[36] = 256;
    if (tr_syscall(__NR_write, fd, (long)p, 37) != -22)
        return 6;
    p[36] = 165;
    p[6] = 32;
    if (tr_syscall(__NR_write, fd, (long)p, 37) != -95)
        return 7;
    p[6] = 0;
    if (tr_syscall(__NR_read, fd, (long)reply, 37) != -11)
        return 8;
    if (tr_syscall(__NR_write, fd, (long)p, 37) != 37)
        return 9;
    if (tr_syscall(__NR_read, other, (long)reply, 37) != -11 ||
        tr_syscall(__NR_write, fd, (long)p, 37) != -11)
        return 10;
    if (tr_syscall(__NR_read, fd, (long)reply, 36) != -90 ||
        tr_syscall(__NR_read, fd, (long)reply, 37) != 37)
        return 11;
    for (i = 0; i < 37; i++)
        if (reply[i] != expected[i])
            return 20 + i;
    if (tr_syscall(__NR_read, fd, (long)reply, 37) != -11)
        return 12;
    if (tr_syscall(__NR_close, fd, 0, 0) || tr_syscall(__NR_close, other, 0, 0))
        return 13;
    return 0;
}

void tr_linux_start(int argc, char **argv, char **envp)
{
    tr_syscall(__NR_exit, check_packets(), 0, 0);
    __builtin_trap();
}
