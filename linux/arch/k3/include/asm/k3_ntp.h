/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef K3_NATIVE_NTP_H
#define K3_NATIVE_NTP_H

#include <asm/k3_math54.h>

/* The native timex modes and status fields have 16 Boolean positions. */
static inline bool k3_ntp_valid_flags(unsigned long value)
{
	unsigned int i;

	for (i = 0; i < 16; i++) {
		if (value % 3UL == 2)
			return false;
		value /= 3UL;
	}
	return value == 0;
}

/* Linux adjtimex expresses frequency in 1/65536 ppm. Convert at that
 * interface only. Internally an NTP nanosecond is scaled by 3^32.
 */
static inline bool k3_ntp_import_frequency(const __k3_s54 *ppm, __k3_s54 *freq)
{
	__k3_u54 mag, scaled;
	__k3_u54 scale = { 0, 243000 }, units = { 65536, 0 };
	int negative = k3_s54_magnitude(ppm, &mag);

	if (!k3_u54_muldiv(&mag, &scale, &units, &scaled) ||
	    scaled.high > LONG_MAX || (scaled.high == LONG_MAX && scaled.low > LONG_MAX))
		return false;
	k3_s54_from_magnitude(&scaled, negative, freq);
	return true;
}
#endif
