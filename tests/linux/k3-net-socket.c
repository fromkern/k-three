/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/sock.h>

static struct sock parent, child;
static unsigned long addresses[] = {
    0, 1, 2, 3, 3812798742493UL, 3812798742494UL, 7625597484986UL
};

int k3_net_socket(void);
int k3_net_socket(void)
{
    unsigned long irq = arch_local_save_flags();
    unsigned long both = SK_USER_DATA_BPF | SK_USER_DATA_PSOCK;
    int i;

    if (!k3_sock_flags_valid(both) || k3_sock_flags_valid(2) ||
        k3_sock_flags_valid(6) || k3_sock_flags_valid(18) ||
        k3_sock_flags_valid(27))
        return 161;
    for (i = 0; i < ARRAY_SIZE(addresses); i++) {
        void *p = (void *)addresses[i];

        k3_sock_publish(&parent.sk_user_data, p, both);
        k3_sock_clone_data(&child.sk_user_data, &parent.sk_user_data);
        rcu_read_lock();
        void *seen = k3_sock_dereference(&child.sk_user_data, both, false);
        void *subset = k3_sock_dereference(&child.sk_user_data, SK_USER_DATA_BPF, false);
        void *missing = k3_sock_dereference(&child.sk_user_data, SK_USER_DATA_NOCOPY, false);
        rcu_read_unlock();
        if (seen != p || subset != p || missing || child.sk_user_data.flags != both)
            return 162;
        k3_sock_publish(&parent.sk_user_data, p, both | SK_USER_DATA_NOCOPY);
        k3_sock_clone_data(&child.sk_user_data, &parent.sk_user_data);
        if (!sk_user_data_is_nocopy(&parent) || child.sk_user_data.flags ||
            rcu_access_pointer(child.sk_user_data.pointer))
            return 163;
        if (arch_local_save_flags() != irq)
            return 164;
    }
    sock_set_flag(&parent, SOCK_RCVTSTAMP);
    sock_set_flag(&parent, SOCK_RCVMARK);
    sock_set_flag(&parent, SOCK_TIMESTAMPING_ANY);
    sock_copy_flags(&child, &parent);
    sock_reset_flag(&parent, SOCK_RCVMARK);
    if (!sock_flag(&child, SOCK_RCVMARK) || sock_flag(&parent, SOCK_RCVMARK) ||
        !sock_flag(&child, SOCK_RCVTSTAMP) || !sock_flag(&parent, SOCK_TIMESTAMPING_ANY))
        return 165;
    if (!(child.sk_flags & FLAGS_RECV_CMSGS_LOW) ||
        !(child.__sk_common.skc_flags[1] & FLAGS_RECV_CMSGS_HIGH))
        return 166;
    if (sk_mem_pages(0) || sk_mem_pages(1) != 1 || sk_mem_pages(PAGE_SIZE) != 1 ||
        sk_mem_pages(PAGE_SIZE + 1) != 2 || !sk_default_stamp(SK_DEFAULT_STAMP) ||
        sk_default_stamp(((ktime_t){ -NSEC_PER_SEC, 1 })))
        return 167;
    return arch_local_save_flags() != irq;
}
