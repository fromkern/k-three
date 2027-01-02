/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/include/asm/mmu_context.h
 *
 * NOMMU MMU context management operations for K-Three.
 */

#ifndef _ASM_K3_MMU_CONTEXT_H
#define _ASM_K3_MMU_CONTEXT_H

#ifdef __K3_NATIVE_T27__
#include <asm/k3_context.h>
#include <asm/barrier.h>
#include <asm/uaccess.h>
struct mm_struct;
struct task_struct;
extern struct mm_struct init_mm;

/* Context lifetime follows mm_count, independent of the calling task.
 * Pass the embedded context, never a pointer narrowed to an ASID. */
#define init_new_context(tsk, mm) ((void)(tsk), k3_mm_create(&(mm)->context))
#define destroy_context(mm) do { if (!k3_mm_drop(&(mm)->context)) __builtin_trap(); } while (0)
/* The first exec of a kernel thread calls mm_release with no old mm.
 * Its borrowed active_mm has no user-copy binding to detach. */
#define deactivate_mm(tsk, mm) do { \
    struct mm_struct *k3_old_mm = (mm); \
    (void)(tsk); \
    if (k3_old_mm) k3_mm_detach(&k3_old_mm->context); \
} while (0)
#define activate_mm(prev, next) do { \
    struct mm_struct *k3_next_mm = (next); \
    (void)(prev); \
    if (!k3_next_mm) __builtin_trap(); \
    if (k3_next_mm == &init_mm) k3_uaccess_set_asid(0); \
    else k3_mm_bind(&k3_next_mm->context); \
    mb(); \
} while (0)
#define switch_mm(prev, next, tsk) do { (void)(tsk); activate_mm(prev, next); } while (0)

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
