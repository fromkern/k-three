/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_PAGE_H
#define K3_NATIVE_PAGE_H
#include <k3/types.h>
#define K3_NATIVE_PAGE_TRITS 6
#define K3_NATIVE_PAGE_WORDS 729
#define K3_NATIVE_PAGE_COUNT 10460353203
#define K3_NATIVE_HALF_PAGES 5230176601
k3_word k3t_pfn_to_addr(k3_word pfn, k3_addr *out);
k3_word k3t_addr_to_pfn(k3_addr address);
k3_word k3t_page_offset(k3_addr address);
k3_word k3t_addr_add(k3_addr address, k3_sword delta, k3_addr *out);
k3_word k3t_page_align(k3_addr address, k3_addr *out);
k3_word k3t_words_to_pages(k3_word words);
k3_word k3t_get_order(k3_word words);
#endif
