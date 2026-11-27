#pragma once

#include "hal/hal_button.h"

typedef struct {
    button_t button[MAX_BUTTON_NUM];
    u8 keyPressed;
} app_ctx_t;

extern app_ctx_t g_appCtx;
