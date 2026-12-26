// SPDX-License-Identifier: GPL-2.0-only
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/minmax.h>
#include <linux/seq_buf.h>
#include "../../../lib/k3_dump.h"

/* upstream hex and sequence buffer functions */

static const unsigned long source[] = { 0xbe, 0x32, 0xdb, 0x7b, 0x0a, 0x18, 0x93, 0xb2 };
static const unsigned long wide[] = { ULONG_MAX, 0x41, 256 };
static char line[K3_DUMP_LINE];

static int prefix(const char *expected, unsigned int len)
{
	for (unsigned int i = 0; i < len; i++)
		if (line[i] != expected[i])
			return 0;
	return line[len] == 0;
}

int main(void)
{
	struct seq_buf seq;
	u8 octets[3];
	int n;

	for (int ch = 0; ch <= 255; ch++) {
		int digit = -1;

		if (ch >= '0' && ch <= '9')
			digit = ch - '0';
		else if (ch >= 'a' && ch <= 'f')
			digit = ch - 'a' + 10;
		else if (ch >= 'A' && ch <= 'F')
			digit = ch - 'A' + 10;
		if (hex_to_bin(ch) != digit)
			return 1;
	}
	if (hex_to_bin(19682) != -1 || hex_to_bin(256 + 'f') != -1)
		return 2;
	if (hex2bin(octets, "cA00Ff", 3) || octets[0].octets[0] != 202 ||
	    octets[1].octets[0] || octets[2].octets[0] != 255)
		return 3;
	if (bin2hex(line, octets, 3) != line + 6 || !prefix("ca00ff", 6))
		return 4;
	if (hex2bin(octets, "1G", 1) != -EINVAL || hex2bin(octets, "g2", 1) != -EINVAL)
		return 5;
	n = hex_dump_to_buffer(source, 8, 16, 8, line, sizeof(line), false);
	if (n != 16 || !prefix("b293180a7bdb32be", 16))
		return 6;
	n = hex_dump_to_buffer(source, 8, 16, 4, line, sizeof(line), true);
	if (n != 45 || line[36] != ' ' || line[37] != '.' || line[38] != '2' ||
	    line[40] != '{' || line[44] != '.' || line[45])
		return 7;
	n = hex_dump_to_buffer(source, 3, 16, 2, line, sizeof(line), false);
	if (n != 8 || !prefix("be 32 db", 8))
		return 8;
	for (int cap = 0; cap <= 11; cap++) {
		line[cap] = '#';
		n = hex_dump_to_buffer(source, 4, 16, 2, line, cap, false);
		if (n != 9 || line[cap] != '#' ||
		    (cap && !prefix("32be 7bdb", cap > 9 ? 9 : cap - 1)))
			return 9;
	}
	n = hex_dump_to_buffer(wide, 3, 16, 1, line, sizeof(line), false);
	if (n != 35 || !prefix("6ef79077fba 00000000041 00000000100", 35))
		return 10;
	n = hex_dump_to_buffer(wide, 3, 16, 1, line, 6, true);
	if (n != 196 || !prefix("6ef79", 5))
		return 11;
	seq_buf_init(&seq, line, 10);
	seq.len = 6;
	if (!seq_buf_can_fit(&seq, 4) || seq_buf_can_fit(&seq, 5) ||
	    seq_buf_can_fit(&seq, ULONG_MAX))
		return 12;
	seq_buf_set_overflow(&seq);
	if (!seq_buf_has_overflowed(&seq) || seq_buf_can_fit(&seq, 0))
		return 13;
	return 42;
}
