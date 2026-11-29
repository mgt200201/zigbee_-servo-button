#include "tl_common.h"
#include "hal_battery.h"

u16 battery_read_mv(void)
{
    /* Only drive a pad that follows both internal pulls. */
    gpio_set_func(BATTERY_ADC_PIN, AS_GPIO);
    gpio_set_output_en(BATTERY_ADC_PIN, 0);
    gpio_set_input_en(BATTERY_ADC_PIN, 1);
    gpio_setup_up_down_resistor(BATTERY_ADC_PIN, PM_PIN_PULLDOWN_100K);
    sleep_us(100);
    bool pulledLow = !gpio_read(BATTERY_ADC_PIN);
    gpio_setup_up_down_resistor(BATTERY_ADC_PIN, PM_PIN_PULLUP_10K);
    sleep_us(100);
    bool pulledHigh = gpio_read(BATTERY_ADC_PIN) != 0;
    gpio_setup_up_down_resistor(BATTERY_ADC_PIN, PM_PIN_UP_DOWN_FLOAT);
    gpio_set_input_en(BATTERY_ADC_PIN, 0);
    if (!pulledLow || !pulledHigh) {
        return 0;
    }

    drv_adc_init();
    drv_adc_mode_pin_set(DRV_ADC_VBAT_MODE, BATTERY_ADC_PIN);
    drv_adc_enable(TRUE);
    u16 millivolts = drv_get_adc_data();
    drv_adc_enable(FALSE);
    gpio_set_output_en(BATTERY_ADC_PIN, 0);

    return millivolts >= 1800 && millivolts <= 3600 ? millivolts : 0;
}
