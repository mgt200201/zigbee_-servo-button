import {battery, onOff} from 'zigbee-herdsman-converters/lib/modernExtend';

export default {
    zigbeeModel: ['ServoFlip_01', 'ServoButton1'],
    model: 'ServoFlip_01',
    vendor: 'XiaoNian',
    description: 'Battery-powered Zigbee servo button actuator',
    ota: true,
    extend: [
        onOff({configureReporting: false, powerOnBehavior: false}),
        battery({voltage: true, percentageReporting: false, voltageReporting: false}),
    ],
};
