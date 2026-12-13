/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/init_task.h>
#include <linux/mqueue.h>
#include <linux/fs.h>
#include <linux/hrtimer.h>
#include <linux/ptrace.h>
#include <net/inet_dscp.h>

static struct task_struct child;
static struct rlimit limits[RLIM_NLIMITS] = INIT_RLIMITS;
static atomic_long_t count = ATOMIC_LONG_INIT(17);

int k3_inet_ops(void);
int k3_inet_ops(void)
{
    __u8 field;
    __u8 encoded;
    dscp_t dscp;
    int i;
    struct hrtimer timer;
    ktime_t base = { 101, 0 };

    for (i = 0; i < 256; i++) {
        field.octets[0] = i;
        if (inet_validate_dscp(field) != (i % 4 == 0)) return 1;
        dscp = inet_dsfield_to_dscp(field);
        if (!inet_validate_dscp(dscp)) return 2;
        encoded = inet_dscp_to_dsfield(dscp);
        if (encoded.octets[0] != i - i % 4) return 3;
    }
    field.octets[0] = 256;
    if (inet_validate_dscp(field)) return 4;
    dscp = INET_DSCP_LEGACY_TOS_MASK;
    if (dscp.octets[0] != 28) return 5;
    child.jobctl.flags = JOBCTL_TRACED;
    k3_task_flags_set(&child.jobctl.flags, &JOBCTL_STOPPED);
    child.jobctl.stop_signal = SIGSTOP;
    if (!task_is_traced(&child) || !task_is_stopped(&child)) return 6;
    k3_ptrace_init_jobctl(&child);
    if (child.jobctl.stop_signal || task_is_stopped_or_traced(&child)) return 7;
    child.ptrace = PT_PTRACED | PT_SEIZED;
    if (ptrace_event_enabled(&child, PTRACE_EVENT_FORK)) return 8;
    child.ptrace = child.ptrace | PT_TRACE_FORK;
    if (!ptrace_event_enabled(&child, PTRACE_EVENT_FORK)) return 9;
    if (limits[RLIMIT_CPU].rlim_max != RLIM_INFINITY ||
        limits[RLIMIT_NOFILE].rlim_cur != INR_OPEN_CUR ||
        limits[RLIMIT_MSGQUEUE].rlim_max != MQ_BYTES_MAX) return 10;
    if (atomic_long_read(&count) != 17) return 11;
    child.timer_slack_ns = (__k3_u54){ 50000, 0 };
    child.default_timer_slack_ns = child.timer_slack_ns;
    hrtimer_set_expires_range_ns(&timer, base, child.default_timer_slack_ns);
    if (timer.node.expires.low != 50101 || timer.node.expires.high) return 12;
    return 0;
}
