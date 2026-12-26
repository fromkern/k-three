// SPDX-License-Identifier: GPL-2.0
#include <linux/sched.h>
#include <linux/fs.h>
#include <asm/k3_file_caps.h>

/* upstream capability header checks */

static struct vfs_ns_cap_data record;
static struct cpu_vfs_cap_data decoded;

int main(void)
{
	struct vfs_cap_data *caps = (struct vfs_cap_data *)&record;
	unsigned long next = 0;

	if (XATTR_CAPS_SZ_1 != 12 || XATTR_CAPS_SZ_2 != 20 || XATTR_CAPS_SZ_3 != 24)
		return 1;
	record.magic_etc = k3_cap_write(33554433UL);
	if (record.magic_etc.octets[0] != 1 || record.magic_etc.octets[3] != 2 ||
	    !is_v2header(20, caps) || is_v2header(24, caps) || is_v3header(24, caps))
		return 2;
	record.magic_etc = k3_cap_write(50331648UL);
	record.rootid = k3_cap_write(4294967295UL);
	if (!is_v3header(24, caps) || k3_cap_read(record.rootid) != 4294967295UL)
		return 3;
	record.rootid.octets[3] = 256;
	if (is_v3header(24, caps) || k3_cap_record(caps, 19))
		return 4;
	record.data[0].permitted = k3_cap_write(2147483649UL);
	record.data[1].permitted = k3_cap_write(256);
	record.data[1].inheritable = k3_cap_write(1);
	if (!k3_file_cap_sets(&decoded, caps, false) ||
	    !cap_raised(decoded.permitted, 0) || !cap_raised(decoded.permitted, 31) ||
	    !cap_raised(decoded.permitted, 40) || !cap_raised(decoded.inheritable, 32) ||
	    cap_raised(decoded.inheritable, 31))
		return 5;
	record.magic_etc = k3_cap_write(16777216UL);
	record.data[1].permitted.octets[2] = 256;
	if (!k3_cap_record(caps, 12) || !k3_file_cap_sets(&decoded, caps, true) ||
	    cap_raised(decoded.permitted, 40) || !cap_raised(decoded.permitted, 31) ||
	    cap_raised(decoded.inheritable, 32) || k3_file_cap_sets(&decoded, caps, false))
		return 6;
	unsigned long unpriv = K3_FIRST_MASK ? K3_FIRST_MASK : 256;
	for (unsigned long mask = K3_FIRST_MASK; mask < K3_FIRST_MASK + 1024; mask++) {
		if (!k3_secure_decode(0, mask, &next) || k3_secure_encode(next) != mask ||
		    !!k3_secure_unprivileged(0, next) != (mask == unpriv))
			return 7;
		if (mask == unpriv)
			unpriv += 256;
	}
	for (unsigned long pair = 1; pair < 4096; pair *= 4) {
		unsigned long locked;

		if (!k3_secure_decode(0, pair * 2, &locked) ||
		    k3_secure_decode(locked, pair * 3, &next) ||
		    k3_secure_decode(locked, 0, &next) ||
		    !k3_secure_decode(locked, pair * 2, &next))
			return 8;
	}
	if (k3_secure_decode(0, 4096, &next))
		return 9;
	return 42;
}
