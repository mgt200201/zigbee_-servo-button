#include "tl_common.h"
#include "zcl_include.h"
#include "ota.h"
#include "app_main.h"
#include "svc/svc_servo.h"
#include "zb_cluster.h"
#include "zb_network.h"

#define POLL_IDLE_MS 2000
#define POLL_FAST_MS 250
#define POLL_FAST_WINDOW_MS 30000
#define COMMISSION_WINDOW_MS 180000
#define COMMISSION_RETRY_MS 4000
#define LEAVE_TIMEOUT_MS 2000
#define LEAVE_PERSIST_MS 300
#define REJOIN_RETRY_MS 10000
#define REJOIN_MAX_ATTEMPTS 3
#define OTA_QUERY_INTERVAL_SEC (24u * 60u * 60u)

#if !FLASH_CAP_SIZE_1M || BOOT_LOADER_MODE || FLASH_ADDR_OF_APP_FW != 0 || \
    FLASH_ADDR_OF_OTA_IMAGE != 0x40000 || FLASH_OTA_IMAGE_MAX_SIZE != 0x40000 || \
    NV_BASE_ADDRESS != 0x80000
#error Servo OTA requires the TLSR8258 1 MiB dual-image Flash layout
#endif

static bool resetPending;
static bool commissioning;
static bool rejoining;
static bool otaActive;
static u8 rejoinAttempts;
static ev_timer_event_t *commissionTimer;
static ev_timer_event_t *resetTimer;
static ev_timer_event_t *retryTimer;
static ev_timer_event_t *pollTimer;

static bdb_commissionSetting_t commissionSettings = {
    .linkKey.tcLinkKey.keyType = SS_GLOBAL_LINK_KEY,
    .linkKey.tcLinkKey.key = (u8 *)tcLinkKeyCentralDefault,
    .linkKey.distributeLinkKey.keyType = MASTER_KEY,
    .linkKey.distributeLinkKey.key = (u8 *)linkKeyDistributedMaster,
    .touchlinkEnable = 0,
};

static u8 installCodeKey[16];

static int32_t end_fast_poll(void *arg)
{
    (void)arg;
    pollTimer = NULL;
    zb_setPollRate(POLL_IDLE_MS);
    return -1;
}

void zb_network_fast_poll(void)
{
    if (otaActive) {
        return;
    }
    if (pollTimer) {
        TL_ZB_TIMER_CANCEL(&pollTimer);
    }
    pollTimer = TL_ZB_TIMER_SCHEDULE(end_fast_poll, NULL, POLL_FAST_WINDOW_MS);
    zb_setPollRate(pollTimer ? POLL_FAST_MS : POLL_IDLE_MS);
}

static void ota_event(u8 event, u8 status)
{
    if (resetPending) {
        return;
    }
    if (event == OTA_EVT_IMAGE_NOTIFY) {
        zb_network_fast_poll();
    } else if (event == OTA_EVT_START && status == ZCL_STA_SUCCESS) {
        otaActive = TRUE;
        if (pollTimer) {
            TL_ZB_TIMER_CANCEL(&pollTimer);
        }
        zb_setPollRate(POLL_FAST_MS);
        app_refresh_led();
    } else if (event == OTA_EVT_COMPLETE) {
        otaActive = FALSE;
        app_refresh_led();
        if (status == ZCL_STA_SUCCESS) {
            svc_servo_init();
            ota_mcuReboot();
        }
        /* Restore normal polling if the transfer failed or the SDK declined to switch slots. */
        zb_network_fast_poll();
        ota_queryStart(OTA_QUERY_INTERVAL_SEC);
    }
}

static ota_preamble_t otaImage = {
    .fileVer = FILE_VERSION,
    .imageType = IMAGE_TYPE,
    .manufacturerCode = MANUFACTURER_CODE_TELINK,
};

static ota_callBack_t otaCallbacks = {ota_event};

static void stop_commissioning(void)
{
    commissioning = FALSE;
    if (commissionTimer) {
        TL_ZB_TIMER_CANCEL(&commissionTimer);
    }
    if (retryTimer) {
        TL_ZB_TIMER_CANCEL(&retryTimer);
    }
    app_refresh_led();
}

static int32_t stop_commissioning_timer(void *arg)
{
    (void)arg;
    commissionTimer = NULL;
    stop_commissioning();
    return -1;
}

static void schedule_join(u32 delayMs);

static void rejoin_failed(void)
{
    if (rejoinAttempts < REJOIN_MAX_ATTEMPTS) {
        schedule_join(REJOIN_RETRY_MS);
    } else {
        rejoining = FALSE;
        app_refresh_led();
    }
}

static int32_t attempt_join(void *arg)
{
    (void)arg;
    retryTimer = NULL;
    if (resetPending) {
        rejoining = FALSE;
        app_refresh_led();
        return -1;
    }
    if (zb_isDeviceFactoryNew()) {
        if (commissioning && bdb_networkSteerStart() == BDB_STATE_COMMISSIONING_BUSY) {
            retryTimer = TL_ZB_TIMER_SCHEDULE(attempt_join, NULL, 500);
        }
    } else if (rejoinAttempts < REJOIN_MAX_ATTEMPTS) {
        if (!bdb_isIdle()) {
            retryTimer = TL_ZB_TIMER_SCHEDULE(attempt_join, NULL, 500);
            if (!retryTimer) {
                rejoining = FALSE;
                app_refresh_led();
            }
        } else {
            ++rejoinAttempts;
            if (zb_rejoinReq(zb_apsChannelMaskGet(), g_bdbAttrs.scanDuration) != RET_OK) {
                rejoin_failed();
            }
        }
    }
    return -1;
}

