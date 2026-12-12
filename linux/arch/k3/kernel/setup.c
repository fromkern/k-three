/*
 * arch/k3/kernel/setup.c
 *
 * Architecture initialization, hardware discovery and kernel boot sequence.
 */

#ifdef __K3_NATIVE_T27__
#include <linux/init.h>
#include <linux/console.h>
#include <asm/setup.h>
#include <asm/k3_boot_uart.h>

/* The legacy console remains registered beyond init memory reclamation.
 * Keep its descriptor and write callback outside the init sections.
 */
static struct console k3_boot_console;
static __initdata char k3_command_line[COMMAND_LINE_SIZE];

void __init setup_arch(char **cmdline_p)
{
    /* Linux parses a mutable copy. Keep the original boot string intact. */
    unsigned int i = 0;
    while (i + 1 < COMMAND_LINE_SIZE && boot_command_line[i]) {
        k3_command_line[i] = boot_command_line[i];
        i++;
    }
    k3_command_line[i] = 0;
    *cmdline_p = k3_command_line;

    k3_boot_console.name[0] = 'k';
    k3_boot_console.name[1] = '3';
    k3_boot_console.write = k3_boot_write;
    k3_boot_console.flags = CON_BOOT | CON_PRINTBUFFER | CON_ENABLED;
    register_console(&k3_boot_console);

    /* Memory discovery and reservation still need a native boot handoff. */
}

#else
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

#include "vm.h"
#include "arch/k3/include/asm/page.h"
#include "arch/k3/include/asm/processor.h"
#include "arch/k3/include/asm/irq.h"

void k3_kernel_banner(void)
{
    printf("K-THREE preliminary Linux architecture host simulator\n");
    printf("27-trit words, 9-trit trytes; base memory: %d words (%d pages)\n",
           K3_VM_MEMORY_WORDS, K3_TOTAL_PAGES);
    printf("No upstream kernel boot, calibrated performance or mounted root filesystem is demonstrated.\n");
    fflush(stdout);
}

void k3_setup_arch(k3_vm *vm, uint64_t trap_vector_addr)
{
    k3_vm_set_trap_vector(vm, (int64_t)trap_vector_addr);
    k3_vm_set_mode(vm, K3_MODE_KERNEL);
}

#endif /* __K3_NATIVE_T27__ */
