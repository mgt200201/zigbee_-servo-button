#include "tl_common.h"
#include "zb_api.h"
#include "zcl_include.h"
#include "app_main.h"
#include "hal/hal_servo.h"

#define APP_ENDPOINT 1
#define COORDINATOR_ENDPOINT 1
#define POLL_IDLE_MS 1000
#define POLL_FAST_MS 250
#define POLL_FAST_WINDOW_MS 30000
#define COMMISSION_WINDOW_MS 180000
#define COMMISSION_RETRY_MS 4000
#define REJOIN_RETRY_MS 10000
#define REJOIN_MAX_ATTEMPTS 3
#define APP_NV_POSITION 0x2E

app_ctx_t g_appCtx;

static u8 currentPosition;
static bool positionKnown;
static bool requestedPosition;
static bool resetPending;
static bool commissioning;
static u8 rejoinAttempts;
static u32 ledTick;
static u16 identifyTime;
static u32 identifyTick;
static u8 reportAttempts;
static ev_timer_event_t *reportTimer;
static ev_timer_event_t *commissionTimer;
static ev_timer_event_t *retryTimer;
static ev_timer_event_t *pollTimer;

static const u16 serverClusters[] = {
    ZCL_CLUSTER_GEN_BASIC, ZCL_CLUSTER_GEN_IDENTIFY, ZCL_CLUSTER_GEN_ON_OFF,
};

static af_simple_descriptor_t endpoint = {
    HA_PROFILE_ID, HA_DEV_ONOFF_OUTPUT, APP_ENDPOINT, 1, 0,
    sizeof(serverClusters) / sizeof(serverClusters[0]), 0, (u16 *)serverClusters, NULL,
};

static u8 zclVersion = 3;
static u8 powerSource = POWER_SOURCE_BATTERY;
static const u8 manufacturer[] = ZCL_BASIC_MFG_NAME;
static const u8 model[] = ZCL_BASIC_MODEL_ID;
static const u8 firmwareVersion[] = ZCL_BASIC_SW_BUILD_ID;
static u16 clusterRevision = 1;

static const zclAttrInfo_t basicAttrs[] = {
    {ZCL_ATTRID_BASIC_ZCL_VER, ZCL_DATA_TYPE_UINT8, ACCESS_CONTROL_READ, &zclVersion},
    {ZCL_ATTRID_BASIC_MFR_NAME, ZCL_DATA_TYPE_CHAR_STR, ACCESS_CONTROL_READ, (u8 *)manufacturer},
    {ZCL_ATTRID_BASIC_MODEL_ID, ZCL_DATA_TYPE_CHAR_STR, ACCESS_CONTROL_READ, (u8 *)model},
    {ZCL_ATTRID_BASIC_POWER_SOURCE, ZCL_DATA_TYPE_ENUM8, ACCESS_CONTROL_READ, &powerSource},
    {ZCL_ATTRID_BASIC_SW_BUILD_ID, ZCL_DATA_TYPE_CHAR_STR, ACCESS_CONTROL_READ, (u8 *)firmwareVersion},
    {ZCL_ATTRID_GLOBAL_CLUSTER_REVISION, ZCL_DATA_TYPE_UINT16, ACCESS_CONTROL_READ, (u8 *)&clusterRevision},
};

static const zclAttrInfo_t identifyAttrs[] = {
    {ZCL_ATTRID_IDENTIFY_TIME, ZCL_DATA_TYPE_UINT16, ACCESS_CONTROL_READ | ACCESS_CONTROL_WRITE, (u8 *)&identifyTime},
    {ZCL_ATTRID_GLOBAL_CLUSTER_REVISION, ZCL_DATA_TYPE_UINT16, ACCESS_CONTROL_READ, (u8 *)&clusterRevision},
};

static const zclAttrInfo_t switchAttrs[] = {
    {ZCL_ATTRID_ONOFF, ZCL_DATA_TYPE_BOOLEAN, ACCESS_CONTROL_READ | ACCESS_CONTROL_REPORTABLE, &currentPosition},
    {ZCL_ATTRID_GLOBAL_CLUSTER_REVISION, ZCL_DATA_TYPE_UINT16, ACCESS_CONTROL_READ, (u8 *)&clusterRevision},
};

