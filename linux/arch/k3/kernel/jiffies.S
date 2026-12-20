; SPDX-License-Identifier: GPL-2.0-only
; The low natural limb is the UP volatile tick counter. INITIAL_JIFFIES
; starts 300 seconds before its first wrap at the configured 100 Hz.
#include <generated/autoconf.h>
#if CONFIG_HZ != 100
#error K3 jiffies storage requires the native 100 Hz tick
#endif
.section .data
.global g_jiffies_64
.global g_jiffies
g_jiffies_64:
g_jiffies:
    .word -30000
    .word 0
