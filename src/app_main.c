#include "tl_common.h"
#include "zb_api.h"
#include "app_main.h"
#include "hal/hal_battery.h"
#include "hal/hal_button.h"
#include "hal/hal_led.h"
#include "svc/svc_pm.h"
#include "svc/svc_servo.h"
#include "zb/zb_cluster.h"
#include "zb/zb_network.h"

#define BATTERY_REPORT_INTERVAL_MS (60 * 60 * 1000)
#define BATTERY_REPORT_RETRY_MS 2000

static ev_timer_event_t *batteryTimer;
static u8 batteryReportAttempts;

static int32_t report_battery(void *arg)
{
    (void)arg;
    if (zb_network_is_resetting() || !zb_isDeviceJoinedNwk()) {
        batteryTimer = NULL;
        return -1;
    }
    if (svc_servo_busy() || zb_network_ota_active()) {
        return BATTERY_REPORT_RETRY_MS;
    }

    u16 millivolts = battery_read_mv();
    if (millivolts && !zb_cluster_report_battery(millivolts) && ++batteryReportAttempts < 3) {
        return BATTERY_REPORT_RETRY_MS;
    }
    batteryReportAttempts = 0;
    return BATTERY_REPORT_INTERVAL_MS;
}

void app_schedule_battery_report(void)
{
    if (batteryTimer) {
        TL_ZB_TIMER_CANCEL(&batteryTimer);
    }
    batteryReportAttempts = 0;
    batteryTimer = TL_ZB_TIMER_SCHEDULE(report_battery, NULL, 1000);
}

void app_servo_command(app_servo_command_t command)
{
    if (zb_network_is_resetting()) {
        return;
    }
    bool on = command == APP_SERVO_TOGGLE ? !svc_servo_target() : command == APP_SERVO_ON;
    if (svc_servo_request(on)) {
        zb_cluster_report_position();
    }
}

void app_refresh_led(void)
{
    if (!zb_network_is_resetting() && zb_network_ota_active()) {
        led_set_mode(LED_MODE_OTA);
        return;
    }
    switch (zb_network_state()) {
    case ZB_NETWORK_RESETTING:
        led_set_mode(LED_MODE_ON);
        break;
    case ZB_NETWORK_COMMISSIONING:
        led_set_mode(LED_MODE_SLOW);
        break;
    case ZB_NETWORK_REJOINING:
        led_set_mode(LED_MODE_FAST);
        break;
    default:
        led_set_mode(zb_cluster_is_identifying() ? LED_MODE_SLOW : LED_MODE_OFF);
        break;
    }
}

static void button_event(hal_button_event_t event)
{
    switch (event) {
    case HAL_BTN_EVENT_PRESS:
        if (zb_isDeviceJoinedNwk()) {
            zb_network_fast_poll();
        }
        break;
    case HAL_BTN_EVENT_SINGLE_CLICK:
        zb_cluster_send_identify();
        app_servo_command(APP_SERVO_TOGGLE);
        break;
    case HAL_BTN_EVENT_DOUBLE_CLICK:
        zb_network_request_join();
        break;
    case HAL_BTN_EVENT_LONG_PRESS:
        zb_network_factory_reset();
        break;
    default:
        break;
    }
}

static void app_task(void)
{
    hal_button_scan();
    if (zb_network_is_resetting()) {
        return;
    }

    if (svc_servo_poll()) {
        zb_cluster_set_position(svc_servo_position());
    }
    zb_cluster_poll();
    svc_pm_poll(svc_servo_busy() || hal_button_is_busy() || zb_network_keeps_awake());
}

void user_init(bool isRetention)
{
    svc_servo_init();
    led_init();
    svc_pm_init();
    if (isRetention) {
        mac_phyReconfig();
        return;
    }

    hal_button_init(button_event);
    zb_network_stack_init();
    svc_servo_restore();
    af_simple_descriptor_t *endpoint = zb_cluster_init(svc_servo_position());

    ev_on_poll(EV_POLL_IDLE, app_task);
    zb_network_start(endpoint);
}
