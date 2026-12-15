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
| 灯开关 | `{"cmd":"light","state":true,"id":1}`；关灯将 `state` 设为 `false` | 已实现：`true` 转到开灯角并持续保持，`false` 转到关灯角并持续保持；不会自动复位。 |
| 房间舵机 | `{"cmd":"servo","angle":90,"id":2}`；关闭位示例为 `angle:0` | 已实现：直接转到 0–180° 指定角度，用于舵机单独调试。 |
| 空调品牌 | `{"cmd":"ac","action":"brand","value":"gree","id":3}` | 选择通用 GREE 编码器；当前其它品牌返回不支持。 |
| 空调电源 | `{"cmd":"ac","action":"power","state":true,"id":4}` | 发送华为遥控实测的 GREE 制冷 26°C 开机/关机状态帧。 |
| 空调温度 | `{"cmd":"ac","action":"temperature","value":24,"id":5}` | 更新 16–30°C 设定温度并发送完整状态帧。 |
| 空调模式 | `{"cmd":"ac","action":"mode","value":"cool","id":6}` | `auto`、`cool`、`heat`、`dry`、`fan`，更新后发送完整状态帧。 |
| 空调风速 | `{"cmd":"ac","action":"fan","value":"medium","id":7}` | `auto`、`low`、`medium`、`high`，更新后发送完整状态帧。 |
| 空调摆风 | `{"cmd":"ac","action":"swing","value":"vertical","id":8}` | `fixed`、`vertical`、`horizontal`、`both`，更新后发送完整状态帧。 |
| 空调睡眠 | `{"cmd":"ac","action":"sleep","state":true,"id":9}` | 更新睡眠状态并发送完整状态帧。 |
| 空调定时 | 到时 App 发送 `{"cmd":"ac","action":"power","state":false,"id":...}` | 目前由手机本地计时；设置定时本身不发指令，到期才发送关机命令。 |

示例 `id` 仅供说明，实际值由 App 递增生成。固件已实现 `ping`、舵机直接定位、通过舵机机械按压墙壁开关的 `light.state`，以及基于 IRremoteESP8266 的 GREE 空调状态编码与发送。每次空调属性更新都会发送完整状态帧，并重复一次（总计两帧）；此发送次数以实测可正常开关的电源命令为依据，温度、模式、风速、摆风和睡眠也沿用相同发送方式。GREE 电源命令使用华为遥控器采集的制冷 26°C 开机帧 `0x1000400050200A29` 和关机帧 `0x9000400050200A21`。其它品牌暂不发送红外。

## 墙壁灯舵机模块（与 BLE 通讯模块并列）

本项目的墙壁灯执行机构是舵机拨动实体跷板开关。BLE 接收和 JSON 协议见上节；灯控执行要求单独列在本节，后续 ESP 功能开发可按此接口对接。

### 接线与供电

- 舵机信号线接 ESP32-C3 **GPIO4**（PWM）。
- 红外发射模块的 `IN` / `SIG` 信号线接 ESP32-C3 **GPIO5**（`ir_config.h` 中的 `IR_TRANSMIT_PIN`）。GPIO5 与舵机 GPIO4 分开使用。
- 红外模块与 ESP32-C3 必须共地；模块电源按其规格接 3.3V 或 5V。裸红外 LED 不要直接由 GPIO 驱动，应使用三极管/MOSFET 驱动电路和限流电阻。
- 舵机电源正负极接符合舵机规格的独立电源；舵机电源地必须与 ESP32-C3 GND 共地。不要从 ESP32 的 3.3V 引脚给舵机供电。
- 机械臂只接触并按压墙壁开关的绝缘操作面，不接触墙内市电接线端子。先断开灯具电源再安装/调试机械结构。
- 固件启动后舵机先移动到待机角度。确认机械臂不会持续顶住开关，也不会撞到舵机自身限位。

### 可调参数

参数位于同目录的 `light_servo_config.h`：

- `LIGHT_SERVO_PIN`：信号脚，默认 GPIO4。
- `LIGHT_SERVO_INITIAL_ANGLE`：上电初始化位置，当前设置为 75°。
- `LIGHT_SERVO_ON_ANGLE`：开灯后持续保持的位置，当前设置为 30°。
- `LIGHT_SERVO_OFF_ANGLE`：关灯后持续保持的位置，当前设置为 115°。
- `LIGHT_SERVO_SETTLE_MS`：舵机转到目标角后等待执行完成的时间，默认 500 ms；等待后仍保持目标角。
- `LIGHT_SERVO_MIN_PULSE_US` / `LIGHT_SERVO_MAX_PULSE_US`：PWM 脉宽范围，默认 500–2500 μs；只有在核实舵机规格后再调整。

