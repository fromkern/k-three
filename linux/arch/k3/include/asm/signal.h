/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_SIGNAL_H
#define _ASM_K3_SIGNAL_H
#ifndef __K3_NATIVE_T27__
#include "host/signal.h"
#else
/* Native logical flags, not binary protocol flag encodings. */
#define SA_NOCLDSTOP 1UL
#define SA_NOCLDWAIT 3UL
#define SA_SIGINFO 9UL
#define SA_ONSTACK 27UL
#define SA_RESTART 81UL
#define SA_NODEFER 243UL
#define SA_RESETHAND 729UL
#include <asm-generic/signal.h>
#include <uapi/asm/sigcontext.h>
#endif
#endif
