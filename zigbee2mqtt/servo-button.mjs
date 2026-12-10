import {Zcl} from 'zigbee-herdsman';
import {battery, deviceAddCustomCluster, numeric, onOff} from 'zigbee-herdsman-converters/lib/modernExtend';

const cluster = 'xiaonianServoConfig';
const manufacturerCode = 0x6565;
const angleOptions = {
    cluster,
    zigbeeCommandOptions: {manufacturerCode},
    access: 'ALL',
    entityCategory: 'config',
    unit: '°',
    valueMin: 0,
    valueMax: 180,
    valueStep: 1,
};

export default {
    zigbeeModel: ['ServoFlip_01', 'ServoButton1'],
    model: 'ServoFlip_01',
    vendor: 'XiaoNian',
    description: 'Battery-powered Zigbee servo button actuator',
    ota: true,
    extend: [
        deviceAddCustomCluster(cluster, {
            ID: 0xFC11,
            manufacturerCode,
            attributes: {
                offAngle: {ID: 0x1000, type: Zcl.DataType.UINT8, write: true, min: 0, max: 180},
                onAngle: {ID: 0x1001, type: Zcl.DataType.UINT8, write: true, min: 0, max: 180},
            },
            commands: {},
            commandsResponse: {},
        }),
        numeric({...angleOptions, name: 'servo_off_angle', attribute: 'offAngle', description: 'Servo angle when off'}),
        numeric({...angleOptions, name: 'servo_on_angle', attribute: 'onAngle', description: 'Servo angle when on'}),
        onOff({configureReporting: false, powerOnBehavior: false}),
        battery({voltage: true, percentageReporting: false, voltageReporting: false}),
    ],
};