static bdb_commissionSetting_t commissionSettings = {
    .linkKey.tcLinkKey.keyType = SS_GLOBAL_LINK_KEY,
    .linkKey.tcLinkKey.key = (u8 *)tcLinkKeyCentralDefault,
    .linkKey.distributeLinkKey.keyType = MASTER_KEY,
    .linkKey.distributeLinkKey.key = (u8 *)linkKeyDistributedMaster,
    .touchlinkEnable = 0,
};

static u8 installCodeKey[16];

static int32_t report_position(void *arg)
{
    (void)arg;
    if (!zb_isDeviceJoinedNwk()) {
        reportTimer = NULL;
        return -1;
    }

    epInfo_t destination;
    TL_SETSTRUCTCONTENT(destination, 0);
    destination.dstAddrMode = APS_SHORT_DSTADDR_WITHEP;
    destination.dstAddr.shortAddr = 0x0000;
    destination.dstEp = COORDINATOR_ENDPOINT;
    destination.profileId = HA_PROFILE_ID;

    status_t status = zcl_sendReportCmd(APP_ENDPOINT, &destination, TRUE, ZCL_FRAME_SERVER_CLIENT_DIR,
        ZCL_CLUSTER_GEN_ON_OFF, ZCL_ATTRID_ONOFF, ZCL_DATA_TYPE_BOOLEAN, &currentPosition);
    if (status != ZCL_STA_SUCCESS && ++reportAttempts < 3) {
        return 250;
    }
    reportTimer = NULL;
    return -1;
}

static void mark_report(void)
{
    if (zb_isDeviceJoinedNwk() && !reportTimer) {
        reportAttempts = 0;
        reportTimer = TL_ZB_TIMER_SCHEDULE(report_position, NULL, 30);
    }
}

static void request_position(bool on)
{
    if (resetPending) {
        return;
    }
    if (servo_busy() && on == requestedPosition) {
        return;
    }
    if (!servo_busy() && positionKnown && on == currentPosition) {
        mark_report();
        return;
    }
    requestedPosition = on;
    servo_request(on);
}

static status_t identify_command(zclIncomingAddrInfo_t *address, u8 command, void *payload)
{
    if (address->dirCluster != ZCL_FRAME_CLIENT_SERVER_DIR) {
        return ZCL_STA_UNSUP_CLUSTER_COMMAND;
    }
    if (command == ZCL_CMD_IDENTIFY) {
        identifyTime = ((zcl_identify_cmdPayload_t *)payload)->identify.identifyTime;
        identifyTick = clock_time();
        if (!commissioning) {
            gpio_write(LED1, identifyTime != 0);
        }
        return ZCL_STA_SUCCESS;
    }
    return command == ZCL_CMD_IDENTIFY_QUERY ? ZCL_STA_SUCCESS : ZCL_STA_UNSUP_CLUSTER_COMMAND;
}

static status_t switch_command(zclIncoming_t *command)
{
    if (command->addrInfo.dirCluster != ZCL_FRAME_CLIENT_SERVER_DIR) {
        return ZCL_STA_UNSUP_CLUSTER_COMMAND;
    }
    if (command->dataLen != 0) {
        return ZCL_STA_MALFORMED_COMMAND;
    }
    if (resetPending) {
        return ZCL_STA_ACTION_DENIED;
    }
    switch (command->hdr.cmd) {
    case ZCL_CMD_ONOFF_OFF:
        request_position(FALSE);
        return ZCL_STA_SUCCESS;
    case ZCL_CMD_ONOFF_ON:
        request_position(TRUE);
        return ZCL_STA_SUCCESS;
    case ZCL_CMD_ONOFF_TOGGLE:
        request_position(!requestedPosition);
        return ZCL_STA_SUCCESS;
    default:
        return ZCL_STA_UNSUP_CLUSTER_COMMAND;
    }
}

static int32_t end_fast_poll(void *arg)
{
    (void)arg;
    pollTimer = NULL;
    zb_setPollRate(POLL_IDLE_MS);
    return -1;
}

static void fast_poll(void)
{
    if (pollTimer) {
        TL_ZB_TIMER_CANCEL(&pollTimer);
    }
    pollTimer = TL_ZB_TIMER_SCHEDULE(end_fast_poll, NULL, POLL_FAST_WINDOW_MS);
    zb_setPollRate(pollTimer ? POLL_FAST_MS : POLL_IDLE_MS);
}

