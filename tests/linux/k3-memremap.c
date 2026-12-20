// SPDX-License-Identifier: GPL-2.0-only
#include <linux/limits.h>
#include <linux/io.h>

/* upstream mapping policy */

int main(void)
{
	unsigned long flags;
	for (flags = 0; flags < 243; ++flags) {
		bool valid = flags % 3 == 1 && flags / 3 % 3 < 2 &&
			     flags / 9 % 3 < 2 && flags / 27 == 0;
		if (k3_memremap_supported(ULONG_MAX, 1, flags) != valid)
			return -1;
	}
	if (k3_memremap_supported(0, 0, MEMREMAP_WB) ||
	    k3_memremap_supported(ULONG_MAX, 2, MEMREMAP_WB) ||
	    !k3_memremap_supported(ULONG_MAX - 728, 729, MEMREMAP_WB) ||
	    k3_memremap_supported(0, 1, MEMREMAP_WB + 243))
		return -2;
	return 42;
}
