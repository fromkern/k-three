// SPDX-License-Identifier: GPL-2.0-only
#include <linux/uuid.h>
#include <linux/errno.h>
#include <linux/ctype.h>
#include <linux/hex.h>

/* upstream UUID parser and version fields */

int main(void)
{
	const char *text = "00112233-4455-6677-8899-aAbBcCdDeEfF";
	uuid_t uuid = UUID_INIT(0x00112233, 0x4455, 0x6677, 136,153,170,187,204,221,238,255);
	guid_t guid = GUID_INIT(0x00112233, 0x4455, 0x6677, 136,153,170,187,204,221,238,255);
	uuid_t parsed;
	guid_t reversed;
	unsigned char bytes[16] = {};

	if (uuid_parse(text, &parsed) || guid_parse(text, &reversed))
		return 1;
	for (unsigned int i = 0; i < 16; ++i) {
		if (parsed.b[i].octets[0] != i * 17 ||
		    parsed.b[i].octets[0] != uuid.b[i].octets[0] ||
		    reversed.b[i].octets[0] != guid.b[i].octets[0])
			return 2;
	}
	if (guid.b[0].octets[0] != 51 || guid.b[7].octets[0] != 102 ||
	    uuid_parse("00112233-4455-6677-8899-aAbBcCdDeEfG", &parsed) != -EINVAL ||
	    uuid_is_valid("00112233+4455-6677-8899-aAbBcCdDeEfF"))
		return 3;
	for (unsigned int i = 0; i < 256; ++i) {
		bytes[6] = bytes[8] = i;
		k3_uuid_version4(bytes, 6);
		if (bytes[6] != 64 + i % 16 || bytes[8] != 128 + i % 64)
			return 4;
		bytes[7] = bytes[8] = i;
		k3_uuid_version4(bytes, 7);
		if (bytes[7] != 64 + i % 16 || bytes[8] != 128 + i % 64)
			return 5;
	}
	return 42;
}
