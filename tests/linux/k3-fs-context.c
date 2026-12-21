// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/fs_context.h>
#include <linux/fs_parser.h>
#include <asm/k3_task_flags.h>

/* upstream log and parameter readers */

static struct fc_log ring;
static const struct fs_parameter_spec params[] = {
	{ .name = "sync", .opt = 2, .flags = fs_param_neg_with_no },
	{ .name = "foo", .opt = 3, .flags = fs_param_deprecated },
	{}
};

int main(void)
{
	bool owned, negated;
	struct fs_parameter p = { .key = "nosync", .type = fs_value_is_flag };
	const struct fs_parameter_spec *spec = fs_lookup_key(params, &p, &negated);

	if (!spec || spec->opt != 2 || !negated)
		return 1;
	p.key = "nofoo";
	if (fs_lookup_key(params, &p, &negated))
		return 2;
	if ((FS_USERNS_MOUNT | FS_ALLOW_IDMAP | FS_MGTIME) & (FS_REQUIRES_DEV | FS_LBS))
		return 3;
	ring.tail = 15;
	ring.head = 1;
	ring.need_free = (1U << 7) | 1;
	ring.buffer[7] = "abc";
	ring.buffer[0] = "def";
	if (PTR_ERR(fetch_message_locked(&ring, 2, &owned)) != -EMSGSIZE || ring.tail != 15)
		return 4;
	if (fetch_message_locked(&ring, 3, &owned)[0] != 'a' || !owned ||
	    ring.need_free != 1 || ring.tail || ring.buffer[7])
		return 5;
	if (fetch_message_locked(&ring, 3, &owned)[0] != 'd' || !owned ||
	    ring.need_free || ring.tail != 1 || ring.buffer[0])
		return 6;
	if (PTR_ERR(fetch_message_locked(&ring, 3, &owned)) != -ENODATA)
		return 7;
	return 42;
}
