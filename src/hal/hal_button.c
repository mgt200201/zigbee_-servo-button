#include "tl_common.h"
#include "hal_button.h"

/*********************************************************************
 * 按键 HAL —— 只负责 GPIO 电平、20 ms 去抖、单击/双击/长按判定，
 * 通过回调把事件抛给上层，不包含任何配网/上报等业务逻辑。
 *********************************************************************/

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

static button_t buttons[MAX_BUTTON_NUM];
static u8 keyPressed;
static hal_button_cb_t s_eventCb = NULL;

/* 按键扫描的边沿/去抖状态。
 * 必须和 按键状态一起在初始化时复位：
 * 深度休眠唤醒会重跑 main() -> user_init() -> hal_button_init()，
 * 若只清按键状态而保留这里的 stable，按键一直按住时没有新的边沿，
 * 按下事件就再也不会产生（长按偶发失效的根源）。 */
static uint8_t  s_rawLast = 1;
static uint8_t  s_stable  = 1;
static uint32_t s_tChange = 0;

static void buttonDispatch(hal_button_event_t event)
{
    if (s_eventCb) {
        s_eventCb(event);
    }
}

/*********************************************************************
 * @fn      hal_button_init
 *
 * @brief   按键 GPIO 初始化（PB6 上拉输入，按下接地）并注册事件回调
 *
 *          SDK 的 kb_scan_key() 只读引脚，不会配置方向/上拉，
 *          必须由应用显式配置，否则按键永远读不到。
 */
void hal_button_init(hal_button_cb_t cb)
{
    s_eventCb = cb;

    gpio_set_func(BUTTON, AS_GPIO);
    gpio_set_output_en(BUTTON, 0);
    gpio_set_input_en(BUTTON, 1);
    /* 板上没有外部上拉电阻，必须开芯片内部上拉（10K），否则引脚浮空 */
    gpio_setup_up_down_resistor(BUTTON, PM_PIN_PULLUP_10K);

    for (u8 i = 0; i < MAX_BUTTON_NUM; i++) {
        buttons[i].ctn = 0;
        buttons[i].state = APP_STATE_NORMAL;
    }

    /* 与扫描状态一起复位，保证每次（含休眠唤醒后的）初始化都能重新识别
     * 当前按键电平 */
    keyPressed = 0;
    s_rawLast = 1;
    s_stable  = 1;
    s_tChange = clock_time();

#if UART_PRINTF_MODE
    sleep_us(200);                      /* 等内部上拉把引脚拉稳 */
    printf("button init: PB6 level = %d (1 = released)\r\n", gpio_read(BUTTON) ? 1 : 0);
#endif
}

static void buttonKeepPressed(u8 btNum)
{
    buttons[btNum-1].state = APP_FACTORY_NEW_DOING;
    buttons[btNum-1].ctn = 0;

    if (btNum == VK_SW1) {
        buttonDispatch(HAL_BTN_EVENT_LONG_PRESS);
    }
}

static void buttonCheckCommand(uint8_t btNum)
{
    buttons[btNum-1].state = APP_STATE_NORMAL;

    switch (buttons[btNum-1].ctn) {
        case 1:  buttonDispatch(HAL_BTN_EVENT_SINGLE_CLICK);    break;
        case 2:  buttonDispatch(HAL_BTN_EVENT_DOUBLE_CLICK);    break;
        case 3:  buttonDispatch(HAL_BTN_EVENT_TRIPLE_CLICK);    break;
        case 4:  buttonDispatch(HAL_BTN_EVENT_QUADRUPLE_CLICK); break;
        default: break;
    }

    buttons[btNum-1].ctn = 0;
}

/*********************************************************************
 * @fn      buttonScan
 *
 * @brief   自实现的按键扫描（20 ms 去抖），不使用 SDK 的 kb_scan_key()
 *
 *          SDK 的键盘驱动在本工程（KB_DRIVE_PINS = {NULL}）下扫描不到
 *          单键电平变化，这里直接用 gpio_read 做边沿检测。
 */
static void buttonScan(void)
{
    uint8_t raw = gpio_read(BUTTON) ? 1 : 0;

    if (raw != s_rawLast) {             /* 电平变化：重新计时 */
        s_rawLast = raw;
        s_tChange = clock_time();
        return;
    }

    if (raw == s_stable || !clock_time_exceed(s_tChange, 20 * 1000)) {
        return;                         /* 还没稳定 20 ms */
    }

    s_stable = raw;

    if (s_stable == 0) {                /* 按下 */
        keyPressed = 1;
        buttons[0].pressed_time = clock_time();
        buttons[0].state = APP_FACTORY_NEW_SET_CHECK;
        buttons[0].ctn++;

        /* 按下事件交给上层：开快轮询窗口 + 上报 Identify */
        buttonDispatch(HAL_BTN_EVENT_PRESS);

#if UART_PRINTF_MODE
        printf("KEY down\r\n");
#endif
    } else {                            /* 松开 */
        keyPressed = 0;

        /* 松手和"按满 5 s"的判定可能落在同一轮扫描里：
         * 原来的写法一松手就把状态改成 RELEASE，随后的长按检查被跳过，
         * 结果按满 5 s 但刚好在松手瞬间被判成长按失效。
         * 这里在松手分支先补判一次。 */
        if (buttons[0].state == APP_FACTORY_NEW_SET_CHECK &&
            clock_time_exceed(buttons[0].pressed_time, 5000000u)) {
            buttonKeepPressed(VK_SW1);
        } else {
            buttons[0].released_time = clock_time();
            buttons[0].state = APP_STATE_RELEASE;
        }
#if UART_PRINTF_MODE
        printf("KEY up\r\n");
#endif
    }
}

void hal_button_scan(void)
{
    buttonScan();

    for (uint8_t i = 0; i < MAX_BUTTON_NUM; i++) {
        if (buttons[i].state == APP_FACTORY_NEW_SET_CHECK) {
            if (clock_time_exceed(buttons[i].pressed_time, 5000000u)) {
                buttonKeepPressed(i+1);
            }
        }

        if (buttons[i].state == APP_STATE_RELEASE) {
            if (clock_time_exceed(buttons[i].released_time, 250000u)) {
                buttonCheckCommand(i+1);
            }
        }
    }

#if UART_PRINTF_MODE && APP_LOG_VERBOSE
    /* 每 3 s 打印一次按键引脚原始电平：1 = 松开（上拉），0 = 按下（接地）
     * 用于区分“按键没被扫描到”和“按键硬件没接好”
     * 高频打印会显著增加功耗，由 APP_LOG_VERBOSE 控制 */
    {
        static uint32_t tRaw = 0;
        if (clock_time_exceed(tRaw, 3000 * 1000)) {
            tRaw = clock_time();
            printf("PB6 raw level = %d\r\n", gpio_read(BUTTON) ? 1 : 0);
        }
    }
#endif
}

u8 hal_button_is_busy(void)
{
    if (keyPressed) {
        return true;
    }

    /* 引脚当前是低电平也不能睡：被按键 pad 唤醒后要先跑完 20 ms 去抖，
     * 否则按下瞬间就会再次休眠，短按会被漏掉。 */
    if (!gpio_read(BUTTON)) {
        return true;
    }

    for (uint8_t i = 0; i < MAX_BUTTON_NUM; i++) {
        if (buttons[i].ctn) return true;
    }

    return false;
}
