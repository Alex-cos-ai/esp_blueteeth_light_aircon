# ESP32-C3 BLE GATT JSON 示例

这是一个可烧录的 Arduino 固件示例：ESP32-C3 以 BLE Peripheral/GATT Server 运行并持续广播；手机 App 连接后向指令特征写入 JSON。收到的 JSON 会打印到串口监视器，并通过响应特征通知 `{"ok":true,"cmd":"..."}`。

本固件与 RoomRemoteAndroid App 使用同一组 UUID：Service `7b3a0001-7b9e-4f2a-9d3c-1a2b3c4d5e6f`、Command `7b3a0002-7b9e-4f2a-9d3c-1a2b3c4d5e6f`、Response `7b3a0003-7b9e-4f2a-9d3c-1a2b3c4d5e6f`。App 扫描时按 Service UUID 过滤。

## GATT 与消息格式

- Service: `7b3a0001-7b9e-4f2a-9d3c-1a2b3c4d5e6f`
- 写入特征（WRITE/WRITE WITHOUT RESPONSE）: `7b3a0002-7b9e-4f2a-9d3c-1a2b3c4d5e6f`
- 响应特征（READ/NOTIFY）: `7b3a0003-7b9e-4f2a-9d3c-1a2b3c4d5e6f`
- 指令为一次写入的 UTF-8 JSON，不附加换行。`id` 由 App 自动递增。

| 功能 | App 写入的 JSON 示例 | ESP32 侧应执行的动作 |
|---|---|---|
| 灯开关 | `{"cmd":"light","state":true,"id":1}`；关灯将 `state` 设为 `false` | 已实现：舵机从待机角度转到对应按压角，停留后回到待机角。`true` 使用 ON 按压角，`false` 使用 OFF 按压角。 |
| 房间舵机 | `{"cmd":"servo","angle":90,"id":2}`；关闭位示例为 `angle:0` | 已实现：直接转到 0–180° 指定角度，用于舵机单独调试。 |
| 空调电源 | `{"cmd":"ac","action":"power","state":true,"id":3}` | 发送空调红外开/关码。 |
| 空调温度 | `{"cmd":"ac","action":"temperature","value":24,"id":4}` | 发送摄氏温度设置码。 |
| 空调模式 | `{"cmd":"ac","action":"mode","value":"cool","id":5}` | `auto`、`cool`、`heat`、`dry`、`fan`。 |
| 空调风速 | `{"cmd":"ac","action":"fan","value":"medium","id":6}` | `auto`、`low`、`medium`、`high`。 |
| 空调摆风 | `{"cmd":"ac","action":"swing","value":"vertical","id":7}` | `fixed`、`vertical`、`horizontal`、`both`。 |
| 空调睡眠 | `{"cmd":"ac","action":"sleep","state":true,"id":8}` | 按空调红外协议处理睡眠开关。 |
| 空调定时 | 到时 App 发送 `{"cmd":"ac","action":"power","state":false,"id":...}` | 目前由手机本地计时；设置定时本身不发指令，到期才发送关机命令。 |

示例 `id` 仅供说明，实际值由 App 递增生成。当前固件已实现 `ping`、舵机直接定位，以及通过舵机机械按压墙壁开关的 `light.state`。空调相关 JSON 暂只返回 `hardware_action_not_implemented`；需要另接红外发射器并补充对应空调协议后才能控制空调。

## 墙壁灯舵机模块（与 BLE 通讯模块并列）

本项目的墙壁灯执行机构是舵机拨动实体跷板开关。BLE 接收和 JSON 协议见上节；灯控执行要求单独列在本节，后续 ESP 功能开发可按此接口对接。

### 接线与供电

- 舵机信号线接 ESP32-C3 **GPIO4**（PWM）。
- 舵机电源正负极接符合舵机规格的独立电源；舵机电源地必须与 ESP32-C3 GND 共地。不要从 ESP32 的 3.3V 引脚给舵机供电。
- 机械臂只接触并按压墙壁开关的绝缘操作面，不接触墙内市电接线端子。先断开灯具电源再安装/调试机械结构。
- 固件启动后舵机先移动到待机角度。确认机械臂不会持续顶住开关，也不会撞到舵机自身限位。

### 可调参数

参数位于同目录的 `light_servo_config.h`：

- `LIGHT_SERVO_PIN`：信号脚，默认 GPIO4。
- `LIGHT_SERVO_REST_ANGLE`：机械臂待机位置，默认 90°。
- `LIGHT_SERVO_ON_PRESS_ANGLE`：开灯按压角，默认 70°。
- `LIGHT_SERVO_OFF_PRESS_ANGLE`：关灯按压角，默认 110°。
- `LIGHT_SWITCH_PRESS_MS`：按压保持时间，默认 250 ms。
- `LIGHT_SERVO_SETTLE_MS`：回位后等待时间，默认 250 ms。
- `LIGHT_SERVO_MIN_PULSE_US` / `LIGHT_SERVO_MAX_PULSE_US`：PWM 脉宽范围，默认 500–2500 μs；只有在核实舵机规格后再调整。

