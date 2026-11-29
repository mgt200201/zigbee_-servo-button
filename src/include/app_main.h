#pragma once

typedef enum {
    APP_SERVO_OFF,
    APP_SERVO_ON,
    APP_SERVO_TOGGLE,
} app_servo_command_t;

void app_servo_command(app_servo_command_t command);
void app_refresh_led(void);
void app_schedule_battery_report(void);
