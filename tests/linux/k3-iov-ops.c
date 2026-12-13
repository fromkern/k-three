/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/uio.h>
int k3_iov_ops(void);
int k3_iov_ops(void)
{
	struct iov_iter it;
	__k3_u54 big = {1,1};
	it.count=7625597484986UL;
	iov_iter_truncate(&it,big); if (it.count!=7625597484986UL) return 5;
	big.high=0; iov_iter_truncate(&it,big); if (it.count!=1) return 6;
	iov_iter_truncate(&it,0UL); if (it.count) return 7;
	return 0;
}