角度是按舵机安装方向给出的初始示例，必须在实际装置上校准。先断开开关机构或让舵机臂悬空，使用 `servo.angle` 指令以小步幅找到无碰撞待机位置；再逐步调整 ON/OFF 按压角，每次只改几度并观察行程。若两个动作方向与实际开/关相反，可交换 `LIGHT_SERVO_ON_PRESS_ANGLE` 与 `LIGHT_SERVO_OFF_PRESS_ANGLE`。不要让舵机堵转或强压开关。

### App 到 ESP 的灯控信号

开灯：`{"cmd":"light","state":true,"id":1}`；关灯：`{"cmd":"light","state":false,"id":2}`。ESP 成功解析后分别执行 ON/OFF 按压角，再回到待机角，并通过 Response 特征返回带 `ok`、`cmd`、`state` 和原 `id` 的 JSON。单独校准角度可写入 `{"cmd":"servo","angle":90,"id":3}`（角度范围 0–180）。

## 安装软件与库

1. 安装 Arduino IDE 2.x。
2. 在 Arduino IDE 的 **Preferences / Settings → Additional Boards Manager URLs** 添加 Espressif 官方稳定版索引：
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. 打开 **Boards Manager**，安装 **esp32 by Espressif Systems**。
4. 打开 **Library Manager**，安装 **NimBLE-Arduino 2.6.0**（作者 h2zero）和 **ArduinoJson 7.x**（作者 Benoit Blanchon）。
5. 将整个 `esp32_c3_ble_gatt` 文件夹复制到 Arduino sketchbook 的 `esp32_c3_ble_gatt/` 目录，确认 `.ino` 与 `ble_config.h` 在同一目录。

ESP32 Arduino Core 使用 Boards Manager 的稳定版；截至 2026-12-13，NimBLE-Arduino 最新发布版为 2.6.0。本代码使用 NimBLE-Arduino 2.x 的回调接口和 ArduinoJson 7 的 `JsonDocument` 接口。

## 烧录步骤

1. 用支持 BLE 的 ESP32-C3 开发板和 USB 数据线连接电脑（有些线只能充电）。
2. Arduino IDE 打开 `esp32_c3_ble_gatt.ino`。
3. 在 **Tools → Board** 选择对应 ESP32-C3 板型；常见通用板可选 **ESP32C3 Dev Module**。
4. 在 **Tools → Port** 选择开发板串口。
5. 如烧录失败，按住板上的 **BOOT**，点击 Upload；出现连接/写入提示后松开 BOOT。不同板子的按键时机略有差别。
6. 烧录成功后打开 **Serial Monitor**，波特率设为 `115200`。应看到 `Advertising as ESP32-C3-JSON` 和对应 Service UUID；若看到 `ERROR: failed to configure BLE advertising payloads`，则广播数据配置失败，需要先核对 Arduino-ESP32 和 NimBLE-Arduino 库版本。

若端口不存在，先安装对应 USB-UART 芯片驱动并换一条支持数据的 USB 线。板子若使用原生 USB Serial/JTAG，通常不需要额外 USB-UART 驱动。

## 用实体手机验证 BLE

1. Android/iOS 安装 nRF Connect 或 LightBlue 等 BLE GATT 调试工具；手机系统蓝牙保持开启。
2. 扫描时确认设备广告包含 Service UUID `7b3a0001-7b9e-4f2a-9d3c-1a2b3c4d5e6f`，并允许扫描响应/主动扫描以读取名称 `ESP32-C3-JSON`。UUID 应在主广播包中，设备名在扫描响应中。
3. 连接后找到 Service UUID，打开写入特征，发送 UTF-8 文本 `{"cmd":"ping"}`。
4. Arduino IDE 串口监视器应打印 `Received command: ping` 和 JSON；响应特征应收到 `{"ok":true,"cmd":"ping"}`。
5. 再在 App 中填入与 `ble_config.h` 相同的 UUID，并用实体手机验证 App 扫描、连接、写入和响应。

BLE GATT 调试器/实体手机连接才会验证真实 BLE 链路；电脑上的 App 启动测试不能代替这一步。Android 版本可能会要求附近设备/蓝牙权限；iOS 首次使用也会弹出蓝牙权限提示。

## 对接现有 App 前必须核对

- App 扫描过滤条件是否使用同一 Service UUID；有些 App 按设备名扫描，需设置 `BLE_DEVICE_NAME`。
- App 写入的 Characteristic UUID 是否就是 `BLE_COMMAND_UUID`。
- App 发的是 UTF-8 JSON 文本，还是 JSON 外还带换行/长度前缀/二进制封包。
- JSON 字段名是否为 `cmd`。若 App 预设例如 `{"command":"..."}`，需对应改 `handleCommand()`。
- 单次写入长度不得超过协商后的 ATT MTU 可承载长度。本示例缓冲上限为 240 字节；若 App 分片发送，必须按 App 的分片/重组协议实现，不能把每一片单独当成完整 JSON。
- App 如果需要接收响应，请订阅 `BLE_RESPONSE_UUID` 的通知；若 App 没有配置响应特征，可删掉相关响应逻辑。
