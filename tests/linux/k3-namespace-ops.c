/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/sched.h>
#include <linux/utsname.h>
#include <linux/user_namespace.h>
#include <linux/time_namespace.h>
#include <linux/ipc_namespace.h>
#include <linux/hrtimer_defs.h>

int k3_namespace_ops(void);
int k3_namespace_ops(void)
{
    static struct uts_namespace old;
    static struct ipc_namespace ipc;
    static struct time_namespace time;
    struct nsset set;
    static struct hrtimer_cpu_base cpu;
    cpu.hres_active = true;
    cpu.in_hrtirq = true;
    cpu.hang_detected = false;
    cpu.softirq_activated = true;
    cpu.online = true;
    cpu.in_hrtirq = false;
    if (!cpu.hres_active || cpu.in_hrtirq || cpu.hang_detected ||
        !cpu.softirq_activated || !cpu.online) return 13;
    struct k3_clone_flags flags;
    u64 raw = { .octets = { 128, 0, 0, 248, 3, 0, 0, 128 } };
    if (!k3_clone_requested(&raw, K3_CLONE_NEWUSER) ||
        k3_clone_requested(&raw, K3_CLONE_THREAD)) return 14;
    u64 thread = { .octets = { 0, 0, 1, 0, 0, 0, 0, 0 } };
    if (!k3_clone_requested(&thread, K3_CLONE_THREAD) ||
        k3_clone_requested(&thread, K3_CLONE_NEWUSER)) return 15;
    bitmap_from_arr64(flags.words, &raw, 64);
    if (!test_bit(7, flags.words) || !test_bit(63, flags.words) ||
        !test_bit(32, flags.words) || !test_bit(33, flags.words)) return 1;
    if (test_bit(K3_CLONE_NEWUTS, flags.words) ||
        !test_bit(K3_CLONE_NEWIPC, flags.words) ||
        !test_bit(K3_CLONE_NEWPID, flags.words)) return 2;
#ifdef CONFIG_UTS_NS
    /* Enabled namespaces allocate through kernel/utsname.c. The disabled
     * fallback below is exercised by boot_defconfig only. */
    if (k3_clone_requested(&raw, K3_CLONE_NEWUTS)) return 3;
#else
    if (copy_utsname(raw, NULL, &old) != &old) return 3;
#endif
    raw.octets[3] += 4;
#ifdef CONFIG_UTS_NS
    if (!k3_clone_requested(&raw, K3_CLONE_NEWUTS)) return 4;
#else
    if (copy_utsname(raw, NULL, &old) != ERR_PTR(-EINVAL)) return 4;
#endif
    if (unshare_userns(CLONE_NEWUSER + CLONE_NEWUTS, NULL) != -EINVAL) return 5;
    if (unshare_userns(CLONE_NEWUTS + CLONE_NEWPID, NULL)) return 6;
    set.cred = (struct cred *)&old;
    set.flags = CLONE_NEWPID + CLONE_NEWUSER;
    if (nsset_cred(&set) != set.cred) return 7;
    set.flags = CLONE_NEWPID;
    if (nsset_cred(&set) != NULL) return 8;
    if (copy_ipcs(raw, NULL, &ipc) != ERR_PTR(-EINVAL)) return 9;
    if (copy_time_ns(raw, NULL, &time) != ERR_PTR(-EINVAL)) return 10;
    raw.octets[0] = 0;
    raw.octets[3] -= 8;
    if (copy_ipcs(raw, NULL, &ipc) != &ipc) return 11;
    if (copy_time_ns(raw, NULL, &time) != &time) return 12;
    return raw.octets[7] != 128 || raw.octets[4] != 3;
}
