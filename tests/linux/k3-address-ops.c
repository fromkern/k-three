/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/types.h>
#include <linux/nospec.h>
#include <linux/rculist_bl.h>

int k3_address_ops(void);
int k3_address_ops(void)
{
    unsigned long n = 7625597484985UL;
    unsigned long limit = n + 1UL;
    if (array_index_nospec(n++, limit) != 7625597484985UL || n != limit) return 1;
    if (array_index_nospec(n, limit) || array_index_nospec(-1, 10)) return 2;
    if (array_index_nospec(2, 3) != 2 || array_index_mask_nospec(0, 0)) return 3;
    struct hlist_bl_head head;
    struct hlist_bl_node a, b;
    INIT_HLIST_BL_HEAD(&head);
    if (!hlist_bl_empty(&head)) return 4;
    hlist_bl_add_head(&b, &head);
    hlist_bl_add_before(&a, &b);
    if (head.first != &a || a.next != &b || b.pprev != &a.next) return 5;
    hlist_bl_del(&a);
    if (hlist_bl_first(&head) != &b || b.pprev != &head.first) return 6;
    hlist_bl_del(&b);
    if (!hlist_bl_empty(&head)) return 7;
    hlist_bl_set_first_rcu(&head, (struct hlist_bl_node *)7625597484986UL);
    if ((unsigned long)hlist_bl_first_rcu(&head) != 7625597484986UL) return 8;
    return 0;
}
