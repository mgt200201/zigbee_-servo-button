#pragma once

/* Mechanical switch: U5.4 -> TPS22917 ON, U5.22 -> H3.1. */
#define SERVO_POWER_PIN         GPIO_PA1
#define SERVO_PWM_PIN           GPIO_PC2

#define PA1_FUNC                AS_GPIO
#define PA1_DATA_OUT            0
#define PA1_OUTPUT_ENABLE       1
#define PA1_INPUT_ENABLE        0
#define PULL_WAKEUP_SRC_PA1     PM_PIN_PULLDOWN_100K

#define PC2_FUNC                AS_GPIO
#define PC2_DATA_OUT            0
#define PC2_OUTPUT_ENABLE       1
#define PC2_INPUT_ENABLE        0
#define PULL_WAKEUP_SRC_PC2     PM_PIN_PULLDOWN_100K

#define BUTTON                  GPIO_PB6
#define BUTTON1                 BUTTON
#define MAX_BUTTON_NUM          1
#define PB6_FUNC                AS_GPIO
#define PB6_OUTPUT_ENABLE       0
#define PB6_INPUT_ENABLE        1
#define PULL_WAKEUP_SRC_PB6     PM_PIN_PULLUP_10K
#define PM_WAKEUP_LEVEL         PM_WAKEUP_LEVEL_LOW
enum { VK_SW1 = 1 };
#define KB_MAP_NORMAL           {{VK_SW1}}
#define KB_MAP_NUM              KB_MAP_NORMAL
#define KB_MAP_FN               KB_MAP_NORMAL
#define KB_DRIVE_PINS           {NULL}
#define KB_SCAN_PINS            {BUTTON1}

#define LED1                    GPIO_PD4
#define PD4_FUNC                AS_GPIO
#define PD4_DATA_OUT            0
#define PD4_OUTPUT_ENABLE       1
#define PD4_INPUT_ENABLE        0

/* VBAT mode briefly drives this unused ADC-capable pad high to sample VDD. */
#define BATTERY_ADC_PIN         GPIO_PB4
#define BATTERY_EMPTY_MV        2200
#define BATTERY_FULL_MV         3100

#if UART_PRINTF_MODE
#define DEBUG_INFO_TX_PIN       UART_TX_PB1
#define BAUDRATE                115200
#endif

/* SG90 positions based on the 500 to 2500 us reference range for 0 to 180 degrees. */
#define SERVO_PERIOD_US         20000
#define SERVO_OFF_US            500   /* Nominal 0 degrees. */
#define SERVO_ON_US             944   /* Nominal 40 degrees. */
#define SERVO_POWER_SETTLE_MS   60
#define SERVO_MOVE_MS           850
