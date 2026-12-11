/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_ALLOC_MATH_H
#define K3_NATIVE_ALLOC_MATH_H
#include <asm/bitops.h>
/* Single-node NORMAL=0/MOVABLE=1 profile. These are native logical flags,
 * not binary gfp_t masks or a packed 16-entry binary lookup table. */
int k3_gfp_zone(unsigned long flags);
int k3_gfp_migrate(unsigned long flags,int mobility_disabled);
_Bool k3_gfp_flag(unsigned long flags,int index);
int k3_page_zone_get(unsigned long flags,int position);
void k3_page_zone_set(volatile unsigned long *flags,int zone,int position);
#endif
