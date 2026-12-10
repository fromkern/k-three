/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_BUDDY_H
#define K3_NATIVE_BUDDY_H
#include <k3/page.h>
#include <k3/bitmap.h>
#define K3_NATIVE_BUDDY_MAX_ORDER 5
#define K3_NATIVE_BUDDY_NODES 364
#define K3_NATIVE_BUDDY_MAP_WORDS 14
k3_word k3t_buddy_init(k3_word base_pfn, k3_word order);
k3_word k3t_buddy_alloc(k3_word order, k3_word *out_pfn);
k3_word k3t_buddy_free(k3_word pfn, k3_word order);
k3_word k3t_buddy_free_pages();
k3_word k3t_buddy_largest_order();
k3_word k3t_buddy_validate();
#endif
