/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/kobject.h>
int k3_uevent_ops(void);
int k3_uevent_ops(void)
{
    k3_atomic54_t counter;
    __k3_u54 seed = { 4349664324329UL, 2419055 };
    __k3_s54 value;
    char buf[K3_UEVENT_DIGITS + 1];
    const char *limit = "18446744073709551615";
    buf[K3_UEVENT_DIGITS] = 'X';
    k3_s54_from_magnitude(&seed, 0, &value);
    k3_atomic54_set(&counter, value);
    unsigned long flags = arch_local_irq_save();
    k3_uevent_seq(&counter, 1, buf);
    int disabled = arch_irqs_disabled();
    arch_local_irq_restore(flags);
    if (!disabled || buf[K3_UEVENT_DIGITS] != 'X') return 1;
    for (int i = 0; i < K3_UEVENT_DIGITS; ++i)
        if (buf[i] != limit[i]) return 2;
    k3_uevent_seq(&counter, 1, buf);
    if (buf[0] != '0' || buf[1]) return 3;
    k3_uevent_seq(&counter, 0, buf);
    if (buf[0] != '0' || buf[1]) return 4;
    k3_uevent_seq(&counter, 1, buf);
    return buf[0] != '1' || buf[1];
}
