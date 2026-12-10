/* SPDX-License-Identifier: GPL-2.0-only */
/* Native adaptations of bitmap/find-next-zero/zero-area purposes. This uses
 * balanced trits, not BITS_PER_LONG or binary mask operations. Callers provide
 * ceil(cells/27) mapped words and serialize shared updates (not SMP atomics).
 */
#include <k3/bitmap.h>

k3_word k3t_trit_get(k3_word word, k3_word slot, k3_word *out) {
    if (out == 0 || slot < 0 || slot >= 27) return 0;
    k3_word value = word >> slot;
    /* Native SHR rounds away discarded low trits. The remainder is already
     * balanced, so no general integer division or binary mask is required. */
    *out = value - (value >> 1) * 3;
    return 1;
}

k3_word k3t_trit_put(k3_word *word, k3_word slot, k3_word state) {
    if (word == 0 || slot < 0 || slot >= 27 || state < -1 || state > 1) return 0;
    k3_word old = 0;
    k3t_trit_get(*word, slot, &old);
    k3_word place = 1 << slot;
    /* Remove then insert: (state-old)*place could overflow even when the
     * resulting word is valid, notably when flipping the highest trit. */
    k3_word value = *word - old * place;
    value += state * place;
    *word = value;
    return 1;
}

k3_word k3t_map_get(k3_word *map, k3_word cells, k3_word index, k3_word *out) {
    if (map == 0 || out == 0 || cells < 0 || index < 0 || index >= cells) return 0;
    k3_word word=index >> 3;
    k3_word slot=index-word*27;
    if (slot < 0) { word--; slot+=27; }
    return k3t_trit_get(map[word], slot, out);
}

k3_word k3t_map_set(k3_word *map, k3_word cells, k3_word index, k3_word state) {
    if (map == 0 || cells < 0 || index < 0 || index >= cells || state < -1 || state > 1) return 0;
    k3_word word=index >> 3;
    k3_word slot=index-word*27;
    if (slot < 0) { word--; slot+=27; }
    return k3t_trit_put(&map[word], slot, state);
}

k3_word k3t_map_range(k3_word *map, k3_word cells, k3_word start, k3_word count, k3_word state) {
    if (cells < 0 || start < 0 || count < 0 || start > cells || count > cells-start || state < -1 || state > 1) return 0;
    if (count == 0) return 1;
    if (map == 0) return 0;
    k3_word i;
    for (i=0; i<count; i++) k3t_map_set(map,cells,start+i,state);
    return 1;
}

k3_word k3t_map_count(k3_word *map, k3_word cells, k3_word state) {
    if (cells < 0 || state < -1 || state > 1) return -1;
    if (cells == 0) return 0;
    if (map == 0) return -1;
    k3_word count=0;
    k3_word word_index=0;
    k3_word slot=0;
    k3_word word=map[0];
    k3_word i;
    for (i=0; i<cells; i++) {
        k3_word upper=word >> 1;
        k3_word value=word-upper*3;
        if (value == state) count++;
        word=upper;
        slot++;
        if (slot == 27 && i+1<cells) {
            slot=0; word_index++; word=map[word_index];
        }
    }
    return count;
}

k3_word k3t_map_find_next_zero(k3_word *map, k3_word cells, k3_word start) {
    if (cells < 0 || start < 0) return -1;
    if (start >= cells) return cells;
    if (map == 0) return -1;
    k3_word word_index=start >> 3;
    k3_word slot=start-word_index*27;
    if (slot < 0) { word_index--; slot+=27; }
    k3_word word=map[word_index] >> slot;
    k3_word i;
    for (i=start; i<cells; i++) {
        k3_word upper=word >> 1;
        k3_word value=word-upper*3;
        if (value == 0) return i;
        word=upper;
        slot++;
        if (slot == 27 && i+1<cells) {
            slot=0; word_index++; word=map[word_index];
        }
    }
    return cells;
}

k3_word k3t_map_find_zero_area(k3_word *map, k3_word cells, k3_word start, k3_word count, k3_word alignment) {
    if (cells < 0 || start < 0 || count < 0 || alignment <= 0) return -1;
    if (start > cells || count > cells) return cells;
    if (count > 0 && map == 0) return -1;
    k3_word candidate=start;
    while (candidate <= cells) {
        k3_word remainder=candidate % alignment;
        if (remainder != 0) {
            k3_word gap=alignment-remainder;
            if (gap > cells-candidate) return cells;
            candidate += gap;
        }
        if (count > cells-candidate) return cells;
        k3_word i=0;
        while (i<count) {
            k3_word state=0;
            k3t_map_get(map,cells,candidate+i,&state);
            if (state != 0) break;
            i++;
        }
        if (i == count) return candidate;
        candidate += i+1;
    }
    return cells;
}
