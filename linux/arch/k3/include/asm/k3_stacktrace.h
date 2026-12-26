/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_STACKTRACE_H
#define K3_STACKTRACE_H

#include <asm/sections.h>
#include <asm/thread_info.h>

/* r3 points to the saved r3/r6 pair on an ordinary K3CC call. A caller
 * supplying an explicit SP can also be in assembly or a trap frame.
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

static inline bool k3_text_offset(unsigned long pc, bool *init, unsigned long *offset)
{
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
    return false;
}

/* Use the same increasing stack-relative frame offsets as __get_wchan.
 * Reject truncated, overlapping and cyclic records before following r3. */
static inline bool k3_frame_next(struct k3_stack_scan *scan, bool *init,
                                 unsigned long *offset)
{
    unsigned long slot = scan->pos;
    unsigned long next;

    if (slot > THREAD_SIZE - 2)
        return false;
    next = READ_ONCE(scan->stack[slot]) - (unsigned long)scan->stack;
    if (next < slot + 2 || next > THREAD_SIZE)
        return false;
    scan->pos = next;
    return k3_text_offset(READ_ONCE(scan->stack[slot + 1]), init, offset);
}

static inline bool k3_stack_next(struct k3_stack_scan *scan, bool *init,
                                 unsigned long *offset)
{
    while (scan->pos < THREAD_SIZE) {
        unsigned long pc = READ_ONCE(scan->stack[scan->pos]);

        scan->pos++;
        if (k3_text_offset(pc, init, offset))
            return true;
    }
    return false;
}
#endif
