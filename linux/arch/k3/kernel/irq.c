/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * arch/k3/kernel/irq.c
 *
 * Linux interrupt management and dispatch subsystem for K-Three.
 */

#ifdef __K3_NATIVE_T27__
#include <linux/init.h>
#include <linux/irqhandler.h>
#include <linux/hardirq.h>
#include <asm/irq.h>
#include <asm/irq_regs.h>
#include <asm/irqflags.h>

/* Use the opaque interfaces of linux/irq.h and linux/irqdesc.h here.
 * The architecture neither owns nor dereferences generic IRQ descriptors. */
struct irq_chip;
extern struct irq_chip dummy_irq_chip;
extern void handle_simple_irq(struct irq_desc *desc);
extern int irq_set_chip(unsigned int irq, const struct irq_chip *chip);
extern void __irq_set_handler(unsigned int irq, irq_flow_handler_t handle,
                              int is_chained, const char *name);
extern int generic_handle_irq(unsigned int irq);

void __init init_IRQ(void)
{
    if (!arch_irqs_disabled() || k3t_read(15) != 1)
        __builtin_trap();

    /* K3 has a global enable and hardware acknowledgement on entry.
     * Linux's controllerless flow checks descriptor state, runs the
     * registered actions and accounts events. No per-line mask exists. */
    for (unsigned int line = 0; line < K3_NR_IRQS; ++line) {
        if (irq_set_chip(line, &dummy_irq_chip))
            __builtin_trap();
        __irq_set_handler(line, handle_simple_irq, 0, "k3");
    }
    k3_install_irq(do_IRQ);
}

void do_IRQ(struct pt_regs *regs)
{
    int line = k3_irq_active_line();
    if (!regs || !arch_irqs_disabled() || line < 0)
        __builtin_trap();

    /* The trap frame is pinned to this CPU with local IRQs disabled.
     * Access the real per-CPU register slot as one native pointer cell. */
    struct pt_regs **slot = this_cpu_ptr(&__irq_regs);
    struct pt_regs *prev = READ_ONCE(*slot);
    WRITE_ONCE(*slot, regs);
    irq_enter();
    int ret = generic_handle_irq(line);
    irq_exit();
    WRITE_ONCE(*slot, prev);
    if (ret)
        ack_bad_irq(line);
}

#else
#include <stdio.h>
#include <string.h>

#include "vm.h"
#include "arch/k3/include/asm/irq.h"
#include "arch/k3/include/asm/ptrace.h"

typedef int (*irq_handler_t)(int irq, void *dev_id);

struct irq_action {
    irq_handler_t handler;
    void *dev_id;
    const char *name;
    unsigned long count;
    bool active;
};

static struct irq_action s_irq_actions[K3_NR_IRQS];

void init_IRQ(void)
{
    memset(s_irq_actions, 0, sizeof(s_irq_actions));

    /* Pre-register default hardware timer IRQ 0 */
    s_irq_actions[K3_IRQ_TIMER].name = "timer";
    s_irq_actions[K3_IRQ_TIMER].active = true;

    /* Pre-register syscall trap IRQ 1 */
    s_irq_actions[K3_IRQ_SYSCALL].name = "syscall";
    s_irq_actions[K3_IRQ_SYSCALL].active = true;
}

int request_irq(unsigned int irq, irq_handler_t handler, unsigned long flags,
                const char *name, void *dev_id)
{
    (void)flags;
    if (irq >= K3_NR_IRQS || handler == NULL) {
        return -22; /* -EINVAL */
    }

    s_irq_actions[irq].handler = handler;
    s_irq_actions[irq].dev_id = dev_id;
    s_irq_actions[irq].name = name ? name : "unnamed";
    s_irq_actions[irq].active = true;
    return 0;
}

void free_irq(unsigned int irq, void *dev_id)
{
    if (irq < K3_NR_IRQS) {
        if (s_irq_actions[irq].dev_id == dev_id) {
            s_irq_actions[irq].handler = NULL;
            s_irq_actions[irq].dev_id = NULL;
            s_irq_actions[irq].active = false;
        }
    }
}

void do_IRQ(k3_vm *vm, unsigned int irq, struct pt_regs *regs)
{
    (void)vm;
    (void)regs;
    if (irq < K3_NR_IRQS) {
        s_irq_actions[irq].count++;
        if (s_irq_actions[irq].handler != NULL) {
            s_irq_actions[irq].handler((int)irq, s_irq_actions[irq].dev_id);
        }
    }
}

unsigned long k3_get_irq_count(unsigned int irq)
{
    if (irq < K3_NR_IRQS) {
        return s_irq_actions[irq].count;
    }
    return 0;
}

const char *k3_get_irq_name(unsigned int irq)
{
    if (irq < K3_NR_IRQS && s_irq_actions[irq].name != NULL) {
        return s_irq_actions[irq].name;
    }
    return "none";
}
#endif /* __K3_NATIVE_T27__ */
