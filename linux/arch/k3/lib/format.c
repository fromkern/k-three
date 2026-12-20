// SPDX-License-Identifier: GPL-2.0-only
/* Compile Linux's formatter independently of its extended pointer codecs.
 * The latter keep the pointer hashing policy and the original dispatcher. */
#ifndef __K3_NATIVE_T27__
#error K3 format core requires native T27
#endif
#ifndef CONFIG_MODULES
#define __DISABLE_EXPORTS
#endif
#define K3_FORMAT_CORE
#include "../../../lib/vsprintf.c"