static void stop_commissioning(void)
{
    commissioning = FALSE;
    if (commissionTimer) {
        TL_ZB_TIMER_CANCEL(&commissionTimer);
    }
    if (retryTimer) {
        TL_ZB_TIMER_CANCEL(&retryTimer);
    }
    gpio_write(LED1, 0);
}

static int32_t stop_commissioning_timer(void *arg)
{
    (void)arg;
    commissionTimer = NULL;
    stop_commissioning();
    return -1;
}

static int32_t attempt_join(void *arg)
{
    (void)arg;
    retryTimer = NULL;
    if (resetPending || zb_isDeviceJoinedNwk()) {
        return -1;
    }
    if (!bdb_isIdle()) {
        retryTimer = TL_ZB_TIMER_SCHEDULE(attempt_join, NULL, 500);
    } else if (commissioning && zb_isDeviceFactoryNew()) {
        bdb_networkSteerStart();
    } else if (!zb_isDeviceFactoryNew() && rejoinAttempts < REJOIN_MAX_ATTEMPTS) {
        ++rejoinAttempts;
        zb_rejoinReq(APP_ZIGBEE_CHANNEL_MASK, g_bdbAttrs.scanDuration);
    }
    return -1;
}

static void schedule_join(u32 delayMs)
{
    if (!retryTimer && !resetPending) {
        retryTimer = TL_ZB_TIMER_SCHEDULE(attempt_join, NULL, delayMs);
    }
}

static void start_commissioning(void)
{
    stop_commissioning();
    commissionTimer = TL_ZB_TIMER_SCHEDULE(stop_commissioning_timer, NULL, COMMISSION_WINDOW_MS);
    commissioning = commissionTimer != NULL;
    if (commissioning) {
        ledTick = clock_time();
        gpio_write(LED1, 1);
        schedule_join(500 + zb_random() % 1000);
    }
}

static void joined(void)
{
    stop_commissioning();
    rejoinAttempts = 0;
    fast_poll();
    mark_report();
}

static void bdb_initialized(u8 status, u8 hasNetwork)
{
    if (status == BDB_INIT_STATUS_SUCCESS && hasNetwork) {
        joined();
    } else if (zb_isDeviceFactoryNew()) {
        start_commissioning();
    } else {
        schedule_join(1000);
    }
}

static void bdb_result(u8 status, void *arg)
{
    (void)arg;
    switch (status) {
    case BDB_COMMISSION_STA_SUCCESS:
        if (zb_isDeviceJoinedNwk()) {
            joined();
        }
        break;
    case BDB_COMMISSION_STA_NO_NETWORK:
    case BDB_COMMISSION_STA_TARGET_FAILURE:
    case BDB_COMMISSION_STA_TCLK_EX_FAILURE:
        if (commissioning) {
            schedule_join(COMMISSION_RETRY_MS);
        }
        break;
    case BDB_COMMISSION_STA_PARENT_LOST:
        rejoinAttempts = 0;
        schedule_join(1000);
        break;
    case BDB_COMMISSION_STA_REJOIN_FAILURE:
        if (rejoinAttempts < REJOIN_MAX_ATTEMPTS) {
            schedule_join(REJOIN_RETRY_MS);
        }
        break;
    default:
        break;
    }
}

static bdb_appCb_t bdbCallbacks = {bdb_initialized, bdb_result, NULL, NULL};

static void leave_confirm(nlme_leave_cnf_t *confirmation)
{
    if (resetPending && confirmation->status == SUCCESS) {
        zb_deviceFactoryNewSet(TRUE);
        zb_resetDevice();
    }
}

static void leave_indication(nlme_leave_ind_t *indication)
{
    if (!indication->rejoin && zb_isDeviceFactoryNew()) {
        servo_init();
        zb_resetDevice();
    }
}

static const zdo_appIndCb_t zdoCallbacks = {
    bdb_zdoStartDevCnf, NULL, NULL, leave_indication, leave_confirm,
    NULL, NULL, NULL, NULL, NULL,
};

