/* SPDX-License-Identifier: GPL-2.0 */
/*
 * arch/k3/include/asm/mmu_context.h
 *
 * NOMMU MMU context management operations for K-Three.
 */

#ifndef _ASM_K3_MMU_CONTEXT_H
#define _ASM_K3_MMU_CONTEXT_H

#ifdef __K3_NATIVE_T27__
/* Linux task/MM lifecycle is not wired to reference ASID ownership. Do not
 * inherit host NOMMU success stubs for a native context operation. */
#define init_new_context(...) ({ _Static_assert(0,"native Linux MM context lifecycle is not implemented"); -1; })
#define K3_MM_CONTEXT_UNSUPPORTED() do { _Static_assert(0,"native Linux MM context lifecycle is not implemented"); } while(0)
#define destroy_context(...) K3_MM_CONTEXT_UNSUPPORTED()
#define activate_mm(...) K3_MM_CONTEXT_UNSUPPORTED()
#define switch_mm(...) K3_MM_CONTEXT_UNSUPPORTED()
#define deactivate_mm(...) K3_MM_CONTEXT_UNSUPPORTED()
#include <asm/uaccess.h>
struct mm_struct;
struct task_struct;

/* On UP NOMMU the supervisor remains in ASID zero. Borrowing active_mm
 * never grants access to its user mappings. Linux owns the lazy mm
 * reference and the saved trap ASID must survive until return or teardown. */
static inline void enter_lazy_tlb(struct mm_struct *mm, struct task_struct *task)
{
    if (!mm || !task)
        __builtin_trap();
    k3_uaccess_set_asid(0);
}
#else
#include <linux/mm_types.h>
#include <asm-generic/mm_hooks.h>

#define init_new_context(tsk, mm)   0
#define destroy_context(mm)         do { } while (0)
#define activate_mm(prev, next)     do { } while (0)
#define switch_mm(prev, next, tsk)  do { } while (0)
#define deactivate_mm(tsk, mm)      do { } while (0)
#define enter_lazy_tlb(mm, tsk)     do { } while (0)

#endif /* native lifecycle diagnostics / host NOMMU */
#endif /* _ASM_K3_MMU_CONTEXT_H */
