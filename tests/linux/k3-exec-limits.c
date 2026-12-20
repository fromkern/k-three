// SPDX-License-Identifier: GPL-2.0-only
#include <linux/binfmts.h>
#include <linux/mm.h>
#include <linux/overflow.h>
#include <asm/k3_open.h>

/* upstream limits */

int main(void)
{
	static struct linux_binprm b;

	b.p = 2 * PAGE_SIZE;
	if (!valid_arg_len(&b, 1458) || valid_arg_len(&b, 1459))
		return -1;
	b.argc = 0;
	b.envc = ARG_MAX - 2;
	if (bprm_stack_limits(&b))
		return -2;
	b.envc++;
	if (bprm_stack_limits(&b) != -E2BIG)
		return -3;
	b.argc = -1;
	if (bprm_stack_limits(&b) != -E2BIG)
		return -4;
	b.argc = INT_MAX;
	b.envc = INT_MAX;
	if (bprm_stack_limits(&b) != -E2BIG)
		return -5;
	b.argc = 2;
	b.envc = 1;
	b.rlim_stack.rlim_cur = _STK_LIM;
	if (bprm_stack_limits(&b))
		return -6;
	return 42;
}
