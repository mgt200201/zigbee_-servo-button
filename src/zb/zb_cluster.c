#include "tl_common.h"
#include "zcl_include.h"
#include "app_main.h"
#include "svc/svc_servo.h"
#include "zb_cluster.h"
#include "zb_network.h"

#define APP_ENDPOINT 1
#define COORDINATOR_ENDPOINT 1
#define BUTTON_IDENTIFY_SEC 5
#define SERVO_CONFIG_CLUSTER 0xFC11
#define SERVO_ATTR_OFF_ANGLE 0x1000
#define SERVO_ATTR_ON_ANGLE 0x1001

#if BATTERY_FULL_MV <= BATTERY_EMPTY_MV
#error Battery voltage limits are out of order
#endif

static u8 currentPosition;
static u8 servoOffAngle;
static u8 servoOnAngle;
static u8 batteryVoltage = 0xff;
static u8 batteryPercentage = 0xff;
static u16 identifyTime;
static ev_timer_event_t *identifyTimer;
static u8 reportAttempts;
static ev_timer_event_t *reportTimer;

static const u16 serverClusters[] = {
    ZCL_CLUSTER_GEN_BASIC, ZCL_CLUSTER_GEN_IDENTIFY, ZCL_CLUSTER_GEN_ON_OFF, ZCL_CLUSTER_GEN_POWER_CFG,
    SERVO_CONFIG_CLUSTER,
};
static const u16 clientClusters[] = {ZCL_CLUSTER_GEN_IDENTIFY, ZCL_CLUSTER_OTA};

