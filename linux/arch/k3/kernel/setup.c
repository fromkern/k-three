/*
 * arch/k3/kernel/setup.c
 *
 * Architecture initialization, hardware discovery and kernel boot sequence.
 */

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
