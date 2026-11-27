#ifndef SRC_HAL_BUTTON_H_
#define SRC_HAL_BUTTON_H_

#define MAX_BUTTON_MULTI_PRESSED    5

enum {
    APP_STATE_NORMAL,
    APP_STATE_RELEASE,
    APP_FACTORY_NEW_SET_CHECK,
    APP_FACTORY_NEW_DOING
};

typedef struct {
    uint8_t     ctn;
    uint32_t    pressed_time;
    uint32_t    released_time;
    uint8_t     state;
} button_t;

/* 按键事件：HAL 只做电平识别与手势判定，具体业务由上层注册的回调决定 */
typedef enum {
    HAL_BTN_EVENT_PRESS = 0,        /* 按下瞬间（用于快轮询窗口 / Identify） */
    HAL_BTN_EVENT_SINGLE_CLICK,
    HAL_BTN_EVENT_DOUBLE_CLICK,
    HAL_BTN_EVENT_TRIPLE_CLICK,
    HAL_BTN_EVENT_QUADRUPLE_CLICK,
    HAL_BTN_EVENT_LONG_PRESS,       /* 按住 5 s */
} hal_button_event_t;

typedef void (*hal_button_cb_t)(hal_button_event_t event);

void hal_button_init(hal_button_cb_t cb);
void hal_button_scan(void);
u8   hal_button_is_busy(void);

#endif /* SRC_HAL_BUTTON_H_ */
