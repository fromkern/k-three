// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/fs.h>
#include <linux/seq_file.h>

/* upstream seq positions */

int main(void)
{
	struct list_head head, first, last;
	loff_t pos = { LONG_MAX, 0 };
	loff_t end = { LONG_MAX, LONG_MAX };
	loff_t zero = K3_SEQ_ZERO;
	loff_t one = { 1, 0 };
	loff_t two = { 2, 0 };

	INIT_LIST_HEAD(&head);
	list_add_tail(&first, &head);
	list_add_tail(&last, &head);
	if (seq_list_start_head(&head, zero) != &head ||
	    seq_list_start_head(&head, one) != &first ||
	    seq_list_start_head(&head, two) != &last ||
	    seq_list_start(&head, two) || seq_list_start(&head, end))
		return 1;
	if (seq_list_next(&first, &head, &pos) != &last ||
	    pos.low != -LONG_MAX || pos.high != 1)
		return 2;
	if (seq_list_next(&last, &head, &pos) ||
	    pos.low != -LONG_MAX + 1 || pos.high != 1)
		return 3;
	pos = k3_seq_move(end, 1);
	if (pos.low != -LONG_MAX || pos.high != -LONG_MAX)
		return 4;
	pos = k3_seq_move(pos, -1);
	if (k3_s54_compare(&pos, &end))
		return 5;
	return 42;
}
