/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_STACKTRACE_H
#define K3_STACKTRACE_H

#include <asm/sections.h>
#include <asm/thread_info.h>

/* K3CC saves r6 on the descending stack but has no fixed frame chain.
 * Only report possible PCs and never print unrelated stack contents.
 * Position is a cell offset, including on stacks above LONG_MAX. */
struct k3_stack_scan {
    unsigned long *stack;
    unsigned long pos;
};

static inline bool k3_stack_begin(struct k3_stack_scan *scan, void *stack,
                                  unsigned long *sp)
{
    unsigned long pos = (unsigned long)sp - (unsigned long)stack;

    if (!stack || !sp || pos <= sizeof(struct thread_info) || pos >= THREAD_SIZE)
        return false;
    scan->stack = stack;
    scan->pos = pos;
    return true;
}

static inline bool k3_stack_next(struct k3_stack_scan *scan, bool *init,
                                 unsigned long *offset)
{
    while (scan->pos < THREAD_SIZE) {
        unsigned long pc = READ_ONCE(scan->stack[scan->pos]);

        scan->pos++;
        if (pc >= (unsigned long)_stext && pc < (unsigned long)_etext) {
            *offset = pc - (unsigned long)_stext;
            *init = false;
            return true;
        }
        if (is_kernel_inittext(pc)) {
            *offset = pc - (unsigned long)_sinittext;
            *init = true;
            return true;
        }
    }
    return false;
}
#endif
