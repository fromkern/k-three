/* SPDX-License-Identifier: GPL-2.0-only */
/* Native replacements for binary PFN/align/add formulas. No host MMU calls.
 * These are standalone port components, not linked into upstream Linux yet.
 */
#include <k3/page.h>

k3_word k3t_pfn_to_addr(k3_word pfn, k3_addr *out) {
    if (out == 0 || pfn < 0 || pfn >= K3_NATIVE_PAGE_COUNT) return 0;
    if (pfn <= K3_NATIVE_HALF_PAGES) {
        *out = pfn << K3_NATIVE_PAGE_TRITS;
    } else {
        *out = (pfn - K3_NATIVE_PAGE_COUNT) << K3_NATIVE_PAGE_TRITS;
    }
    return 1;
}

k3_word k3t_addr_to_pfn(k3_addr address) {
    k3_word quotient = address >> K3_NATIVE_PAGE_TRITS;
    k3_word remainder = address - (quotient << K3_NATIVE_PAGE_TRITS);
    if (remainder < 0) quotient -= 1;
    if (address >= 0) return quotient;
    return K3_NATIVE_PAGE_COUNT + quotient;
}

k3_word k3t_page_offset(k3_addr address) {
    k3_word upper = address >> K3_NATIVE_PAGE_TRITS;
    k3_word remainder = address - (upper << K3_NATIVE_PAGE_TRITS);
    if (remainder < 0) remainder += K3_NATIVE_PAGE_WORDS;
    return remainder;
}

/* All intermediates fit a symmetric native word. The addition is checked in
 * logical address order, not signed register order; crossing the encoding cut
 * is valid, while crossing either end of the architectural namespace is not.
 * Failure preserves *out. */
k3_word k3t_addr_add(k3_addr address, k3_sword delta, k3_addr *out) {
    if (out == 0) return 0;
    if (delta >= 0) {
        if (address < 0) {
            if (delta >= -address) return 0;
            *out = address + delta;
        } else if (delta <= K3_NATIVE_WORD_MAX - address) {
            *out = address + delta;
        } else {
            *out = (address - K3_NATIVE_WORD_MAX) + (delta - K3_NATIVE_WORD_MAX) - 1;
        }
    } else {
        if (address >= 0) {
            if (-delta > address) return 0;
            *out = address + delta;
        } else if (delta >= K3_NATIVE_WORD_MIN - address) {
            *out = address + delta;
        } else {
            *out = (address + K3_NATIVE_WORD_MAX) + (delta + K3_NATIVE_WORD_MAX) + 1;
        }
    }
    return 1;
}

k3_word k3t_page_align(k3_addr address, k3_addr *out) {
    if (out == 0) return 0;
    if (k3t_page_offset(address) == 0) { *out = address; return 1; }
    k3_word pfn = k3t_addr_to_pfn(address) + 1;
    return k3t_pfn_to_addr(pfn, out);
}

k3_word k3t_words_to_pages(k3_word words) {
    if (words < 0) return -1;
    k3_word pages = words >> K3_NATIVE_PAGE_TRITS;
    k3_word remainder = words - (pages << K3_NATIVE_PAGE_TRITS);
    if (remainder > 0) pages += 1;
    return pages;
}

/* Ternary buddy order: a block contains 3^order pages, not 2^order. */
k3_word k3t_get_order(k3_word words) {
    if (words <= 0) return -1;
    k3_word pages = k3t_words_to_pages(words);
    k3_word capacity = 1;
    k3_word order = 0;
    while (capacity < pages) {
        capacity *= 3;
        order += 1;
    }
    return order;
}
