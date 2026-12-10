/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_BOOT_COMMON_H
#define K3_NATIVE_BOOT_COMMON_H
#ifdef K3_NATIVE_SEPARATE_BUILD
#include <k3/page.h>
#include <k3/bitmap.h>
#include <k3/buddy.h>
#include <k3/string.h>
#include <k3/control.h>
#include <k3/uaccess.h>
#else
#include "../lib/page.c"
#include "../lib/bitmap.c"
#include "../lib/buddy.c"
#include "../lib/string.c"
#include "../lib/control.c"
#include "../lib/uaccess.c"
#endif
#define CTL K3_NATIVE_CONTROL_BASE
#define USER_CODE 59049
#define USER_STACK_PAGE 10206
#define USER_STACK 10935
#define USER_DATA 43046721
#define KERNEL_STACK 2000000
#define KERNEL_STACK_PAGE 1999647
#define RAM_PFN 10460352960
#endif
