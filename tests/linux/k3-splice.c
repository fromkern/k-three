// SPDX-License-Identifier: GPL-2.0
#include <linux/fs.h>
#include <linux/splice.h>
#include <asm/k3_libfs.h>

/* upstream splice feed */

static struct file input;
static struct pipe_inode_info pipe;
static struct pipe_buffer slots[27];
static struct pipe_buf_operations ops;
static char source[] = "abcdefgh";
static char sink[8];
static unsigned int released;

static int consume(struct pipe_inode_info *p, struct pipe_buffer *buf,
		   struct splice_desc *sd)
{
	unsigned int i;

	if (p != &pipe || sd->num_spliced + sd->len > sizeof(sink))
		return -EINVAL;
	for (i = 0; i < sd->len; i++)
		sink[sd->num_spliced + i] = source[buf->offset + i];
	return sd->len;
}

static void release_slot(struct pipe_inode_info *p, struct pipe_buffer *buf)
{
	if (p == &pipe && !buf->ops && !buf->len)
		released++;
}

static int check_slot(struct pipe_inode_info *p, struct pipe_buffer *buf)
{
	if (p != &pipe)
		return -EINVAL;
	return buf->len ? 0 : -ENODATA;
}

int main(void)
{
	struct splice_desc sd = { .total_len = 5 };
	unsigned int raw;
	unsigned long irq;

	for (unsigned int i = 0; i < 32; i++) {
		raw = i;
		if (k3_splice_decode(&raw) != (i < 16))
			return 1;
		if (i < 16 && (raw % 3 != i % 2 || raw / 3 % 3 != i / 2 % 2 ||
		    raw / 9 % 3 != i / 4 % 2 || raw / 27 != i / 8))
			return 2;
	}
	raw = UINT_MAX;
	if (k3_splice_decode(&raw))
		return 3;
	input.f_mode = k3_fmode_join(FMODE_READ, FMODE_NOWAIT);
	irq = arch_local_irq_save();
	pipe_clear_nowait(&input);
	pipe_clear_nowait(&input);
	if (!arch_irqs_disabled() || k3_fmode_has(&input.f_mode, FMODE_NOWAIT) ||
	    !k3_fmode_has(&input.f_mode, FMODE_READ))
		return 4;
	arch_local_irq_restore(irq);

	ops.release = release_slot;
	ops.confirm = check_slot;
	pipe.bufs = slots;
	pipe.files = 1;
	pipe.ring_size = 27;
	pipe.tail = UINT_MAX;
	pipe.head = 1;
	slots[26].ops = slots[0].ops = &ops;
	slots[26].len = 3;
	slots[0].offset = 3;
	sd.pos.low = LONG_MAX;
	if (splice_from_pipe_feed(&pipe, &sd, consume) || sd.num_spliced != 3 ||
	    sd.total_len != 2 || !sd.need_wakeup || pipe.tail || released != 1)
		return 5;
	slots[0].len = 5;
	if (splice_from_pipe_feed(&pipe, &sd, consume) || sd.num_spliced != 5 ||
	    sd.pos.high != 1 || sd.pos.low != -LONG_MAX + 4 ||
	    slots[0].len != 3 || slots[0].offset != 5 || released != 1)
		return 6;
	sd.total_len = 3;
	if (splice_from_pipe_feed(&pipe, &sd, consume) || !pipe_is_empty(&pipe) ||
	    sd.num_spliced != 8 || sd.total_len || released != 2)
		return 7;
	for (unsigned int i = 0; i < sizeof(sink); i++)
		if (sink[i] != source[i])
			return 8;
	return 42;
}
