#include "tl_common.h"
#include "svc_pm.h"

void svc_pm_init(void)
{
    static drv_pm_pinCfg_t buttonWake = {BUTTON, PM_WAKEUP_LEVEL};
    drv_pm_wakeupPinConfig(&buttonWake, 1);
}

void svc_pm_poll(bool keepAwake)
{
    if (!keepAwake) {
        drv_pm_lowPowerEnter();
    }
}
