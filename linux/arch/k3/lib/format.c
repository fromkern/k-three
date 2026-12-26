// SPDX-License-Identifier: GPL-2.0-only
/* Compile Linux's formatter independently of its extended pointer codecs.
 * Keep the hashing policy and RNG callback here. lib/vsprintf.o owns
 * the original extended pointer dispatcher. */
#ifndef __K3_NATIVE_T27__
#error K3 format core requires native T27
#endif
#ifndef CONFIG_MODULES
#define __DISABLE_EXPORTS
#endif
#define K3_FORMAT_CORE
#include "../../../lib/vsprintf.c"
