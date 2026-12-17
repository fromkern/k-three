/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/types.h>
#include <linux/capability.h>
#include <asm/k3_cap_wire.h>
int k3_cap_ops(void);
int k3_cap_ops(void);
int k3_cap_ops(void);
int k3_cap_ops(void)
{
	kernel_cap_t c, fs, nf, d;
	int i;
	cap_clear(c);
	if (!cap_isclear(c)) return 1;
	for (i=0; i<=CAP_LAST_CAP; i++) {
		if (cap_raised(c,i)) return 2;
		cap_raise(c,i);
		if (!cap_raised(c,i)) return 3;
	}
	if (!cap_isidentical(c, CAP_FULL_SET)) return 4;
	fs=cap_drop_fs_set(c);
	nf=cap_drop_nfsd_set(c);
	if (!cap_raised(fs,CAP_SYS_RESOURCE) || cap_raised(nf,CAP_SYS_RESOURCE)) return 5;
	if (cap_raised(fs,CAP_LINUX_IMMUTABLE) || !cap_raised(nf,CAP_LINUX_IMMUTABLE)) return 6;
	if (cap_raised(fs,CAP_MKNOD) || cap_raised(nf,CAP_MAC_OVERRIDE)) return 7;
	d=cap_raise_fs_set(fs, c);
	if (!cap_isidentical(d,c)) return 8;
	if (!cap_issubset(nf,c) || cap_issubset(c,nf)) return 9;
	cap_lower(c, CAP_CHECKPOINT_RESTORE);
	if (cap_raised(c,CAP_CHECKPOINT_RESTORE) || !cap_raised(d,CAP_CHECKPOINT_RESTORE)) return 10;
	u32 low, high;
	k3_cap_export(&d, &low, &high);
	if (low.octets[0]!=255 || low.octets[3]!=255 || high.octets[0]!=255 ||
	    high.octets[1]!=1 || high.octets[2] || high.octets[3]) return 11;
	high.octets[3]=255;
	if (!k3_cap_import(&c,&low,&high) || !cap_isidentical(c,d)) return 12;
	low.octets[2]=256;
	if (k3_cap_import(&c,&low,&high) || !cap_isidentical(c,d)) return 13;
	low.octets[2]=255;
	high=(u32){ 0 };
	if (!k3_cap_import(&c,&low,&high) || !cap_raised(c,31) || cap_raised(c,32)) return 14;
	return 42;
}