static void button_event(hal_button_event_t event)
{
    switch (event) {
    case HAL_BTN_EVENT_PRESS:
        if (zb_isDeviceJoinedNwk()) {
            fast_poll();
        }
        break;
    case HAL_BTN_EVENT_SINGLE_CLICK:
        request_position(!requestedPosition);
        break;
    case HAL_BTN_EVENT_DOUBLE_CLICK:
        if (zb_isDeviceFactoryNew()) {
            start_commissioning();
        } else if (!zb_isDeviceJoinedNwk()) {
            rejoinAttempts = 0;
            schedule_join(1);
        } else {
            fast_poll();
        }
        break;
    case HAL_BTN_EVENT_LONG_PRESS:
        servo_init();
        stop_commissioning();
        resetPending = TRUE;
        break;
    default:
        break;
    }
}

static int32_t reset_fallback(void *arg)
{
    (void)arg;
    zb_factoryReset();
    zb_resetDevice();
    return -1;
}

static void app_task(void)
{
    static bool resetStarted;
    u8 position;
    hal_button_scan();

    if (resetPending) {
        if (!resetStarted && gpio_read(BUTTON)) {
            resetStarted = TRUE;
            TL_ZB_TIMER_SCHEDULE(reset_fallback, NULL, 2000);
            zb_resetDevice2FN();
        }
        return;
    }

    if (servo_take_completion(&position)) {
        if (!positionKnown || position != currentPosition) {
            currentPosition = position;
            positionKnown = TRUE;
            nv_flashWriteNew(1, NV_MODULE_APP, APP_NV_POSITION, sizeof(currentPosition), &currentPosition);
        }
        mark_report();
    }

    if ((commissioning || identifyTime) && clock_time_exceed(ledTick, 500000u)) {
        ledTick = clock_time();
        gpio_write(LED1, !gpio_read(LED1));
    }
    if (identifyTime && clock_time_exceed(identifyTick, 1000000u)) {
        identifyTick = clock_time();
        if (--identifyTime == 0 && !commissioning) {
            gpio_write(LED1, 0);
        }
    }

    if (!servo_busy() && !hal_button_is_busy() && !commissioning && !identifyTime && bdb_isIdle()) {
        drv_pm_lowPowerEnter();
    }
}

void user_init(bool isRetention)
{
    static drv_pm_pinCfg_t buttonWake = {BUTTON, PM_WAKEUP_LEVEL};

    /* Both pins stay low before hardware initialization and on retention wake. */
    servo_init();
    drv_pm_wakeupPinConfig(&buttonWake, 1);
    if (isRetention) {
        mac_phyReconfig();
        return;
    }

    hal_button_init(button_event);
    gpio_write(LED1, 0);
    gpio_set_func(LED1, AS_GPIO);
    gpio_set_output_en(LED1, 1);

    zb_init();
    zb_zdoCbRegister((zdo_appIndCb_t *)&zdoCallbacks);
    zb_apsChannelMaskSet(APP_ZIGBEE_CHANNEL_MASK);
    af_powerDescPowerModeUpdate(POWER_MODE_RECEIVER_COMES_PERIODICALLY);

    u8 stored;
    if (nv_flashReadNew(1, NV_MODULE_APP, APP_NV_POSITION, sizeof(stored), &stored) == NV_SUCC && stored <= 1) {
        positionKnown = TRUE;
        currentPosition = stored;
        requestedPosition = stored;
    }

    zcl_init(NULL);
    af_endpointRegister(APP_ENDPOINT, &endpoint, zcl_rx_handler, NULL);
    zcl_reportingTabInit();
    zcl_basic_register(APP_ENDPOINT, MANUFACTURER_CODE_NONE, sizeof(basicAttrs) / sizeof(basicAttrs[0]), basicAttrs, NULL);
    zcl_identify_register(APP_ENDPOINT, MANUFACTURER_CODE_NONE, sizeof(identifyAttrs) / sizeof(identifyAttrs[0]), identifyAttrs, identify_command);
    zcl_registerCluster(APP_ENDPOINT, ZCL_CLUSTER_GEN_ON_OFF, MANUFACTURER_CODE_NONE,
        sizeof(switchAttrs) / sizeof(switchAttrs[0]), switchAttrs, switch_command, NULL);

    if (bdb_preInstallCodeLoad(&commissionSettings.linkKey.tcLinkKey.keyType, installCodeKey) == RET_OK) {
        commissionSettings.linkKey.tcLinkKey.key = installCodeKey;
    }

    ev_on_poll(EV_POLL_IDLE, app_task);
    bdb_init(&endpoint, &commissionSettings, &bdbCallbacks, drv_pm_deepSleep_flag_get() ? 0 : 1);
}
