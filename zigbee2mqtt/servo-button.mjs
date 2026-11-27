import {onOff} from 'zigbee-herdsman-converters/lib/modernExtend';

export default {
    zigbeeModel: ['ServoButton1'],
    model: 'ServoButton1',
    vendor: 'XiaoNian',
    description: 'Battery-powered Zigbee servo button actuator',
    extend: [onOff({configureReporting: false, powerOnBehavior: false})],
};