static af_simple_descriptor_t endpoint = {
    HA_PROFILE_ID, HA_DEV_ONOFF_OUTPUT, APP_ENDPOINT, 1, 0,
    sizeof(serverClusters) / sizeof(serverClusters[0]), sizeof(clientClusters) / sizeof(clientClusters[0]),
    (u16 *)serverClusters, (u16 *)clientClusters,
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

static const zclAttrInfo_t batteryAttrs[] = {
    {ZCL_ATTRID_BATTERY_VOLTAGE, ZCL_DATA_TYPE_UINT8, ACCESS_CONTROL_READ | ACCESS_CONTROL_REPORTABLE, &batteryVoltage},
    {ZCL_ATTRID_BATTERY_PERCENTAGE_REMAINING, ZCL_DATA_TYPE_UINT8, ACCESS_CONTROL_READ | ACCESS_CONTROL_REPORTABLE, &batteryPercentage},
    {ZCL_ATTRID_GLOBAL_CLUSTER_REVISION, ZCL_DATA_TYPE_UINT16, ACCESS_CONTROL_READ, (u8 *)&clusterRevision},
};

static const zclAttrInfo_t servoConfigAttrs[] = {
    {SERVO_ATTR_OFF_ANGLE, ZCL_DATA_TYPE_UINT8, ACCESS_CONTROL_READ | ACCESS_CONTROL_WRITE, &servoOffAngle},
    {SERVO_ATTR_ON_ANGLE, ZCL_DATA_TYPE_UINT8, ACCESS_CONTROL_READ | ACCESS_CONTROL_WRITE, &servoOnAngle},
    {ZCL_ATTRID_GLOBAL_CLUSTER_REVISION, ZCL_DATA_TYPE_UINT16, ACCESS_CONTROL_READ, (u8 *)&clusterRevision},
};

static status_t write_servo_config(const zclWriteRec_t *records, u8 count)
{
    if (zb_network_is_resetting()) {
        return ZCL_STA_ACTION_DENIED;
    }

    u8 off = servoOffAngle;
    u8 on = servoOnAngle;
    for (u8 i = 0; i < count; i++) {
        u8 angle = records[i].attrData[0];
        if (angle > SERVO_MAX_ANGLE) {
            return ZCL_STA_INVALID_VALUE;
        }
        if (records[i].attrID == SERVO_ATTR_OFF_ANGLE) {
            off = angle;
        } else {
            on = angle;
        }
    }
    if (!svc_servo_set_angles(off, on)) {
        return ZCL_STA_FAILURE;
    }
    servoOffAngle = off;
    servoOnAngle = on;
    return ZCL_STA_SUCCESS;
}

static void coordinator_destination(epInfo_t *destination)
{
    memset(destination, 0, sizeof(*destination));
    destination->dstAddrMode = APS_SHORT_DSTADDR_WITHEP;
    destination->dstAddr.shortAddr = 0x0000;
    destination->dstEp = COORDINATOR_ENDPOINT;
    destination->profileId = HA_PROFILE_ID;
}

bool zb_cluster_report_battery(u16 millivolts)
{
    /* ZCL voltage is in 100 mV units and percentage is in 0.5% units. */
    batteryVoltage = (millivolts + 50u) / 100u;
    u16 boundedMv = millivolts;
    if (boundedMv < BATTERY_EMPTY_MV) {
        boundedMv = BATTERY_EMPTY_MV;
    } else if (boundedMv > BATTERY_FULL_MV) {
        boundedMv = BATTERY_FULL_MV;
    }
    batteryPercentage = (boundedMv - BATTERY_EMPTY_MV) * 200u / (BATTERY_FULL_MV - BATTERY_EMPTY_MV);

    u8 payload[] = {
        LO_UINT16(ZCL_ATTRID_BATTERY_VOLTAGE), HI_UINT16(ZCL_ATTRID_BATTERY_VOLTAGE), ZCL_DATA_TYPE_UINT8, batteryVoltage,
        LO_UINT16(ZCL_ATTRID_BATTERY_PERCENTAGE_REMAINING), HI_UINT16(ZCL_ATTRID_BATTERY_PERCENTAGE_REMAINING),
        ZCL_DATA_TYPE_UINT8, batteryPercentage,
    };
    epInfo_t destination;
    coordinator_destination(&destination);
    return zcl_sendCmd(APP_ENDPOINT, &destination, ZCL_CLUSTER_GEN_POWER_CFG, ZCL_CMD_REPORT, FALSE,
        ZCL_FRAME_SERVER_CLIENT_DIR, TRUE, MANUFACTURER_CODE_NONE, ZCL_SEQ_NUM, sizeof(payload), payload) == ZCL_STA_SUCCESS;
}

static int32_t report_position(void *arg)
{
    (void)arg;
    if (!zb_isDeviceJoinedNwk() || zb_network_is_resetting()) {
        reportTimer = NULL;
        return -1;
    }

    epInfo_t destination;
    coordinator_destination(&destination);
    destination.txOptions |= APS_TX_OPT_ACK_TX;

    status_t status = zcl_sendReportCmd(APP_ENDPOINT, &destination, TRUE, ZCL_FRAME_SERVER_CLIENT_DIR,
        ZCL_CLUSTER_GEN_ON_OFF, ZCL_ATTRID_ONOFF, ZCL_DATA_TYPE_BOOLEAN, &currentPosition);
    if (status != ZCL_STA_SUCCESS && ++reportAttempts < 3) {
        return 250;
    }
    reportTimer = NULL;
    return -1;
}

void zb_cluster_report_position(void)
{
    if (zb_isDeviceJoinedNwk() && !reportTimer) {
        reportAttempts = 0;
        reportTimer = TL_ZB_TIMER_SCHEDULE(report_position, NULL, 30);
    }
}

void zb_cluster_send_identify(void)
{
    if (!zb_isDeviceJoinedNwk() || zb_network_is_resetting()) {
        return;
    }

    epInfo_t destination;
    coordinator_destination(&destination);

    zcl_identify_identifyCmd(APP_ENDPOINT, &destination, FALSE, BUTTON_IDENTIFY_SEC, 0);
}

static int32_t identify_countdown(void *arg)
{
    (void)arg;
    if (identifyTime) {
        --identifyTime;
    }
    if (identifyTime) {
        return 0;
    }
    identifyTimer = NULL;
    app_refresh_led();
    return -1;
}

static void sync_identify_timer(void)
{
    if (!identifyTime && identifyTimer) {
        TL_ZB_TIMER_CANCEL(&identifyTimer);
        identifyTimer = NULL;
    } else if (identifyTime && !identifyTimer && !zb_network_is_resetting()) {
        identifyTimer = TL_ZB_TIMER_SCHEDULE(identify_countdown, NULL, 1000);
        if (!identifyTimer) {
            identifyTime = 0;
        }
    }
    app_refresh_led();
}

static status_t identify_command(zclIncomingAddrInfo_t *address, u8 command, void *payload)
{
    if (address->dirCluster != ZCL_FRAME_CLIENT_SERVER_DIR) {
        return ZCL_STA_UNSUP_CLUSTER_COMMAND;
    }
    if (command == ZCL_CMD_IDENTIFY) {
        identifyTime = ((zcl_identify_cmdPayload_t *)payload)->identify.identifyTime;
        if (identifyTimer) {
            TL_ZB_TIMER_CANCEL(&identifyTimer);
            identifyTimer = NULL;
        }
        sync_identify_timer();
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
    if (zb_network_is_resetting()) {
        return ZCL_STA_ACTION_DENIED;
    }
    switch (command->hdr.cmd) {
    case ZCL_CMD_ONOFF_OFF:
        app_servo_command(APP_SERVO_OFF);
        return ZCL_STA_SUCCESS;
    case ZCL_CMD_ONOFF_ON:
        app_servo_command(APP_SERVO_ON);
        return ZCL_STA_SUCCESS;
    case ZCL_CMD_ONOFF_TOGGLE:
        app_servo_command(APP_SERVO_TOGGLE);
        return ZCL_STA_SUCCESS;
    default:
        return ZCL_STA_UNSUP_CLUSTER_COMMAND;
    }
}

af_simple_descriptor_t *zb_cluster_init(u8 initialPosition)
{
    currentPosition = initialPosition;
    servoOffAngle = svc_servo_angle(FALSE);
    servoOnAngle = svc_servo_angle(TRUE);
    af_powerDescPowerModeUpdate(POWER_MODE_RECEIVER_COMES_PERIODICALLY);
    zcl_init(NULL);
    af_endpointRegister(APP_ENDPOINT, &endpoint, zcl_rx_handler, NULL);
    zcl_reportingTabInit();
    zcl_basic_register(APP_ENDPOINT, MANUFACTURER_CODE_NONE, sizeof(basicAttrs) / sizeof(basicAttrs[0]), basicAttrs, NULL);
    zcl_identify_register(APP_ENDPOINT, MANUFACTURER_CODE_NONE, sizeof(identifyAttrs) / sizeof(identifyAttrs[0]), identifyAttrs, identify_command);
    zcl_powerCfg_register(APP_ENDPOINT, MANUFACTURER_CODE_NONE, sizeof(batteryAttrs) / sizeof(batteryAttrs[0]), batteryAttrs, NULL);
    zcl_registerCluster(APP_ENDPOINT, ZCL_CLUSTER_GEN_ON_OFF, MANUFACTURER_CODE_NONE,
        sizeof(switchAttrs) / sizeof(switchAttrs[0]), switchAttrs, switch_command, NULL);
    if (zcl_registerCluster(APP_ENDPOINT, SERVO_CONFIG_CLUSTER, MANUFACTURER_CODE_TELINK,
            sizeof(servoConfigAttrs) / sizeof(servoConfigAttrs[0]), servoConfigAttrs, NULL, NULL) == ZCL_STA_SUCCESS) {
        zcl_findCluster(APP_ENDPOINT, SERVO_CONFIG_CLUSTER)->attrWriteHandler = write_servo_config;
    }

    return &endpoint;
}

void zb_cluster_poll(void)
{
    /* Also observes direct writes to the Identify Time attribute. */
    if ((identifyTime != 0) != (identifyTimer != NULL)) {
        sync_identify_timer();
    }
}

bool zb_cluster_is_identifying(void)
{
    return identifyTime != 0;
}

void zb_cluster_set_position(u8 position)
{
    currentPosition = position;
    zb_cluster_report_position();
}
