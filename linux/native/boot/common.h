/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_BOOT_COMMON_H
#define K3_NATIVE_BOOT_COMMON_H
#include "../lib/page.c"
#include "../lib/bitmap.c"
#include "../lib/buddy.c"
#include "../lib/string.c"
#include "../lib/control.c"
#define CTL K3_NATIVE_CONTROL_BASE
#define USER_CODE 59049
#define USER_STACK_PAGE 10206
#define USER_STACK 10935
#define USER_DATA 43046721
#define KERNEL_STACK 2000000
#define KERNEL_STACK_PAGE 1999647
#define RAM_PFN 10460352960
#endif
