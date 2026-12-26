// SPDX-License-Identifier: GPL-2.0-only
#include <linux/reboot.h>
#include <asm/irqflags.h>
#include <asm/io.h>

/* The supervisor addresses the same synchronous device window as the
 * early UART. Reset transfers execution to physical cell zero. The VM
 * has one stopped state for both halt and power-off. */
#define K3_SYS_RESET ((volatile void *)6010UL)
#define K3_SYS_HALT  ((volatile void *)6011UL)

static void __noreturn k3_machine_control(volatile void *reg)
{
    arch_local_irq_disable();
    k3_iowrite_word(1, reg);
    /* A missing controller must not return to a shut-down kernel. */
    __builtin_trap();
}

void machine_restart(char *cmd)
{
    do_kernel_restart(cmd);
    k3_machine_control(K3_SYS_RESET);
}

void machine_halt(void)
{
    k3_machine_control(K3_SYS_HALT);
}

void machine_power_off(void)
{
    do_kernel_power_off();
    k3_machine_control(K3_SYS_HALT);
}
