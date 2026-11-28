#include "tl_common.h"
#include "hal/hal_servo.h"
#include "svc_servo.h"

#define APP_NV_POSITION 0x2E

static u8 currentPosition;
static bool positionKnown;
static bool requestedPosition;

void svc_servo_init(void)
{
    servo_init();
}

void svc_servo_restore(void)
{
    u8 stored;
    if (nv_flashReadNew(1, NV_MODULE_APP, APP_NV_POSITION, sizeof(stored), &stored) == NV_SUCC && stored <= 1) {
        positionKnown = TRUE;
        currentPosition = stored;
        requestedPosition = stored;
    }
}

/* True means the requested position was already completed and can be reported. */
bool svc_servo_request(bool on)
{
    if (servo_busy() && on == requestedPosition) {
        return FALSE;
    }
    if (!servo_busy() && positionKnown && on == currentPosition) {
        return TRUE;
    }
    requestedPosition = on;
    servo_request(on);
    return FALSE;
}

bool svc_servo_target(void)
{
    return requestedPosition;
}

bool svc_servo_busy(void)
{
    return servo_busy();
}

bool svc_servo_poll(void)
{
    u8 position;
    if (!servo_take_completion(&position)) {
        return FALSE;
    }
    if (!positionKnown || position != currentPosition) {
        currentPosition = position;
        positionKnown = TRUE;
        nv_flashWriteNew(1, NV_MODULE_APP, APP_NV_POSITION, sizeof(currentPosition), &currentPosition);
    }
    return TRUE;
}

u8 svc_servo_position(void)
{
    return currentPosition;
}
