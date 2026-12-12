/* SPDX-License-Identifier: EUPL-1.2 */
#ifndef K3_HEX_H
#define K3_HEX_H

/* A native C character can exceed 255. Require a decoded octet at this
 * format boundary. A wire u8 caller must explicitly select octets[0]. */
static inline unsigned long k3_hex_octet(unsigned long value)
{
	if (value > 255UL)
		__builtin_trap();
	return value;
}

extern const char hex_asc[];
extern const char hex_asc_upper[];
#define hex_asc_lo(x) hex_asc[k3_hex_octet(x) % 16UL]
#define hex_asc_hi(x) hex_asc[k3_hex_octet(x) / 16UL]
#define hex_asc_upper_lo(x) hex_asc_upper[k3_hex_octet(x) % 16UL]
#define hex_asc_upper_hi(x) hex_asc_upper[k3_hex_octet(x) / 16UL]

static inline char *hex_byte_pack(char *buf, unsigned long octet)
{
	*buf++ = hex_asc_hi(octet);
	*buf++ = hex_asc_lo(octet);
	return buf;
}

static inline char *hex_byte_pack_upper(char *buf, unsigned long octet)
{
	*buf++ = hex_asc_upper_hi(octet);
	*buf++ = hex_asc_upper_lo(octet);
	return buf;
}
#endif