static void schedule_join(u32 delayMs)
{
    if (!retryTimer && !resetPending) {
        retryTimer = TL_ZB_TIMER_SCHEDULE(attempt_join, NULL, delayMs);
        rejoining = retryTimer != NULL && !zb_isDeviceFactoryNew();
        app_refresh_led();
    }
}

static void start_commissioning(u32 delayMs)
{
    stop_commissioning();
    commissionTimer = TL_ZB_TIMER_SCHEDULE(stop_commissioning_timer, NULL, COMMISSION_WINDOW_MS);
    commissioning = commissionTimer != NULL;
    app_refresh_led();
    if (commissioning) {
        schedule_join(delayMs);
    }
}

static void joined(void)
{
    rejoining = FALSE;
    stop_commissioning();
    rejoinAttempts = 0;
    zb_network_fast_poll();
    if (!otaActive) {
        ota_queryStart(OTA_QUERY_INTERVAL_SEC);
    }
    zb_cluster_report_position();
    app_schedule_battery_report();
}

static void bdb_initialized(u8 status, u8 hasNetwork)
{
    if (status == BDB_INIT_STATUS_SUCCESS && hasNetwork) {
        joined();
    } else if (zb_isDeviceFactoryNew()) {
        start_commissioning(500 + zb_random() % 1000);
    } else {
        schedule_join(1000);
    }
}

static void bdb_result(u8 status, void *arg)
{
    (void)arg;
    if (resetPending) {
        return;
    }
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
        if (rejoining) {
            rejoin_failed();
        } else {
            rejoinAttempts = 0;
            schedule_join(1000);
        }
        break;
    case BDB_COMMISSION_STA_REJOIN_FAILURE:
        rejoin_failed();
        break;
    default:
        break;
    }
}

static bdb_appCb_t bdbCallbacks = {bdb_initialized, bdb_result, NULL, NULL};

static int32_t reboot_for_commissioning(void *arg)
{
    (void)arg;
    resetTimer = NULL;
    zb_resetDevice();
    return -1;
}

static int32_t reset_fallback(void *arg)
{
    resetTimer = NULL;
    zb_factoryReset();
    zb_deviceFactoryNewSet(TRUE);
    return reboot_for_commissioning(arg);
}

static void leave_confirm(nlme_leave_cnf_t *confirmation)
{
    if (!resetPending || confirmation->status != SUCCESS) {
        return;
    }
    if (resetTimer) {
        TL_ZB_TIMER_CANCEL(&resetTimer);
    }
    zb_deviceFactoryNewSet(TRUE);
    resetTimer = TL_ZB_TIMER_SCHEDULE(reboot_for_commissioning, NULL, LEAVE_PERSIST_MS);
    if (!resetTimer) {
        reboot_for_commissioning(NULL);
    }
}

static void leave_indication(nlme_leave_ind_t *indication)
{
    if (!indication->rejoin && zb_isDeviceFactoryNew()) {
        svc_servo_init();
        zb_resetDevice();
    }
}

static const zdo_appIndCb_t zdoCallbacks = {
    bdb_zdoStartDevCnf, NULL, NULL, leave_indication, leave_confirm,
    NULL, NULL, NULL, NULL, NULL,
};

void zb_network_stack_init(void)
{
    zb_init();
    zb_zdoCbRegister((zdo_appIndCb_t *)&zdoCallbacks);
    zb_apsChannelMaskSet(APP_ZIGBEE_CHANNEL_MASK);
}

void zb_network_start(af_simple_descriptor_t *endpoint)
{
    ota_init(OTA_TYPE_CLIENT, endpoint, &otaImage, &otaCallbacks);
    if (bdb_preInstallCodeLoad(&commissionSettings.linkKey.tcLinkKey.keyType, installCodeKey) == RET_OK) {
        commissionSettings.linkKey.tcLinkKey.key = installCodeKey;
    }
    bdb_init(endpoint, &commissionSettings, &bdbCallbacks, drv_pm_deepSleep_flag_get() ? 0 : 1);
}

void zb_network_request_join(void)
{
    if (resetPending) {
        return;
    }
    if (zb_isDeviceFactoryNew()) {
        start_commissioning(1);
        return;
    }
    /* With no retry timer, the stack is already handling a rejoin request. */
    if (rejoining && !retryTimer) {
        return;
    }
    if (retryTimer) {
        TL_ZB_TIMER_CANCEL(&retryTimer);
    }
    rejoinAttempts = 0;
    schedule_join(1);
}

void zb_network_factory_reset(void)
{
    if (resetPending) {
        return;
    }
    resetPending = TRUE;
    svc_servo_init();
    stop_commissioning();

    /* Match the temperature sensor: start at the hold threshold. */
    resetTimer = TL_ZB_TIMER_SCHEDULE(reset_fallback, NULL, LEAVE_TIMEOUT_MS);
    if (resetTimer) {
        zb_resetDevice2FN();
    } else {
        reset_fallback(NULL);
    }
}

zb_network_state_t zb_network_state(void)
{
    if (resetPending) {
        return ZB_NETWORK_RESETTING;
    }
    if (commissioning) {
        return ZB_NETWORK_COMMISSIONING;
    }
    return rejoining ? ZB_NETWORK_REJOINING : ZB_NETWORK_IDLE;
}

bool zb_network_is_resetting(void)
{
    return resetPending;
}

bool zb_network_ota_active(void)
{
    return otaActive;
}

bool zb_network_keeps_awake(void)
{
    return resetPending || commissioning || otaActive || !bdb_isIdle();
}
