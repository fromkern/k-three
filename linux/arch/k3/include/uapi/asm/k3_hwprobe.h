/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef _UAPI_ASM_K3_HWPROBE_H
#define _UAPI_ASM_K3_HWPROBE_H

/* TRAP #0 with r1 = output pointer and r2 = record size in T27 cells.
 * This describes the Linux target CPU and kernel, never the VM host. */
#define __NR_k3_hwprobe 205
#define K3_HWPROBE_V1_CELLS 38

#ifndef __ASSEMBLY__
struct k3_hwprobe_v1 {
    char model[32];
    unsigned int online_cpus;
    unsigned int word_trits;
    unsigned int registers;
    unsigned int page_cells;
    unsigned int ticks_per_second;
    unsigned long instructions_per_tick;
};
#endif

#endif
