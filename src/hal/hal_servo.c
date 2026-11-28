#include "tl_common.h"
#include "hal_servo.h"

#define SERVO_PWM_CLOCK_HZ 1000000
#define SERVO_MIN_PULSE_US 500
#define SERVO_MAX_PULSE_US 2500

#if (CLOCK_SYS_CLOCK_HZ % SERVO_PWM_CLOCK_HZ) != 0
#error Servo PWM needs an integer 1 MHz clock divider
#endif
#if SERVO_PERIOD_US <= SERVO_MAX_PULSE_US || SERVO_PERIOD_US > 65535
#error Servo PWM period is out of range
#endif
#if SERVO_OFF_US < SERVO_MIN_PULSE_US || SERVO_OFF_US > SERVO_MAX_PULSE_US || \
    SERVO_ON_US < SERVO_MIN_PULSE_US || SERVO_ON_US > SERVO_MAX_PULSE_US
#error SG90 endpoint pulse width is out of range
#endif

static enum { SERVO_IDLE, SERVO_POWERING, SERVO_MOVING } phase;
static u32 phaseStarted;
static u8 target;
static bool completed;

static void output_low(GPIO_PinTypeDef pin)
{
    gpio_write(pin, 0);
    gpio_set_func(pin, AS_GPIO);
    gpio_set_input_en(pin, 0);
    gpio_set_output_en(pin, 1);
}

static void power_off(void)
{
    pwm_stop(PWM0_ID);
    output_low(SERVO_PWM_PIN);
    output_low(SERVO_POWER_PIN);
}

void servo_init(void)
{
    power_off();
    phase = SERVO_IDLE;
    completed = FALSE;
}

static void start_pwm(void)
{
    pwm_stop(PWM0_ID);
    pwm_set_clk(CLOCK_SYS_CLOCK_HZ, SERVO_PWM_CLOCK_HZ);
    pwm_set_mode(PWM0_ID, PWM_NORMAL_MODE);
    pwm_set_cycle_and_duty(PWM0_ID, SERVO_PERIOD_US, target ? SERVO_ON_US : SERVO_OFF_US);
    gpio_set_func(SERVO_PWM_PIN, AS_PWM0);
    pwm_start(PWM0_ID);
    phaseStarted = clock_time();
    phase = SERVO_MOVING;
}

void servo_request(bool on)
{
    target = on;
    if (phase == SERVO_IDLE) {
        gpio_write(SERVO_POWER_PIN, 1);
        phaseStarted = clock_time();
        phase = SERVO_POWERING;
    } else if (phase == SERVO_MOVING) {
        pwm_set_cycle_and_duty(PWM0_ID, SERVO_PERIOD_US, target ? SERVO_ON_US : SERVO_OFF_US);
        phaseStarted = clock_time();
    }
}

bool servo_busy(void)
{
    return phase != SERVO_IDLE;
}

bool servo_take_completion(u8 *on)
{
    if (phase == SERVO_POWERING && clock_time_exceed(phaseStarted, SERVO_POWER_SETTLE_MS * 1000u)) {
        start_pwm();
    } else if (phase == SERVO_MOVING && clock_time_exceed(phaseStarted, SERVO_MOVE_MS * 1000u)) {
        power_off();
        phase = SERVO_IDLE;
        completed = TRUE;
    }
    if (!completed) {
        return FALSE;
    }
    *on = target;
    completed = FALSE;
    return TRUE;
}
