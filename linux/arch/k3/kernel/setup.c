/*
 * arch/k3/kernel/setup.c
 *
 * Architecture initialization, hardware discovery and kernel boot sequence.
 */

#ifdef __K3_NATIVE_T27__
#include <linux/init.h>
#include <linux/console.h>
#include <linux/mm.h>
#include <linux/memblock.h>
#include <linux/poison.h>
#include <asm/irqflags.h>
#include <asm/sections.h>
#include <asm/k3_nofault.h>
#include <asm/setup.h>
#include <asm/k3_boot_uart.h>

/* The legacy console remains registered beyond init memory reclamation.
 * Keep its descriptor and write callback outside the init sections.
 */
static struct console k3_boot_console;
static __initdata char k3_command_line[COMMAND_LINE_SIZE];

/* The supervisor loader maps the linked payload, including BSS. Replace
 * its permissive loader mappings before admitting any pages to Linux.
 * Flags 1/2/4 are R/W/X in the reference control protocol. A partial
 * final init text page can also contain mutable init data. */
static void __init k3_protect_image(unsigned long addr)
{
    unsigned long next = addr + PAGE_SIZE;
    int flags = 3;
    int physical;

    if (addr < (unsigned long)_etext)
        flags = 5;
    else if (addr >= (unsigned long)__start_rodata &&
             next <= (unsigned long)__end_rodata)
        flags = 1;
    else if (addr < (unsigned long)_einittext &&
             next > (unsigned long)_sinittext)
        flags = addr >= (unsigned long)_sinittext &&
                next <= (unsigned long)_einittext ? 5 : 7;
    if (!k3t_translate(0, addr, flags, &physical) ||
        (unsigned long)physical != addr || !k3t_command(3))
        panic("K3: invalid supervisor image mapping at %lu", addr);
}

static void __init k3_boot_memory(void)
{
    unsigned long base = (unsigned long)_stext;
    unsigned long image = PAGE_ALIGN((unsigned long)__bss_stop);
    unsigned long words = CONFIG_K3_RAM_WORDS;
    unsigned long end = base + words;
    unsigned long zone_end[MAX_NR_ZONES] = { 0 };
    unsigned long addr;
    int physical;

    /* The VM boot profile has no firmware RAM map. Keep the complete
     * aperture above low MMIO and below the temporary user-copy alias.
     * Neither gap is part of Linux PFN space. */
    if (base % PAGE_SIZE || words % PAGE_SIZE || image <= base ||
        base < K3_NATIVE_CONTROL_BASE + PAGE_SIZE || end <= image ||
        end > K3_NATIVE_UACCESS_WINDOW || k3t_read(21) || k3t_read(17))
        panic("K3: invalid supervisor RAM geometry or entry state");

    for (addr = base; addr < image; addr += PAGE_SIZE)
        k3_protect_image(addr);
    for (; addr < end; addr += PAGE_SIZE) {
        /* MAP alone doesn't allocate a frame. Touch one RAM cell through
         * the guarded store while the early exception vector is active. */
        if (!k3t_map(0, addr, addr, 3) ||
            !k3t_translate(0, addr, 3, &physical) ||
            (unsigned long)physical != addr ||
            k3_guarded_store((void *)addr, 0))
            panic("K3: cannot provision supervisor RAM at %lu", addr);
    }

    pr_info("K3 RAM: %lu T27 cells, %lu pages, VM backing %lu/%lu host bytes\n",
            words, words / PAGE_SIZE, (unsigned long)k3t_read(23),
            (unsigned long)k3t_read(20));
    if (memblock_add(base, words) ||
        memblock_reserve_kern(base, image - base))
        panic("K3: cannot register or reserve boot RAM");
    memblock_set_current_limit(end);
    min_low_pfn = PHYS_PFN(base);
    max_low_pfn = PHYS_PFN(end);
    max_pfn = max_low_pfn;
    high_memory = __va(end);
    setup_initial_init_mm(_stext, _etext, _edata, __bss_stop);
    zone_end[ZONE_NORMAL] = max_low_pfn;
    free_area_init(zone_end);
    if (max_mapnr != max_low_pfn - min_low_pfn ||
        !pfn_valid(min_low_pfn) || !pfn_valid(max_low_pfn - 1) ||
        pfn_valid(min_low_pfn - 1) || pfn_valid(max_low_pfn))
        panic("K3: invalid FLATMEM PFN range");
}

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

    k3_boot_memory();
}

/* Run from permanent text after the last async initcall. The direct map
 * has no writable alias for RX init text. Drop execute permission before
 * Linux poisons the pages and publishes them to the buddy allocator. */
void free_initmem(void)
{
    unsigned long begin = (unsigned long)__init_begin;
    unsigned long end = (unsigned long)__init_end;
    unsigned long addr;

    if (begin < (unsigned long)_edata || end > (unsigned long)__bss_start ||
        begin > end || begin % PAGE_SIZE || end % PAGE_SIZE)
        panic("K3: invalid init memory bounds");

    for (addr = begin; addr < end; addr += PAGE_SIZE) {
        int physical;
        /* The supervisor's ASID, VA and flags staging registers are shared
         * with IRQ handlers. Validate identity before and after PROTECT. */
        unsigned long flags = arch_local_irq_save();
        int ok = k3t_translate(0, addr, 1, &physical) &&
                 (unsigned long)physical == addr &&
                 k3t_write(4, 3) == 0 && k3t_command(3) &&
                 k3t_translate(0, addr, 3, &physical) &&
                 (unsigned long)physical == addr;
        arch_local_irq_restore(flags);
        if (!ok)
            panic("K3: cannot reclaim init page at %lu", addr);
    }
    if (free_initmem_default(POISON_FREE_INITMEM) != (end - begin) / PAGE_SIZE)
        panic("K3: incomplete init memory release");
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
