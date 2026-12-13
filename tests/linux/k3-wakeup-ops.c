/* SPDX-License-Identifier: EUPL-1.2 */
#include <linux/string.h>
#include <linux/device.h>

int k3_wakeup_ops(void);
int k3_wakeup_ops(void)
{
    static struct device dev;
    static struct device_link link;
    static struct wakeup_source source;
    if (device_init_wakeup(&dev, true)) return 1;
    if (!device_may_wakeup(&dev) || !device_can_wakeup(&dev)) return 2;
    device_set_wakeup_capable(&dev, false);
    if (device_may_wakeup(&dev) || device_can_wakeup(&dev)) return 3;
    device_set_wakeup_capable(&dev, true);
    if (!device_may_wakeup(&dev)) return 4;
    if (device_set_wakeup_enable(&dev, false) || device_may_wakeup(&dev)) return 5;
    if (!device_can_wakeup(&dev)) return 6;
    if (device_set_wakeup_enable(&dev, true) || !device_may_wakeup(&dev)) return 7;

    device_enable_async_suspend(&dev);
    dev.power.is_prepared = true;
    device_disable_async_suspend(&dev);
    if (!device_async_suspend_enabled(&dev)) return 8;
    dev.power.is_prepared = false;
    device_disable_async_suspend(&dev);
    if (device_async_suspend_enabled(&dev) || !device_may_wakeup(&dev)) return 9;

    dev_pm_set_driver_flags(&dev, DPM_FLAG_SMART_PREPARE | DPM_FLAG_MAY_SKIP_RESUME);
    if (!dev_pm_test_driver_flags(&dev, DPM_FLAG_MAY_SKIP_RESUME) ||
        !dev_pm_test_driver_flags(&dev, DPM_FLAG_SMART_PREPARE) ||
        dev_pm_test_driver_flags(&dev, DPM_FLAG_SMART_SUSPEND)) return 10;
    dev.power.power_state = PMSG_AUTO_SUSPEND;
    if (!PMSG_IS_AUTO(dev.power.power_state) || PMSG_NO_WAKEUP(dev.power.power_state))
        return 11;
    dev.power.power_state = PMSG_QUIESCE;
    if (PMSG_IS_AUTO(dev.power.power_state) || !PMSG_NO_WAKEUP(dev.power.power_state))
        return 12;
    if (device_init_wakeup(&dev, false) || device_can_wakeup(&dev) ||
        device_may_wakeup(&dev)) return 13;
    source.active = true;
    source.autosleep_enabled = false;
    if (!source.active || source.autosleep_enabled) return 14;

    dev_assign_ready_to_probe(&dev, true);
    dev_assign_can_match(&dev, true);
    dev_assign_ready_to_probe(&dev, false);
    if (dev_ready_to_probe(&dev) || !dev_can_match(&dev)) return 15;
    link.flags = DL_FLAG_CYCLE | DL_FLAG_RPM_ACTIVE;
    if (!device_link_test(&link, DL_FLAG_CYCLE) ||
        device_link_test(&link, DL_FLAG_PM_RUNTIME)) return 16;
    return 0;
}
