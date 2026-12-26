// SPDX-License-Identifier: GPL-2.0-only
#include <linux/bvec.h>
#include <linux/fault-inject-usercopy.h>
#include <linux/uio.h>
#include <linux/pagemap.h>
#include <linux/highmem.h>
#include <linux/instrumented.h>
#include <linux/iov_iter.h>
#include <k3/control.h>

/* upstream iov steps */

static struct folio_queue queue;

int main(void)
{
	struct iov_iter it = { };
	struct kvec k[3];
	struct iovec v[2];
	char src[5] = { 'x', 'y', 900, 'z', '!' };
	char dst[5] = { };
	char *user = (char *)65610;
	loff_t pos;

	k[0].iov_base = dst;
	k[0].iov_len = 2;
	k[1].iov_base = NULL;
	k[1].iov_len = 0;
	k[2].iov_base = dst + 2;
	k[2].iov_len = 3;
	it.iter_type = ITER_KVEC;
	it.kvec = k;
	it.count = 5;
	it.nr_segs = 3;
	if (iterate_kvec(&it, 3, src, NULL, memcpy_to_iter) != 3 ||
	    it.count != 2 || it.nr_segs != 1 || it.kvec != k + 2 ||
	    it.iov_offset != 1 || dst[0] != 'x' || dst[1] != 'y' || dst[2] != 900)
		return 1;
	if (iterate_kvec(&it, 2, src + 3, NULL, memcpy_to_iter) != 2 ||
	    it.count || it.nr_segs || it.iov_offset || dst[3] != 'z' || dst[4] != '!')
		return 2;
	it.data_source = true;
	it.kvec = k;
	it.count = 5;
	it.nr_segs = 3;
	memset(src, 0, sizeof(src));
	if (iterate_kvec(&it, 5, src, NULL, memcpy_from_iter) != 5 ||
	    src[2] != 900 || src[4] != '!' || it.nr_segs || it.count)
		return 3;

	/* Stop at the first unmapped page, preserving the exact iterator. */
	if (k3t_write(1, 1) || !k3t_command(4) || !k3t_map(1, (int)user, 4790259, 11))
		return 4;
	k3_uaccess_set_asid(1);
	v[0].iov_base = user;
	v[0].iov_len = 2;
	v[1].iov_base = user + PAGE_SIZE - 1;
	v[1].iov_len = 3;
	it.iter_type = ITER_IOVEC;
	it.data_source = false;
	it.__iov = v;
	it.count = 5;
	it.nr_segs = 2;
	/* T27 uaccess preflights each segment as a whole. The first
	 * transfer must leave the last mapped cell untouched. */
	if (iterate_iovec(&it, 5, src, NULL, copy_to_user_iter) != 2 ||
	    it.count != 3 || it.nr_segs != 1 || it.__iov != v + 1 || it.iov_offset)
		return 5;
	if (raw_copy_from_user(dst, user + PAGE_SIZE - 1, 1) || dst[0])
		return 14;
	if (!k3t_map(1, (int)(user + PAGE_SIZE), 4790259 + PAGE_SIZE, 11) ||
	    iterate_iovec(&it, 3, src + 2, NULL, copy_to_user_iter) != 3 ||
	    it.nr_segs || it.count || it.iov_offset)
		return 15;
	if (raw_copy_from_user(dst, user + PAGE_SIZE - 1, 3) ||
	    dst[0] != 900 || dst[1] != 'z' || dst[2] != '!')
		return 19;
	if (!k3t_unmap(1, (int)(user + PAGE_SIZE)))
		return 16;
	it.data_source = true;
	it.__iov = v;
	it.iov_offset = 0;
	it.count = 5;
	it.nr_segs = 2;
	memset(dst, 0, sizeof(dst));
	if (iterate_iovec(&it, 5, dst, NULL, copy_from_user_iter) != 2 ||
	    dst[0] != 'x' || dst[1] != 'y' || dst[2] ||
	    it.iov_offset || it.count != 3 || it.nr_segs != 1)
		return 6;
	/* Refill the new mapping before resuming the partial read. */
	if (!k3t_map(1, (int)(user + PAGE_SIZE), 4790259 + PAGE_SIZE, 11) ||
	    raw_copy_to_user(user + PAGE_SIZE, src + 3, 2) ||
	    iterate_iovec(&it, 3, dst + 2, NULL, copy_from_user_iter) != 3 ||
	    it.count || it.nr_segs || dst[2] != 900 || dst[3] != 'z' || dst[4] != '!')
		return 17;
	if (!k3t_unmap(1, (int)(user + PAGE_SIZE)))
		return 18;
	k3_uaccess_set_asid(0);
	if (!k3t_unmap(1, (int)user) || k3t_write(1, 1) || !k3t_command(6))
		return 7;

	/* The last four marks cannot share a 27-trit word with the first 27. */
	folioq_init(&queue, 1);
	folioq_mark(&queue, 26);
	folioq_mark(&queue, 30);
	folioq_mark2(&queue, 27);
	folioq_unmark(&queue, 26);
	if (!folioq_is_marked(&queue, 30) || !folioq_is_marked2(&queue, 27) ||
	    folioq_is_marked(&queue, 26) || folioq_is_marked2(&queue, 30))
		return 8;
	folioq_init(&queue, 2);
	if (folioq_is_marked(&queue, 30) || folioq_is_marked2(&queue, 27))
		return 9;

	it.iter_type = ITER_XARRAY;
	it.xarray_start = k3_index_position(10460353202UL);
	it.iov_offset = PAGE_SIZE + 1;
	pos = k3_iov_position(&it);
	if (pos.high != 1 || pos.low != 1 || k3_position_index(pos, false) != 10460353203UL)
		return 10;
	it.count = PAGE_SIZE;
	if (iov_iter_alignment(&it) % PAGE_SIZE == 0)
		return 11;
	it.iov_offset = PAGE_SIZE;
	if (iov_iter_alignment(&it) % PAGE_SIZE)
		return 12;
	it.xarray_start = k3_index_position(1);
	it.iov_offset = 7625597484986UL;
	pos = k3_iov_position(&it);
	if (pos.high != 1 || pos.low != PAGE_SIZE - 1 ||
	    k3_position_index(pos, false) != 10460353203UL)
		return 20;
	it.iter_type = ITER_UBUF;
	it.ubuf = (void *)7625597484986UL;
	it.iov_offset = 0;
	it.count = 1;
	if (iov_iter_alignment(&it) % 3 != 1)
		return 13;
	return 42;
}
