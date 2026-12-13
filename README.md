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

工具链默认位于 `C:/TelinkSDK/opt/tc32/bin/tc32`。其他路径用 `make COMPILE_PREFIX=...` 指定，前缀以 `tc32` 结尾。有线烧录使用 `out/TLSR8258_servoButton.bin`，起始地址为 `0x00000`。编译同时在 `out/` 生成带版本号的 OTA 包，例如 `6565-0302-10023001-TLSR8258_servoButton_v1.0.2.zigbee`。SDK 和链接所需的预编译库随仓库提供，构建产物由 Git 忽略。

### Zigbee OTA 升级

1. 原固件未启用 OTA，先通过有线烧录安装具备 OTA 客户端的 `.bin`。更新 Zigbee2MQTT 外部转换器，让网关识别设备的 OTA 功能。已入网设备可重新访谈以读取新增的 OTA 客户端簇。[外部转换器](zigbee2mqtt/servo-button.mjs)
2. 发布后续版本时，先递增 `APP_BUILD`（大版本或小版本变更时更新 `APP_RELEASE`），再执行 `make` 生成新的 `.zigbee`。当前包的厂商代码为 `0x6565`，镜像类型为 `0x0302`。[版本配置](src/include/version_cfg.h)
3. 在 Zigbee2MQTT 中为设备提供本地 `.zigbee`，可直接指定文件或使用自定义 OTA 索引。传输期间设备保持唤醒，每 250 ms 轮询，校验通过后从新镜像启动。收到有效的 Image Notify 后，设备会切到 250 ms 轮询，再发送 Query Next Image。平时每 24 小时查询一次更新。[Zigbee2MQTT OTA 使用说明](https://www.zigbee2mqtt.io/guide/usage/ota_updates.html)

1 MiB Flash 的两个镜像槽从 `0x00000` 和 `0x40000` 开始，各 256 KiB。NV 从 `0x80000` 开始。

## 配网与控制

1. 让网关开启允许加入。新设备上电后进入约 180 秒配网窗口，LED 闪烁。默认扫描 Zigbee 信道 11–26。
2. **单击**本地按键切换舵机目标位置。已入网时会向协调器发送持续时间为 5 秒的 Zigbee Identify 命令，，舵机动作结束后主动向协调器上报 OnOff 属性，上报请求 APS 确认。**双击**时，有网络参数的设备会主动重连原网络，在线时也可触发；无网络参数时会开启配网窗口。按住 **5 秒**即触发 Zigbee 网络恢复出厂，LED 亮起后即可松手。设备重启后自动进入配网窗口，LED 每 500 ms 翻转。
3. 网关通过 HA Profile `0x0104`、端点 **1** 的 On/Off 服务簇 `0x0006` 发送 Off、On、Toggle。设备动作结束后上报 OnOff 属性。默认每 2 秒轮询一次父节点，入网后或按键激活时短暂改为 250 ms。
4. Zigbee2MQTT 如未识别模型 `ServoFlip_01`，可使用 [外部转换器](zigbee2mqtt/servo-button.mjs)。复制到网关的 `external_converters` 目录，按 [Zigbee2MQTT 文档](https://www.zigbee2mqtt.io/advanced/more/external_converters.html) 加载。

### 电量上报

设备在入网或重连成功后上报电压和剩余电量。网关未配置时，两个属性默认每小时上报一次。舵机正在动作或 OTA 正在传输时会推迟采样。Zigbee2MQTT 通过 Power Configuration 簇（`0x0001`）显示 `battery`（%）和 `voltage`（mV）。

网关可向端点 `1` 的 `0x0001` 簇发送标准 Configure Reporting 命令，分别设置电压（`0x0020`）和剩余电量（`0x0021`）的最小间隔、最大间隔和变化阈值。间隔单位为秒，电压阈值单位为 100 mV，电量阈值单位为 0.5 个百分点。配置保存在 Flash 中，网关可用 Read Reporting Configuration 读回。最大间隔为 `0xFFFF` 时关闭该属性的上报，最大间隔为 `0` 时只按变化上报；最小间隔为 `0xFFFF` 且最大间隔为 `0` 时恢复默认配置。

电量按两节串联 AA 的 **2200–3100 mV** 线性估算。固件默认借用 **PB4** 采样 TLSR8258 的供电电压。实板上应确认 PB4 未接其他电路，并用万用表核对读数。主控如果经过稳压，读数将随稳压输出变化，需要改用能读取电池端电压的硬件路径。采样引脚和电量端点可在板级配置中调整。[板级配置](src/include/board_8258_servo.h)

### 状态灯（PD4）

- 配网：500 ms 亮、500 ms 灭。配网成功或配网窗口超时后熄灭。
- 原网络重连：100 ms 亮、100 ms 灭。前三次尝试间隔 10 秒，均失败后每隔 60 秒继续尝试，低频重试的等待期间停止快闪。
- 长按确认：常亮提示恢复出厂已触发，重启后切换为配网闪烁。
- 网关 Identify：500 ms 亮、500 ms 灭，结束后恢复网络状态指示。配网、重连和恢复出厂优先显示。
- OTA：200 ms 亮、200 ms 灭，传输结束后恢复网络状态指示或重启。
- 普通待机：熄灭。

## 舵机时序与校准

动作时先打开 PA1，等待 **60 ms** 让电源建立，再输出 **850 ms** 的 PWM。PWM 停止后 PC2 先拉低，随后 PA1 拉低切断舵机供电。休眠期间两脚保持低电平。冷启动恢复最后一次完成的命令状态，不主动驱动舵机。

SG90 的 PWM 周期为 **20 ms**。按 **500–2500 µs** 对应 **0–180°** 的参考范围换算，默认关（Off）为 **0° / 500 µs**，开（On）为 **25° / 778 µs**。实际角度取决于舵机和机构。[Renesas SG90 应用笔记](https://www.renesas.com/ja/document/apn/cm-258-flex-sensor-controlled-servo-motor) · [板级默认值](src/include/board_8258_servo.h)

从固件 **v1.0.10** 起，角度可通过端点 **1** 的自定义簇 **0xFC11** 读写，制造商代码为 **0x6565**。两个属性都是 `uint8`（`0x20`），单位为度，范围 **0–180**。

| 属性 | Zigbee2MQTT 字段 | 默认值 |
| --- | --- | --- |
| `0x1000` | `servo_off_angle` | 0° |
| `0x1001` | `servo_on_angle` | 25° |

更新 Zigbee2MQTT 外部转换器后，可在设备的 Exposes 页面读写两项角度。也可以向 `zigbee2mqtt/<设备名>/set` 发送 `{"servo_off_angle":0,"servo_on_angle":25}`。角度保存在 Flash 中，写入后在下一次开关命令或按键切换时生效。[外部转换器](zigbee2mqtt/servo-button.mjs)

先断开机械连杆，测试两个端点的实际角度。如果端点持续嗡响或已经碰到限位，把对应角度往 **90°** 方向收回，每次调整约 **5°**，再确认两端能自由到位后装回连杆。OnOff 表示固件最后执行的目标位置，板上没有机械状态反馈，断电后舵机也不会保持扭矩。