角度是按舵机安装方向给出的初始示例，必须在实际装置上校准。先让舵机臂与开关脱开，使用 `servo.angle` 指令以小步幅校准两个稳定端点；再将 ON/OFF 角分别调到对应开关状态，每次只改几度并观察行程。若两个动作方向与实际开/关相反，可交换 `LIGHT_SERVO_ON_ANGLE` 与 `LIGHT_SERVO_OFF_ANGLE`。不要让舵机堵转或强压开关。

### App 到 ESP 的灯控信号

开灯：`{"cmd":"light","state":true,"id":1}`；关灯：`{"cmd":"light","state":false,"id":2}`。ESP 成功解析后转到对应 ON/OFF 角并持续保持，不回到初始化角；通过 Response 特征返回带 `ok`、`cmd`、`state` 和原 `id` 的 JSON。单独校准角度可写入 `{"cmd":"servo","angle":90,"id":3}`（角度范围 0–180）。

## GREE 红外按键与 BLE JSON 对应

下面的 JSON 都由 ESP 构造完整 GREE 状态帧，并按已确认的方式发送两帧（`send(1)` 表示原帧加一次重复帧）。温度范围为 16–30°C；同一制冷状态下，温度字段按 `温度 - 16` 编码，校验位由库重新计算。26°C 开机帧已实测；用户提供的 27°C、28°C、29°C RAW 可用来核对温度字段。不同模式、风速、睡眠和摆风会改变其它状态位，不能把整帧温度码表套用到这些状态上。

| App 操作 | BLE 写入 JSON | 协议处理 |
|---|---|---|
| 设置温度 | `{"cmd":"ac","action":"temperature","value":29,"id":1}` | 16–30°C，按当前 GREE 状态重算校验后发送 |
| 模式：自动/制冷/制热/除湿/送风 | `{"cmd":"ac","action":"mode","value":"cool","id":2}` | `auto`、`cool`、`heat`、`dry`、`fan` |
| 风速：自动/低/中/高 | `{"cmd":"ac","action":"fan","value":"auto","id":3}` | 也可传协议档位数字字符串 `"0"`–`"3"`；GREE 协议只有自动加三档手动风速 |
| 睡眠开启/取消 | `{"cmd":"ac","action":"sleep","state":true,"id":4}` | `true` 开启，对应睡眠 RAW；`false` 取消睡眠 |
| 上下摆风 | `{"cmd":"ac","action":"swing","value":"up_down","id":5}` | 也兼容 `vertical`；`fixed` 关闭自动摆风 |
| 左右摆风 | `{"cmd":"ac","action":"swing","value":"left_right","id":6}` | 也兼容 `horizontal` |

用户采集的“风速 2/3/4/5/自动”按键 RAW 用于实际状态比对；协议实现可表达的风速为自动、低、中、高四个值，因此 App 应发 `auto`、`low`、`medium`、`high` 或 `"0"`–`"3"`。不要把遥控器上的档位编号 2–5 直接当作四个不同的 GREE 协议档位。

## 安装软件与库

1. 安装 Arduino IDE 2.x。
2. 在 Arduino IDE 的 **Preferences / Settings → Additional Boards Manager URLs** 添加 Espressif 官方稳定版索引：
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. 打开 **Boards Manager**，安装 **esp32 by Espressif Systems**。
4. 打开 **Library Manager**，安装 **NimBLE-Arduino 2.6.0**（作者 h2zero）、**ArduinoJson 7.x**（作者 Benoit Blanchon）、**ESP32Servo** 和 **IRremoteESP8266**（作者 crankyoldgit）。
5. 将整个 `esp32_c3_ble_gatt` 文件夹复制到 Arduino sketchbook 的 `esp32_c3_ble_gatt/` 目录，确认 `.ino` 与 `ble_config.h` 在同一目录。

ESP32 Arduino Core 使用 Boards Manager 的稳定版。本代码使用 NimBLE-Arduino 2.x 的回调接口、ArduinoJson 7 的 `JsonDocument` 接口，以及 IRremoteESP8266 的 `IRGreeAC` 状态编码器。GREE 协议变体当前设为 `YBOFB`，依据华为遥控器采集的完整状态帧选择。电源开关固定使用实测的制冷 26°C 开/关状态帧；温度、模式和风速命令继续通过状态编码器构造状态后发送。请用实际空调验证效果。可在 `ir_config.h` 修改 `IR_GREE_REMOTE_MODEL`.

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
