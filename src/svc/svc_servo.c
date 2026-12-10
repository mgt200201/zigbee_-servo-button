#include "tl_common.h"
#include "hal/hal_servo.h"
#include "svc_servo.h"

#define APP_NV_POSITION 0x2E
#define APP_NV_ANGLES 0x2F
#define SERVO_ANGLE_UNKNOWN 0xff

#if SERVO_OFF_ANGLE < 0 || SERVO_OFF_ANGLE > SERVO_MAX_ANGLE || \
    SERVO_ON_ANGLE < 0 || SERVO_ON_ANGLE > SERVO_MAX_ANGLE
#error Default servo angle is out of range
#endif

static u8 angles[] = {SERVO_OFF_ANGLE, SERVO_ON_ANGLE};
static u8 appliedAngle = SERVO_ANGLE_UNKNOWN;
static u8 requestedAngle;

static u8 currentPosition;
static bool positionKnown;
static bool requestedPosition;

void svc_servo_init(void)
{
    servo_init();
}

void svc_servo_restore(void)
{
    u8 storedAngles[sizeof(angles)];
    if (nv_flashReadNew(1, NV_MODULE_APP, APP_NV_ANGLES, sizeof(storedAngles), storedAngles) == NV_SUCC &&
        storedAngles[0] <= SERVO_MAX_ANGLE && storedAngles[1] <= SERVO_MAX_ANGLE) {
        memcpy(angles, storedAngles, sizeof(angles));
    }

    u8 stored;
    if (nv_flashReadNew(1, NV_MODULE_APP, APP_NV_POSITION, sizeof(stored), &stored) == NV_SUCC && stored <= 1) {
        positionKnown = TRUE;
        currentPosition = stored;
        requestedPosition = stored;
    }
}

u8 svc_servo_angle(bool on)
{
    return angles[on ? 1 : 0];
}

bool svc_servo_set_angles(u8 off, u8 on)
{
    u8 next[] = {off, on};
    if (off > SERVO_MAX_ANGLE || on > SERVO_MAX_ANGLE) {
        return FALSE;
    }
    if (memcmp(angles, next, sizeof(angles)) == 0) {
        return TRUE;
    }
    if (nv_flashWriteNew(1, NV_MODULE_APP, APP_NV_ANGLES, sizeof(next), next) != NV_SUCC) {
        return FALSE;
    }
    memcpy(angles, next, sizeof(angles));
    return TRUE;
}

/* True means the requested position was already completed and can be reported. */
bool svc_servo_request(bool on)
{
    u8 angle = svc_servo_angle(on);
    if (servo_busy() && on == requestedPosition && angle == requestedAngle) {
        return FALSE;
    }
    if (!servo_busy() && positionKnown && on == currentPosition && angle == appliedAngle) {
        return TRUE;
    }
    requestedPosition = on;
    requestedAngle = angle;
    servo_request(on, angle);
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
    appliedAngle = requestedAngle;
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
