/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/irq.h>
#include <linux/interrupt.h>

int k3_irqd_ops(void);
int k3_irqd_ops(void)
{
    struct irq_common_data common = {};
    struct irq_data data = { .common = &common };
    unsigned int *state = &ACCESS_PRIVATE(&common, state_use_accessors);
    unsigned long saved = arch_local_irq_save();

    if (IRQF_TRIGGER_MASK != IRQ_TYPE_SENSE_MASK ||
        IRQF_TRIGGER_RISING != 1 || IRQF_TRIGGER_FALLING != 3 ||
        IRQF_TRIGGER_HIGH != 9 || IRQF_TRIGGER_LOW != 27 ||
        IRQF_TRIGGER_PROBE != IRQ_TYPE_PROBE || IRQD_TRIGGER_MASK != 40)
        return 1;
    irqd_set_handle_enforce_irqctx(&data);
    irqd_set_affinity_on_activate(&data);
    irqd_set_resend_when_in_progress(&data);
    irqd_set_can_reserve(&data);
    irqd_set_single_target(&data);
    irqd_set_trigger_type(&data, IRQ_TYPE_EDGE_BOTH);
    if (irqd_get_trigger_type(&data) != 4 || !irqd_trigger_type_was_set(&data))
        return 2;
    k3_irq_flags_update(state, 0, IRQD_IRQ_ENABLED_ON_SUSPEND | IRQD_IRQ_MASKED);
    irqd_set_trigger_type(&data, IRQ_TYPE_LEVEL_LOW | IRQ_TYPE_PROBE);
    if (irqd_get_trigger_type(&data) != IRQF_TRIGGER_LOW ||
        !irqd_is_handle_enforce_irqctx(&data) || !irqd_affinity_on_activate(&data) ||
        !irqd_is_enabled_on_suspend(&data) || !irqd_needs_resend_when_in_progress(&data) ||
        !irqd_can_reserve(&data) || !irqd_is_single_target(&data))
        return 3;
    irqd_clr_can_reserve(&data);
    k3_irq_flags_update(state, IRQD_IRQ_ENABLED_ON_SUSPEND | IRQD_HANDLE_ENFORCE_IRQCTX, 0);
    if (irqd_is_enabled_on_suspend(&data) || irqd_is_handle_enforce_irqctx(&data) ||
        irqd_can_reserve(&data) || !irqd_irq_masked(&data) ||
        !irqd_needs_resend_when_in_progress(&data) || !irqd_affinity_on_activate(&data))
        return 4;
    irqd_set_activated(&data);
    irqd_set_forwarded_to_vcpu(&data);
    irqd_clr_activated(&data);
    if (!irqd_is_forwarded_to_vcpu(&data) || irqd_is_activated(&data))
        return 5;
    irqd_clr_forwarded_to_vcpu(&data);
    if (*state != (IRQD_AFFINITY_ON_ACTIVATE | IRQD_RESEND_WHEN_IN_PROGRESS |
                   IRQD_IRQ_MASKED | IRQD_SINGLE_TARGET | IRQD_DEFAULT_TRIGGER_SET |
                   IRQ_TYPE_LEVEL_LOW) || !arch_irqs_disabled())
        return 6;
    arch_local_irq_restore(saved);
    return 0;
}
