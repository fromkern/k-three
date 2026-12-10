/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_BITMAP_H
#define K3_NATIVE_BITMAP_H
#include <k3/types.h>
#define K3_NATIVE_TRITS_PER_MAP_WORD 27
/* Three cell states: 0 free, +1 allocated, -1 reserved/unavailable. */
k3_word k3t_trit_get(k3_word word, k3_word slot, k3_word *out);
k3_word k3t_trit_put(k3_word *word, k3_word slot, k3_word state);
k3_word k3t_map_get(k3_word *map, k3_word cells, k3_word index, k3_word *out);
k3_word k3t_map_set(k3_word *map, k3_word cells, k3_word index, k3_word state);
k3_word k3t_map_range(k3_word *map, k3_word cells, k3_word start, k3_word count, k3_word state);
k3_word k3t_map_count(k3_word *map, k3_word cells, k3_word state);
k3_word k3t_map_find_next_zero(k3_word *map, k3_word cells, k3_word start);
k3_word k3t_map_find_zero_area(k3_word *map, k3_word cells, k3_word start, k3_word count, k3_word alignment);
#endif
