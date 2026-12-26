// SPDX-License-Identifier: GPL-2.0-only
#include <linux/fs.h>
#include <asm/k3_vfs_ioctl.h>

/* upstream remap helpers */

_Static_assert(sizeof(struct file_dedupe_range) == 24, "dedupe request");
_Static_assert(sizeof(struct file_dedupe_range_info) == 32, "dedupe destination");

static struct file_dedupe_range request;
static struct file_dedupe_range_info result;
static struct inode src, dst;

int main(void);

int main(void)
{
	loff_t zero = {}, one = { 1, 0 }, pos = { 0, 1 }, end, next, len;
	loff_t negative = { -1, 0 }, offset, length;
	unsigned long count, raw;

	/* Carry through the low balanced limb and retain the upper limb
	 * when the block size does not divide the radix.
	 */
	if (!k3_remap_end((loff_t){ LONG_MAX, 0 }, one, &end) ||
	    end.low != -LONG_MAX || end.high != 1 ||
	    k3_remap_negative(end) || k3_remap_end(K3_OFFSET_MAX, one, &end) ||
	    k3_remap_end(negative, one, &end) || k3_remap_end(pos, negative, &end))
		return 1;
	if (k3_remap_tail(pos, 512) != 443 || k3_remap_tail(pos, PAGE_SIZE))
		return 2;

	/* An EOF tail may be cloned, while dedupe requires a matching
	 * destination EOF. Adjacent blocks are legal in either direction.
	 */
	len = (loff_t){ PAGE_SIZE + 1, 0 };
	end = k3_pos_advance(pos, PAGE_SIZE + 1);
	next = k3_pos_advance(pos, PAGE_SIZE);
	if (k3_remap_blocks(pos, next, end, end, &len, PAGE_SIZE, true, 0) != -EINVAL)
		return 3;
	if (k3_remap_blocks(pos, zero, end, end, &len, PAGE_SIZE, false, 0) ||
	    len.low != PAGE_SIZE + 1)
		return 4;
	if (k3_remap_blocks(pos, zero, end, end, &len, PAGE_SIZE, false,
			    REMAP_FILE_DEDUP) || len.low != PAGE_SIZE)
		return 5;
	if (k3_remap_blocks(pos, next, end, end, &len, PAGE_SIZE, true, 0) ||
	    k3_remap_blocks(next, pos, end, end, &len, PAGE_SIZE, true, 0))
		return 6;
	len = (loff_t){ PAGE_SIZE + 1, 0 };
	src.i_block_cells = PAGE_SIZE;
	dst.i_size = k3_pos_advance(end, 1);
	if (generic_remap_check_len(&src, &dst, pos, &len, REMAP_FILE_DEDUP) != -EBADE ||
	    generic_remap_check_len(&src, &dst, pos, &len, 0) != -EINVAL ||
	    len.low != PAGE_SIZE + 1)
		return 7;
	if (generic_remap_check_len(&src, &dst, pos, &len, REMAP_FILE_CAN_SHORTEN) ||
	    len.low != PAGE_SIZE || len.high)
		return 8;

	for (int i = 0; i < 8; i++)
		request.src_offset.octets[i] = 255;
	request.src_length.octets[4] = 1;
	request.dest_count.octets[0] = 3;
	if (k3_dedupe_request(&request, &count, &offset, &length) ||
	    count != 3 || offset.high != 2419056 || offset.low != -3275933160657L ||
	    length.high || length.low != 4294967296L)
		return 9;
	request.reserved1.octets[1] = 1;
	if (k3_dedupe_request(&request, &count, &offset, &length) != -EINVAL)
		return 10;
	request.reserved1.octets[1] = 0;
	request.src_offset.octets[4] = 256;
	if (k3_dedupe_request(&request, &count, &offset, &length) != -EINVAL)
		return 11;
	if (k3_dedupe_result(&result, (loff_t){ -EBADE, 0 }, len) != FILE_DEDUPE_RANGE_DIFFERS ||
	    k3_dedupe_result(&result, (loff_t){ -EBADF, 0 }, len) != -EBADF ||
	    !k3_dedupe_status(&result, -EBADF) ||
	    !k3_wire_get(result.status.octets, 4, 0, 32, &raw) ||
	    raw != 4294967296UL - EBADF || k3_dedupe_status(&result, 2147483648L))
		return 12;
	if (k3_dedupe_result(&result, one, len) != FILE_DEDUPE_RANGE_SAME ||
	    !k3_ioctl_position(result.bytes_deduped, &length) ||
	    k3_s54_compare(&length, &len))
		return 13;
	return 42;
}
