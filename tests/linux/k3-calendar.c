// SPDX-License-Identifier: GPL-2.0-only
#include <linux/time.h>
#include <asm/k3_wire.h>

/* upstream functions */

int main(void)
{
	s32 wire = { 0 };
	long value = 0;
	time64_t t = mktime64(1970, 1, 1, 0, 0, 0);

	if (t.high || t.low)
		return -1;
	t = mktime64(1969, 12, 31, 23, 59, 59);
	if (t.high || t.low != -1)
		return -2;
	t = mktime64(1900, 3, 1, 0, 0, 0);
	if (t.high || t.low != -2203891200L)
		return -3;
	t = mktime64(2000, 2, 29, 0, 0, 0);
	if (t.high || t.low != 951782400)
		return -4;
	t = mktime64(2400, 2, 28, 24, 0, 0);
	if (t.high || t.low != 13574563200L)
		return -5;
	t = mktime64(7625597484986UL, 3, 1, 0, 0, 0);
	if (t.high != 31556952 || t.low != -62193601224L)
		return -6;
	if (!k3_old_time_write(-2147483648L, &wire) ||
	    wire.octets[0] || wire.octets[3] != 128 ||
	    !k3_old_time_read(&wire, &value) || value != -2147483648L)
		return -7;
	if (!k3_old_time_write(2147483647L, &wire) ||
	    !k3_old_time_read(&wire, &value) || value != 2147483647L)
		return -8;
	if (k3_old_time_write(-2147483649L, &wire) ||
	    k3_old_time_write(2147483648L, &wire) || wire.octets[3] != 127)
		return -9;
	wire.octets[1] = 256;
	if (k3_old_time_read(&wire, &value) || value != 2147483647L)
		return -10;
	return 42;
}
