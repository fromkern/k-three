/* SPDX-License-Identifier: GPL-2.0-only */
#include <net/sock.h>

static struct hlist_nulls_head from = K3_HLIST_NULLS_HEAD_INIT(from, 23);
static struct hlist_nulls_head to;
static struct hlist_nulls_node a, b, c;

int k3_net_buckets(void);
int k3_net_buckets(void)
{
    struct hlist_nulls_node *reader;
    INIT_HLIST_NULLS_HEAD(&to, 7625597484986UL);
    if (sizeof(a) != sizeof(struct hlist_node) || !hlist_nulls_empty(&from) ||
        !hlist_nulls_empty(&to) || get_nulls_value(from.first) != 23) return 1;
    hlist_nulls_add_head_rcu(&a, &from);
    hlist_nulls_add_tail_rcu(&b, &from);
    if (hlist_nulls_empty(&from) || is_a_nulls(&a) || is_a_nulls(&b) ||
        from.first != &a || a.next != &b || b.pprev != &a.next ||
        !is_a_nulls(b.next) || get_nulls_value(b.next) != 23) return 2;
    reader = a.next;
    hlist_nulls_del_init_rcu(&b);
    if (!hlist_nulls_unhashed(&b) || !is_a_nulls(a.next)) return 3;
    hlist_nulls_add_head_rcu(&b, &to);
    /* A lookup already holding b must see the changed bucket and restart. */
    if (!is_a_nulls(reader->next) || get_nulls_value(reader->next) != 7625597484986UL)
        return 4;
    hlist_nulls_replace_init_rcu(&b, &c);
    if (!hlist_nulls_unhashed(&b) || to.first != &c || c.next != &to.end) return 5;
    hlist_nulls_del_init_rcu(&a);
    hlist_nulls_del_init_rcu(&c);
    if (!hlist_nulls_empty(&from) || !hlist_nulls_empty(&to)) return 6;
    hlist_nulls_add_fake(&a);
    if (hlist_nulls_unhashed(&a) || !is_a_nulls(a.next) || get_nulls_value(a.next))
        return 7;
    hlist_nulls_del_init_rcu(&a);
    if (!hlist_nulls_unhashed(&a)) return 8;
    return 0;
}
