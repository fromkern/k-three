// SPDX-License-Identifier: GPL-2.0-only
#include <linux/string.h>
#include <linux/ctype.h>
#include <linux/hex.h>

/* upstream functions */

int main(void)
{
	char line[] = " \tk3\n ";
	char blanks[] = "\r\n\t ";
	char empty[] = "";
	char encoded[5];
	char decoded;
	char *p, *q;

	if (strim(line) != line + 2 || line[2] != 'k' || line[3] != '3' || line[4])
		return -1;
	if (strim(blanks) != blanks || *blanks || strim(empty) != empty)
		return -2;
	for (unsigned int i = 0; i < 256; i++) {
		p = encoded;
		encoded[4] = 0;
		if (!escape_octal(i, &p, encoded + 4) || p != encoded + 4 ||
		    encoded[0] != '\\' || encoded[1] != '0' + i / 64 ||
		    encoded[2] != '0' + (i / 8) % 8 || encoded[3] != '0' + i % 8)
			return -3;
		p = encoded + 1;
		q = &decoded;
		if (!unescape_octal(&p, &q) || decoded != i ||
		    p != encoded + 4 || q != &decoded + 1)
			return -4;
	}
	return 42;
}
