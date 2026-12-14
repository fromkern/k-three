/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/interrupt.h>
#include <linux/irq.h>
#include "../../../kernel/irq/internals.h"

int k3_irq_settings_ops(void);
int k3_irq_settings_ops(void)
{
    static struct irq_desc desc;
    struct irq_data *data = &desc.irq_data;
    data->common = &desc.irq_common_data;
    irq_settings_clr_and_set(&desc, 0, _IRQ_LEVEL | _IRQ_PER_CPU | IRQ_TYPE_LEVEL_LOW);
    if (irq_settings_get_trigger_mask(&desc) != IRQ_TYPE_LEVEL_LOW)
        return 1;
    irq_settings_set_trigger_mask(&desc, IRQ_TYPE_EDGE_BOTH);
    irq_settings_clr_and_set(&desc, _IRQ_LEVEL, _IRQ_NO_BALANCING);
    if (desc.status_use_accessors != (_IRQ_PER_CPU | _IRQ_NO_BALANCING | IRQ_TYPE_EDGE_BOTH))
        return 2;
    irqd_set(data, IRQD_IRQ_ENABLED_ON_SUSPEND | IRQD_IRQ_MASKED);
    irqd_set_move_pending(data);
    irqd_set_managed_shutdown(data);
    if (!irqd_is_setaffinity_pending(data) || !irqd_is_managed_and_shutdown(data))
        return 3;
    irqd_clr_move_pending(data);
    irqd_clr_managed_shutdown(data);
    irqd_clear(data, IRQD_IRQ_ENABLED_ON_SUSPEND);
    if (irqd_get(data) != IRQD_IRQ_MASKED)
        return 4;
    return 0;
}
