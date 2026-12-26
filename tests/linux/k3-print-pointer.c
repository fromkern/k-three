// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kernel.h>
#include <linux/sprintf.h>
#include <linux/string.h>
#include <linux/err.h>
#include <linux/cache.h>
#include <linux/notifier.h>
#include <asm/k3_pointer_hash.h>
#include <asm/k3_hash.h>

/* upstream default pointer policy */

static int check(void *ptr, const char *wanted)
{
	struct printf_spec spec = { 0, 0, -1, -1 };
	char buf[12];
	char *end;

	buf[11] = '!';
	end = default_pointer(buf, buf + 11, ptr, spec);
	if (end != buf + 11 || buf[11] != '!')
		return 0;
	for (int i = 0; i < 11; ++i)
		if (buf[i] != wanted[i])
			return 0;
	return 1;
}

int main(void)
{
	void *last = (void *)7625597484986UL;
	unsigned long value = 123;

	if (ptr_to_hashval(last, &value) != -EBUSY || value != 123)
		return 1;
	if (!check(last, "   (ptrval)"))
		return 2;
	if (!check(NULL, "00000000000"))
		return 3;
	/* Never print the private object's address as an errno. */
	if (!check(ERR_PTR(-1), "6ef79077fba"))
		return 4;
	/* Fixed SipHash vector for this formatter test only. */
	for (int i = 0; i < 16; i++)
		ptr_key[i].octets[0] = i;
	filled_random_ptr_key = true;
	if (!check(last, "000e58a3500"))
		return 5;
	no_hash_pointers = true;
	if (!check(last, "6ef79077fba"))
		return 6;
	return 42;
}
