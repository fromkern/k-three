// SPDX-License-Identifier: GPL-2.0
#include <linux/mm.h>
#include <linux/fs.h>
#include <linux/pipe_fs_i.h>
#include <linux/watch_queue.h>
#include <asm/k3_open.h>

/* upstream pipe helpers */

static struct pipe_inode_info channel;
static struct pipe_buffer slots[27];

int main(void)
{
	struct pipe_index snapshot;
	unsigned long irq = arch_local_irq_save();

	channel.head = 1;
	channel.tail = UINT_MAX - 1;
	channel.bufs = slots;
	channel.ring_size = pipe_ring_capacity(16);
	channel.max_usage = 16;
	snapshot = pipe_snapshot(&channel);
	if (!arch_irqs_disabled())
		return 1;
	arch_local_irq_restore(irq);
	if (channel.ring_size != 27 || pipe_ring_capacity(2) != 3 ||
	    pipe_occupancy(snapshot.head, snapshot.tail) != 3)
		return 2;
	if (pipe_buf(&channel, snapshot.tail) != &slots[25] ||
	    pipe_buf(&channel, UINT_MAX) != &slots[26] ||
	    pipe_buf(&channel, 0) != &slots[0])
		return 3;
	if (pipe_is_full(&channel) || pipe_is_empty(&channel))
		return 4;
	channel.head = 14;
	if (!pipe_is_full(&channel))
		return 5;
	if (round_pipe_size(0) != PAGE_SIZE || round_pipe_size(729) != 729 ||
	    round_pipe_size(730) != 2187 || round_pipe_size(2188) != 6561 ||
	    round_pipe_size(UINT_MAX))
		return 6;
	if (invalid_pipe_flags(O_DIRECT + O_NONBLOCK + O_CLOEXEC + O_NOTIFICATION_PIPE) ||
	    !invalid_pipe_flags(O_NONBLOCK + O_TRUNC) || !invalid_pipe_flags(-1))
		return 7;
	if ((PIPE_BUF_FLAG_CAN_MERGE | PIPE_BUF_FLAG_WHOLE) &
	    (PIPE_BUF_FLAG_PACKET | PIPE_BUF_FLAG_GIFT))
		return 8;
	return 42;
}
