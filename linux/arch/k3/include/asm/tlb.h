/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _ASM_K3_TLB_H
#define _ASM_K3_TLB_H

#ifdef __K3_NATIVE_T27__
#ifdef CONFIG_MMU
#error K3 native TLB gather and page-table invalidation are not implemented
#endif
#include <linux/preempt.h>

/*
 * NOMMU supervisor copies borrow temporary aliases in ASID 0. An NMI
 * could interrupt their setup or teardown and cannot safely reuse them.
 * Ordinary copies still require the user ASID and access checks.
 */
#define nmi_uaccess_okay() (!in_nmi())
#else
#include <asm-generic/tlb.h>
#endif

#endif
