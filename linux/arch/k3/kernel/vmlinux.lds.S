/* SPDX-License-Identifier: GPL-2.0-only */
/* Native cell addresses. Ternary alignment requires integer division,
 * not a power-of-two mask. Keep the image above the control aperture. */
#include <generated/asm-offsets.h>
#define K3_IMAGE_BASE 1594323
#define K3_ROUND_UP(n) (((. + (n) - 1) / (n)) * (n))

OUTPUT_ARCH(k3)
ENTRY(start)

SECTIONS
{
    . = K3_IMAGE_BASE;
    _stext = .;
    __text_start = .;
    .text : {
        KEEP(*(.head.text))
        *(.text .text.*)
    }
    _etext = .;
    ASSERT(start == _stext, "K3 boot entry must be first")

    . = K3_ROUND_UP(K3_PAGE_WORDS);
    __rodata_start = .;
    .rodata : { *(.rodata .rodata.*) }
    __rodata_end = .;

    . = K3_ROUND_UP(K3_STACK_WORDS);
    __data_start = .;
    .data..init_thread_info : {
        __start_init_stack = .;
        init_stack = .;
        init_thread_union = .;
        KEEP(*(.data..init_thread_info))
        . = K3_STACK_WORDS;
        __end_init_stack = .;
    }
    ASSERT(init_thread_info == init_stack, "K3 initial thread missing or misplaced")
    .data : { *(.data .data.*) }
    __data_end = .;

    . = K3_ROUND_UP(K3_PAGE_WORDS);
    __init_begin = .;
    .init.text : { *(.init.text .init.text.*) }
    .init.rodata : { *(.init.rodata) }
    .init.setup : {
        __setup_start = .;
        KEEP(*(.init.setup))
        __setup_end = .;
    }
    .init.data : {
        *(.init.data .init.data.*)
        __initcall_start = .;
        __initcallrootfs_start = .;
        KEEP(*(.initcallrootfs.init))
        __initcall_end = .;
    }
    . = K3_ROUND_UP(K3_PAGE_WORDS);
    __init_end = .;
    __bss_start = .;
    .bss : { *(.bss .bss.*) *(COMMON) }
    __bss_end = .;
    _end = .;
}
