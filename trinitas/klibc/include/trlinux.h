/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef TRINITAS_LINUX_H
#define TRINITAS_LINUX_H
#include <asm/unistd.h>
long tr_syscall(long number, long first, long second, long third);
long tr_getpid(void);
long tr_open_input(void *context, const char *path);
int tr_close_input(void *context, long descriptor);
#endif
