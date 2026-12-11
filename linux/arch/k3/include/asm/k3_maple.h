/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_MAPLE_METADATA_H
#define K3_MAPLE_METADATA_H
#ifndef __K3_NATIVE_T27__
#error Maple metadata requires native T27 storage
#endif
/* Height is a bounded ordinal in a distinct, naturally aligned native word.
 * Boolean flag updates cannot consume its digits. Writers retain the upstream
 * tree lock; volatile accesses publish/read a single complete T27 cell. This
 * does not implement node tagging, RCU or a multi-cell metadata snapshot. */
#include <asm/k3_task_flags.h>
#define K3_MT_ALLOC_RANGE 1U
#define K3_MT_USE_RCU 3U
#define K3_MT_LOCK_IRQ 6561U
#define K3_MT_LOCK_BH 19683U
#define K3_MT_LOCK_MASK 26244U
#define K3_MT_LOCK_EXTERN 26244U
#define K3_MT_ALLOC_WRAPPED 177147U
#define K3_MAPLE_HEIGHT_MAX 31
static inline unsigned int k3_maple_height_read(const unsigned int *height)
{
    return *(const volatile unsigned int *)height;
}
static inline void k3_maple_height_write(unsigned int *height,unsigned int value)
{
    if(value>K3_MAPLE_HEIGHT_MAX) __builtin_trap();
    *(volatile unsigned int *)height=value;
}
#endif
