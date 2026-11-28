/********************************************************************************************************
 * @file    app_cfg.h
 *
 * @brief   This is the header file for app_cfg
 *
 * @author  Zigbee Group
 * @date    2021
 *
 * @par     Copyright (c) 2021, Telink Semiconductor (Shanghai) Co., Ltd. ("TELINK")
 *			All rights reserved.
 *
 *          Licensed under the Apache License, Version 2.0 (the "License");
 *          you may not use this file except in compliance with the License.
 *          You may obtain a copy of the License at
 *
 *              http://www.apache.org/licenses/LICENSE-2.0
 *
 *          Unless required by applicable law or agreed to in writing, software
 *          distributed under the License is distributed on an "AS IS" BASIS,
 *          WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *          See the License for the specific language governing permissions and
 *          limitations under the License.
 *
 *******************************************************************************************************/

#pragma once

#include "app_types.h"

#define ON  1
#define OFF 0

#ifndef MCU_CORE_8258
#define MCU_CORE_8258 1
#endif

/* Bits 11 through 26. Build with a narrower mask if the network is fixed. */
#ifndef APP_ZIGBEE_CHANNEL_MASK
#define APP_ZIGBEE_CHANNEL_MASK 0x07FFF800u
#endif

#define CLOCK_SYS_CLOCK_HZ 48000000
#define UART_PRINTF_MODE OFF
#define USB_PRINTF_MODE OFF
#define APP_LOG_VERBOSE OFF
#define DEBUG_PM OFF
#define PM_ENABLE ON
#define PA_ENABLE OFF
#define TOUCHLINK_SUPPORT OFF
#define FIND_AND_BIND_SUPPORT OFF
#define VOLTAGE_DETECT_ENABLE OFF
#define VOLTAGE_DETECT_ADC_PIN GPIO_PD3
#define MODULE_WATCHDOG_ENABLE OFF
#define MODULE_UART_ENABLE OFF

#define ZCL_BASIC_MFG_NAME {8,'X','i','a','o','N','i','a','n'}
#define ZCL_BASIC_MODEL_ID {12,'S','e','r','v','o','F','l','i','p','_','0','1'}
#define ZCL_ON_OFF_SUPPORT ON
#define ZCL_LEVEL_CTRL_SUPPORT OFF
#define ZCL_GROUP_SUPPORT OFF
#define ZCL_POWER_CFG_SUPPORT OFF
#define ZCL_POLL_CTRL_SUPPORT OFF
#define ZCL_OTA_SUPPORT OFF

#include "version_cfg.h"
#if CHIP_TYPE == TLSR_8258_1M
#define FLASH_CAP_SIZE_1M 1
#endif
#include "board_8258_servo.h"
#include "stack_cfg.h"

typedef enum {
    EV_POLL_ED_DETECT,
    EV_POLL_HCI,
    EV_POLL_IDLE,
    EV_POLL_MAX,
} ev_poll_e;
