// SPDX-License-Identifier: GPL-2.0-only
#include <linux/fs.h>
#include <linux/poll.h>
#include <linux/rw_hint.h>
#include <asm/siginfo.h>
#include <asm/k3_open.h>

/* upstream fcntl helpers */

/* Independent wire values for all subsets of the four mutable flags. */
static const unsigned int selection[] = {
	0, 1024, 2048, 3072,
	16384, 17408, 18432, 19456,
	262144, 263168, 264192, 265216,
	278528, 279552, 280576, 281600,
};

int main(void)
{
	static const long bands[] = { 65, 772, 1089, 8, 130, 24 };
	unsigned long preserve = O_RDWR + O_LARGEFILE + O_DSYNC + __FMODE_EXEC;
	unsigned long hint;
	u64 field;

	/* Include both possible outcomes from the earlier fasync callback.
	 * Neither the requested FASYNC nor unrelated selectors may win. */
	for (int i = 0; i < 32; i++) {
		unsigned long keep = preserve + (i / 16) * FASYNC;
		unsigned long old = keep + selection[i % 16];
		for (int j = 0; j < 16; j++) {
			unsigned long arg = O_WRONLY + O_CLOEXEC + 4294967296UL + selection[j];
			if (i < 16)
				arg += FASYNC;
			if (k3_setfl_merge(old, arg) != keep + selection[j])
				return 1;
		}
	}
	for (int i = 0; i < NSIGPOLL; i++)
		if (k3_sigio_band(band_table[i]) != bands[i])
			return 2;
	for (int i = 0; i < 7; i++) {
		field = k3_open_put(i);
		if (!k3_open_get(&field, &hint) || hint != i ||
		    rw_hint_valid(hint) != (i < 6))
			return 3;
	}
	field.octets[4] = 1;
	if (k3_open_get(&field, &hint))
		return 4;
	field.octets[4] = 0;
	field.octets[0] = 256;
	if (k3_open_get(&field, &hint))
		return 5;
	return 42;
}
