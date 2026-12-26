// SPDX-License-Identifier: EUPL-1.2
#include <linux/sched.h>
#include <linux/init.h>
#include <asm/k3_stacktrace.h>

static unsigned long cells[THREAD_SIZE];

static int __init init_scan(void)
{
    return (unsigned long)_sinittext < (unsigned long)_einittext;
}

int main(void)
{
    struct k3_stack_scan scan;
    unsigned long offset;
    unsigned long start = sizeof(struct thread_info) + 1;
    bool init;

    if (!init_scan() || (unsigned long)_stext >= (unsigned long)_etext)
        return 1;
    if (k3_stack_begin(&scan, cells, cells + start - 1) ||
        k3_stack_begin(&scan, cells, cells + THREAD_SIZE) ||
        k3_stack_begin(&scan, cells, (void *)((unsigned long)cells - 1)) ||
        k3_stack_begin(&scan, cells, NULL))
        return 2;
    cells[start] = (unsigned long)_stext;
    cells[start + 1] = (unsigned long)_etext;
    cells[start + 2] = (unsigned long)_sinittext;
    cells[start + 3] = (unsigned long)_einittext;
    cells[start + 4] = (unsigned long)_stext - 1;
    cells[THREAD_SIZE - 1] = (unsigned long)_etext - 1;
    if (!k3_stack_begin(&scan, cells, cells + start) ||
        !k3_stack_next(&scan, &init, &offset) || init || offset)
        return 3;
    if (!k3_stack_next(&scan, &init, &offset) || !init || offset ||
        scan.pos != start + 3)
        return 4;
    if (!k3_stack_next(&scan, &init, &offset) || init ||
        offset != (unsigned long)_etext - (unsigned long)_stext - 1 ||
        scan.pos != THREAD_SIZE || k3_stack_next(&scan, &init, &offset))
        return 5;
    return 42;
}
