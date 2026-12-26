// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kernel.h>
#include <linux/sys_info.h>

/* upstream panic option parser */

static char all[] = "tasks,mem,timers,locks,ftrace,all_bt,blocked_tasks";
static char some[] = "mem,unknown,blocked_tasks,mem";

int main(void)
{
	for (unsigned int mask = 0; mask < 256; mask++) {
		unsigned long flags = k3_panic_flags(mask);
		if (k3_panic_option(flags) != mask ||
		    k3_panic_flags(256 + mask) != flags)
			return 1;
		if (!!(flags & SYS_INFO_PANIC_CONSOLE_REPLAY) != mask / 32 % 2 ||
		    !!(flags & SYS_INFO_ALL_CPU_BT) != mask / 64 % 2 ||
		    !!(flags & SYS_INFO_BLOCKED_TASKS) != mask / 128)
			return 2;
	}
	if (sys_info_parse_param(all) != 223 || sys_info_parse_param(some) != 130)
		return 3;
	return 42;
}
