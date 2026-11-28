#include "tl_common.h"
#include "zb_api.h"
#include "hal_led.h"

static led_mode_t currentMode;
static bool phase;
static ev_timer_event_t *blinkTimer;

static u16 blink_interval(led_mode_t mode)
{
    if (mode == LED_MODE_SLOW) {
        return 500;
    }
    if (mode == LED_MODE_OTA) {
        return 200;
    }
    return mode == LED_MODE_FAST ? 100 : 0;
}

static int32_t blink(void *arg)
{
    (void)arg;
    u16 interval = blink_interval(currentMode);
    if (!interval) {
        blinkTimer = NULL;
        return -1;
    }
    phase = !phase;
    gpio_write(LED1, phase);
    return interval;
}

void led_init(void)
{
    gpio_write(LED1, phase);
    gpio_set_func(LED1, AS_GPIO);
    gpio_set_input_en(LED1, 0);
    gpio_set_output_en(LED1, 1);
    led_set_mode(currentMode);
}

void led_set_mode(led_mode_t mode)
{
    u16 interval = blink_interval(mode);
    if (mode == currentMode && (!interval || blinkTimer)) {
        return;
    }

    if (blinkTimer) {
        TL_ZB_TIMER_CANCEL(&blinkTimer);
        blinkTimer = NULL;
    }

    currentMode = mode;
    phase = mode != LED_MODE_OFF;
    gpio_write(LED1, phase);
    if (interval) {
        blinkTimer = TL_ZB_TIMER_SCHEDULE(blink, NULL, interval);
    }
}
