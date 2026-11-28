# TLSR8258 Zigbee 舵机机械开关

基于 Telink Zigbee SDK，配网和按键状态机沿用温湿度计工程的实现思路。目标板为 TLSR8258F1KAT32（1 MiB Flash），Zigbee 角色为休眠终端。

| 板上网络 | 固件用途 |
| --- | --- |
| PC2 / U5.22 / H3.1 | PWM0，50 Hz，控制 SG90 |
| PA1 / U5.4 / TPS22917 ON | 高电平给 MT3608 和舵机供电 |
| PB6 / U5.16 | 低电平按键，可唤醒设备 |
| PD4 / U5.1 | 高电平点亮配网 LED |

## 代码结构

目录沿用温湿度计工程的分层。调舵机行程或更换引脚时，从板级配置改起。

| 路径 | 职责 |
| --- | --- |
| `src/common/` | MCU 启动、主循环、SDK 启动公共配置 |
| `src/include/` | 板级引脚、PWM 参数、协议栈和版本配置 |
| `src/hal/` | 按键消抖、PD4 LED、PC2 PWM 和 PA1 电源时序 |
| `src/svc/` | 舵机目标和 NV 状态、按键唤醒与低功耗入口 |
| `src/zb/` | 配网、重连、退网重启，ZCL 端点、命令和状态上报 |
| `src/app_main.c` | 连接按键、舵机、LED 和 Zigbee 各模块 |

## 编译和烧录

需要 GNU Make、Telink TC32 工具链和 Python 3。烧录另外需要兼容 TlsrPgm 的编程器及 pyserial。

```powershell
make -j4
make flash DOWNLOAD_PORT=COM3
```

工具链默认位于 `C:/TelinkSDK/opt/tc32/bin/tc32`。其他路径用 `make COMPILE_PREFIX=...` 指定，前缀以 `tc32` 结尾。输出为 `out/TLSR8258_servoButton.bin`，烧录起始地址为 `0x00000`。SDK 和链接所需的预编译库随仓库提供，构建产物由 Git 忽略。本版使用有线烧录。

## 配网与控制

1. 让网关开启允许加入。新设备上电后进入约 180 秒配网窗口，LED 闪烁。默认扫描 Zigbee 信道 11–26。
2. **单击**本地按键切换舵机目标位置。已入网时会向协调器发送持续时间为 5 秒的 Zigbee Identify 命令，并同步上报开关状态。**双击**时，有网络参数的设备会主动重连原网络，在线时也可触发；无网络参数时会开启配网窗口。按住 **5 秒**即触发 Zigbee 网络恢复出厂，LED 亮起后即可松手。设备重启后自动进入配网窗口，LED 每 500 ms 翻转。
3. 网关通过 HA Profile `0x0104`、端点 **1** 的 On/Off 服务簇 `0x0006` 发送 Off、On、Toggle。设备动作结束后上报 OnOff 属性。默认每 2 秒轮询一次父节点，入网后或按键激活时短暂改为 250 ms。
4. Zigbee2MQTT 如未识别模型 `ServoFlip_01`，可使用 [外部转换器](zigbee2mqtt/servo-button.mjs)。复制到网关的 `external_converters` 目录，按 [Zigbee2MQTT 文档](https://www.zigbee2mqtt.io/advanced/more/external_converters.html) 加载。

### 状态灯（PD4）

- 配网：500 ms 亮、500 ms 灭。配网成功或配网窗口超时后熄灭。
- 原网络重连：100 ms 亮、100 ms 灭。成功或三次尝试失败后退出重连指示。
- 长按确认：常亮提示恢复出厂已触发，重启后切换为配网闪烁。
- 网关 Identify：500 ms 亮、500 ms 灭，结束后恢复网络状态指示。配网、重连和恢复出厂优先显示。
- 普通待机：熄灭。

## 舵机时序与校准

动作时先打开 PA1，等待 **60 ms** 让电源建立，再输出 **600 ms** 的 PWM。PWM 停止后 PC2 先拉低，随后 PA1 拉低切断舵机供电。休眠期间两脚保持低电平。冷启动恢复最后一次完成的命令状态，不主动驱动舵机。

默认 Off 为 **1300 µs**，On 为 **1700 µs**。两个位置及等待时长在 [板级配置](src/include/board_8258_servo.h) 中可调。先拆下舵机摇臂，用示波器确认 H3 的电压和时序，再按机构的实际行程校准两端，避免舵机顶死。OnOff 表示固件最后执行的目标位置，板上没有机械状态反馈，断电后舵机也不会保持扭矩。
