// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kernel.h>
#include <linux/ctype.h>
#include <linux/sprintf.h>
#include <linux/string.h>
#include <linux/err.h>
#include <linux/uuid.h>
#include <linux/ioport.h>
#include <linux/socket.h>
#include <uapi/linux/in.h>
#include <uapi/linux/in6.h>
#include "../../../lib/k3_dump.h"

/* upstream extended pointer codecs */

static char line[96];
static u8 ip[16];
static struct sockaddr_in6 sa;
static struct resource res;
static unsigned long map[2];
static unsigned long words[] = { ULONG_MAX, 0x19 };
static u32 code = { { 'Y', 'U', 'Y', 'V' } };
static u64 features = { { 0x34, 0x12, 0, 0, 0, 0, 0, 0x80 } };

static int matches(char *p, const char *expected)
{
	int n = 0;

	while (expected[n]) {
		if (line[n] != expected[n])
			return 0;
		n++;
	}
	return p == line + n;
}

int main(void);
int main(void)
{
	struct printf_spec spec = { 0, 0, -1, -1 };
	char *end = line + sizeof(line);
	char *p;

	ip[10].octets[0] = 255;
	ip[11].octets[0] = 255;
	ip[12].octets[0] = 192;
	ip[14].octets[0] = 2;
	ip[15].octets[0] = 9;
	p = ip_addr_string(line, end, ip, spec, "I6c");
	if (!matches(p, "::ffff:192.0.2.9"))
		return 1;
	p = ip_addr_string(line, end, ip + 12, spec, "i4l");
	if (!matches(p, "009.002.000.192"))
		return 2;
	sa.sin6_family = AF_INET6;
	sa.sin6_addr.s6_addr[15].octets[0] = 1;
	sa.sin6_port.octets[0] = 1;
	sa.sin6_port.octets[1] = 187;
	sa.sin6_flowinfo.octets[0] = 0xf0;
	sa.sin6_flowinfo.octets[3] = 29;
	sa.sin6_scope_id.octets[1] = 1;
	p = ip_addr_string(line, end, &sa, spec, "IScpfs");
	if (!matches(p, "[::1]:443/29%256"))
		return 3;
	p = mac_address_string(line, end, ip + 10, spec, "MR");
	if (!matches(p, "09:02:00:c0:ff:ff"))
		return 4;
	p = uuid_string(line, end, ip, spec, "UB");
	if (!matches(p, "00000000-0000-0000-0000-FFFFC0000209"))
		return 5;
	p = netdev_bits(line, end, &features, spec, "NF");
	if (!matches(p, "0x8000000000001234"))
		return 6;
	p = fourcc_string(line, end, &code, spec, "4cc");
	if (!matches(p, "YUYV little-endian (0x56595559)"))
		return 7;
	p = fourcc_string(line, end, &code, spec, "4cb");
	if (!matches(p, "YUYV (0x59555956)"))
		return 8;
	p = address_val(line, end, words, spec, "ap");
	if (!matches(p, "0x6ef79077fba"))
		return 9;
	spec.field_width = 2;
	p = hex_string(line, end, (u8 *)words, spec, "hC");
	if (!matches(p, "6ef79077fba:00000000019"))
		return 10;
	line[5] = '!';
	p = hex_string(line, line + 5, (u8 *)words, spec, "hC");
	if (p != line + 23 || line[5] != '!')
		return 11;
	map[0] = 1UL << 26;
	map[1] = 1UL | (1UL << 4) | (1UL << 5);
	spec.field_width = 33;
	p = bitmap_string(line, end, map, spec, "b");
	if (!matches(p, "1,8c000000"))
		return 12;
	p = bitmap_list_string(line, end, map, spec, "bl");
	if (!matches(p, "26-27,31-32"))
		return 13;
	spec.field_width = -1;
	res.end = ULONG_MAX;
	res.flags = k3_resource_low(IORESOURCE_MEM);
	k3_resource_set(&res.flags, IORESOURCE_UNSET);
	k3_resource_set(&res.flags, IORESOURCE_DISABLED);
	p = resource_string(line, end, &res, spec, "R");
	if (!matches(p, "[mem size 0x6ef79077fbb disabled]"))
		return 14;
	p = resource_string(line, end, &res, spec, "r");
	if (!matches(p, "[mem 0x00000000-0x6ef79077fba flags 0x30000200]"))
		return 15;
	ip[2].octets[0] = 256;
	p = ip_addr_string(line, end, ip, spec, "I4");
	if (!matches(p, "(einval)"))
		return 16;
	sa.sin6_scope_id.octets[1] = 1024;
	p = ip_addr_string(line, end, &sa, spec, "IScs");
	if (!matches(p, "(einval)"))
		return 17;
	code.octets[3] += 128;
	p = fourcc_string(line, end, &code, spec, "4cc");
	if (!matches(p, "YUYV big-endian (0xd6595559)"))
		return 18;
	return 42;
}
