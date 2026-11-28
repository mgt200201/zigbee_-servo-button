#pragma once

typedef enum {
    LED_MODE_OFF,
    LED_MODE_ON,
    LED_MODE_SLOW,
    LED_MODE_FAST,
    LED_MODE_OTA,
} led_mode_t;

void led_init(void);
void led_set_mode(led_mode_t mode);
