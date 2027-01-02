/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_FCNTL_H
#define _ASM_K3_FCNTL_H
#ifdef __K3_NATIVE_T27__
#include <uapi/asm-generic/fcntl.h>
/* Syscall open flags are numeric Linux ABI values. */
#undef O_SYNC
#define O_SYNC (__O_SYNC + O_DSYNC)
#undef O_TMPFILE
#define O_TMPFILE (__O_TMPFILE + O_DIRECTORY)
#else
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_CREAT 64
#define O_EXCL 128
#define O_NOCTTY 256
#define O_TRUNC 512
#define O_APPEND 1024
#define O_NONBLOCK 2048
#endif
#endif
