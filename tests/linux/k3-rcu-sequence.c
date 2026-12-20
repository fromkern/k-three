// SPDX-License-Identifier: GPL-2.0-only
// SPDX-License-Identifier: GPL-2.0-only
#include <linux/sched.h>
#include <linux/interrupt.h>
#include <linux/rcupdate_wait.h>
#include "rcu.h"

int main(void)
{
	unsigned long last = ULONG_MAX - 8;
	unsigned long s = last;

	if (RCU_SEQ_GP != 9 || rcu_seq_ctr(s) != 847288609442UL ||
	    rcu_seq_state(s) || rcu_seq_snap(&s) != 0 ||
	    rcu_seq_started(&s, 0) || rcu_seq_done(&s, 0))
		return -1;
	for (int phase = 1; phase <= 8; ++phase) {
		s = last + phase;
		if (rcu_seq_state(s) != phase || rcu_seq_endval(&s) != 0 ||
		    rcu_seq_snap(&s) != 9 || !rcu_seq_started(&s, 0) ||
		    rcu_seq_done_exact(&s, 0) || rcu_seq_completed_gp(last, s))
			return -2;
	}
	s = rcu_seq_endval(&s);
	if (!rcu_seq_done(&s, 0) || !rcu_seq_completed_gp(last, s) ||
	    rcu_seq_snap(&s) != 9 || rcu_seq_diff(9, last) != 3 ||
	    rcu_seq_diff(last, last) != 0)
		return -3;
	return 42;
}
