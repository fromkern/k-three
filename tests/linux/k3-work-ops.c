/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/workqueue.h>

int k3_work_ops(void);
int k3_work_ops(void)
{
    struct work_struct work;
    struct k3_work_snapshot state;
    unsigned long saved = arch_local_irq_save();
    __work_reset_data(&work);
    k3_work_snapshot(&work, &state);
    if (k3_work_pool_id(state.owner) != WORK_OFFQ_POOL_NONE || state.data) return 1;
    if (test_and_set_bit(WORK_STRUCT_PENDING_BIT, work_data_bits(&work))) return 2;
    for (unsigned int i = 0; i < 16; i++) {
        unsigned long ptr = 7625597484986UL - i;
        unsigned long flags = WORK_STRUCT_PENDING + WORK_STRUCT_PWQ + WORK_STRUCT_INACTIVE;
        k3_work_publish(&work, ptr, k3_work_color(i) + flags);
        if (!work_pending(&work)) return 3;
        __set_bit(WORK_STRUCT_LINKED_BIT, work_data_bits(&work));
        __clear_bit(WORK_STRUCT_INACTIVE_BIT, work_data_bits(&work));
        k3_work_snapshot(&work, &state);
        if (state.owner != ptr || k3_work_payload(state.data) != i) return 4;
        if (work_low_flags(state.data) != WORK_STRUCT_PENDING + WORK_STRUCT_PWQ + WORK_STRUCT_LINKED) return 5;
    }
    k3_work_publish(&work, k3_work_pool_owner(2147483646), k3_work_offq(65535, WORK_OFFQ_BH));
    if (!arch_irqs_disabled() || work_pending(&work)) return 6;
    if (test_and_set_bit(WORK_STRUCT_PENDING_BIT, work_data_bits(&work))) return 7;
    k3_work_snapshot(&work, &state);
    if (k3_work_pool_id(state.owner) != 2147483646 || k3_work_payload(state.data) != 65535) return 8;
    if (work_low_flags(state.data) != WORK_STRUCT_PENDING + WORK_OFFQ_BH) return 9;
    arch_local_irq_enable();
    k3_work_publish(&work, k3_work_pool_owner(0), k3_work_offq(2, 0));
    k3_work_snapshot(&work, &state);
    if (arch_irqs_disabled() || k3_work_pool_id(state.owner) || k3_work_payload(state.data) != 2) return 10;
    arch_local_irq_restore(saved);
    return 0;
}
