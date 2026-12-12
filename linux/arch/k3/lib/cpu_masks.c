/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/threads.h>
#include <linux/bitops.h>

/* Row zero supplies leading zero words for the sliding cpumask view.
 * Every subsequent row starts with one positive trit. */
#define ROW(n) [1 + (n)][0] = (1UL << (n))
#define THREE(n) ROW(n), ROW((n) + 1), ROW((n) + 2)
const unsigned long cpu_bit_bitmap[K3_FLAGS_PER_WORD + 1][BITS_TO_LONGS(NR_CPUS)] = {
    THREE(0), THREE(3), THREE(6), THREE(9), THREE(12),
    THREE(15), THREE(18), THREE(21), THREE(24)
};
