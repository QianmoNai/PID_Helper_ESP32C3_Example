# Documentation

**English** | [简体中文](#zh-cn)

[English overview](../README.md) · [中文总览](../README.zh-CN.md)

<a id="english"></a>

GitHub shows the root [README.md](../README.md) by default. This directory keeps the Chinese protocol note and a preserved STM32H7 reference. The English protocol page is a translation of that note, not a different protocol.

## English map

| Guide | What it covers |
| --- | --- |
| [SERIAL_PROTOCOL.md](SERIAL_PROTOCOL.md) | English translation of the host serial-protocol requirements |
| [下位机串口协议实现说明.md](下位机串口协议实现说明.md) | Chinese protocol note, kept as the original |
| [This firmware](#this-firmware) | How this ESP32-C3 tree fills the protocol fields |
| [STM32H7 reference](#stm32h7-reference) | Preserved STM32H723 notes. Those paths are not in this repository |

<a id="this-firmware"></a>

## This firmware

Checked against `main/app_config.h`, `main/main.c`, `main/app_controller.c`, `main/as5600_dev.c`, `main/foc_dev.c`, and `main/pid_lib.c`.

The protocol bytes use UART1, 115200 8N1, TX GPIO8, RX GPIO9. USB Serial/JTAG is the console (`sdkconfig.defaults` sets `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`) and is the port `idf.py monitor` opens. It is not the PID Helper link.

AS5600 7-bit address is `0x36`. Status is register `0x0B`. Raw angle is register `0x0C` (12-bit count, 4096 counts per turn). I2C is port 0, GPIO4 SDA, GPIO5 SCL, 400 kHz, internal pull-ups on. Shaft speed for the speed loop is a low-pass of the shortest-angle delta, time constant `0.01 s`.

| Setting | Value in this tree |
| --- | ---: |
| Control period | 1 ms |
| Telemetry period | 20 ms |
| Supply voltage | 12.0 V |
| Voltage limit | 6.0 V |
| Alignment voltage | 6.0 V |
| Pole pairs | 7 |
| Default mode | closed loop, speed loop, speed target `0.0 rad/s` |
| Speed PID `Kp / Ki / Kd` | `0.08 / 0.002 / 0` |
| Speed PID integral limit | `3000` |
| Position PID `Kp / Ki / Kd` | `5.0 / 0 / 0` |
| Position output limit | `10.0 rad/s` |
| Position integral limit | `1000` |

`pid_update()` adds the raw error into the integrator and takes the derivative as the difference of successive errors. It does not multiply or divide by `dt`.

The telemetry task is created after alignment and then sends a 36-byte frame every 20 ms. It also sends while the driver is held off after a failed encoder init or a failed alignment. Alignment runs before that task exists, so the motion during alignment is not in the telemetry. Until the first `app_controller_step()`, the telemetry fields remain the zeros from initialization. `timestamp_ms` is `esp_timer_get_time() / 1000` on each control step.

| Field | Closed speed loop (`APPMODE=0`) | Closed position loop (`APPMODE=1`) |
| --- | --- | --- |
| `actual` | Filtered shaft speed, `rad/s` | Single-turn angle, degree, `(-180, 180]` |
| `target` | Speed target, `rad/s` | Position target, degree, `(-180, 180]` |
| `input` | Speed-loop `Uq`, volts | Position-loop speed command, `rad/s` |
| `error` | Target speed minus actual speed, `rad/s` | Shortest angle error, degree |
| `kp/ki/kd` | Speed PID gains now in use | Position PID gains now in use |

`app_normalize_degree()` subtracts or adds 360 degrees until the value is in `(-180, 180]`. An input of `-180` is stored as `180`.

In open loop (`MODE=1`), `input` is the applied `Uq` after clamping to `±` the voltage limit, for either application mode. `OUT` is rejected outside open loop. `SP` is rejected outside closed loop. A rejected `OUT` or `SP` still returns a 20-byte ACK with status `0` and the value already in use (`open_uq`, or the current speed or position target). The reference pseudocode in the protocol note shows `0` for those rejections. `PID`, `MODE`, and `APPMODE` ACK after the change is stored. `MODE` and `APPMODE` use the same `>= 0.5` threshold as that pseudocode. An unknown command does not return an ACK. A bad checksum drops the frame. If the controller lock is not acquired within 50 ms, the firmware still returns a failure ACK with `value` 0. This tree does not send the image preamble from the protocol note.

Alignment (`foc_align_sensor()`) drives the enable pin active and moves the shaft at the alignment voltage. If the encoder cannot be read, alignment is skipped and the driver stays off. If alignment fails, the driver is turned off. After success the enable pin stays active. The control task then waits 1 s and spends another 1 s in warmup without calling `app_controller_step()`. Warmup does not change the enable pin. Closed-loop steps start after that warmup.

<a id="zh-cn"></a>

## 简体中文

[English](#english) | **简体中文**

GitHub 默认显示根目录 [README.md](../README.md)。本目录保留中文协议说明，并保留一份 STM32H7 参考。英文协议页是该说明的译本，不是另一套协议。

## 中文索引

| 文档 | 内容 |
| --- | --- |
| [SERIAL_PROTOCOL.md](SERIAL_PROTOCOL.md) | 上位机串口协议要求的英文译本 |
| [下位机串口协议实现说明.md](下位机串口协议实现说明.md) | 中文协议原文 |
| [本仓库固件](#this-firmware-zh) | 本 ESP32-C3 工程如何填写协议字段 |
| [STM32H7 参考](#stm32h7-reference) | 保留的 STM32H723 说明。这些路径不在本仓库中 |

<a id="this-firmware-zh"></a>

## 本仓库固件

以下内容对照 `main/app_config.h`、`main/main.c`、`main/app_controller.c`、`main/as5600_dev.c`、`main/foc_dev.c` 和 `main/pid_lib.c`。

协议字节走 UART1，115200 8N1，TX GPIO8，RX GPIO9。USB Serial/JTAG 是控制台（`sdkconfig.defaults` 中为 `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`），也是 `idf.py monitor` 打开的口，不是 PID Helper 链路。

AS5600 的 7 位地址是 `0x36`。状态寄存器是 `0x0B`。原始角度寄存器是 `0x0C`（12 位，每圈 4096 计数）。I2C 使用端口 0，SDA GPIO4，SCL GPIO5，400 kHz，打开内部上拉。速度环使用的轴速度，是最短角增量经过时间常数 `0.01 s` 的低通滤波后的值。

| 设置 | 本仓库中的值 |
| --- | ---: |
| 控制周期 | 1 ms |
| 遥测周期 | 20 ms |
| 电源电压 | 12.0 V |
| 限压 | 6.0 V |
| 对齐电压 | 6.0 V |
| 极对数 | 7 |
| 默认模式 | 闭环、速度环，速度目标 `0.0 rad/s` |
| 速度 PID `Kp / Ki / Kd` | `0.08 / 0.002 / 0` |
| 速度 PID 积分限幅 | `3000` |
| 位置 PID `Kp / Ki / Kd` | `5.0 / 0 / 0` |
| 位置环输出限幅 | `10.0 rad/s` |
| 位置 PID 积分限幅 | `1000` |

`pid_update()` 把原始误差累加进积分项，微分取相邻两次误差之差，不乘也不除 `dt`。

遥测任务在对齐之后创建，然后每 20 ms 发送一帧 36 字节。编码器初始化失败或对齐失败、驱动保持关闭时，它也会发送。对齐发生在该任务创建之前，所以对齐过程中的转动不会进入遥测。第一次 `app_controller_step()` 之前，遥测字段保持初始化时的 0。`timestamp_ms` 在每次控制步进时取 `esp_timer_get_time() / 1000`。

| 字段 | 闭环速度环（`APPMODE=0`） | 闭环位置环（`APPMODE=1`） |
| --- | --- | --- |
| `actual` | 滤波后的轴速度，`rad/s` | 单圈角度，度，`(-180, 180]` |
| `target` | 速度目标，`rad/s` | 位置目标，度，`(-180, 180]` |
| `input` | 速度环 `Uq`，伏特 | 位置环输出的速度指令，`rad/s` |
| `error` | 目标速度减实际速度，`rad/s` | 最短角度误差，度 |
| `kp/ki/kd` | 当前生效的速度 PID | 当前生效的位置 PID |

`app_normalize_degree()` 通过加减 360 度把角度收进 `(-180, 180]`。输入 `-180` 会存成 `180`。

开环（`MODE=1`）时，无论哪种应用模式，`input` 都是限压到电压限幅正负范围内之后实际应用的 `Uq`。非开环时 `OUT` 被拒绝。非闭环时 `SP` 被拒绝。被拒绝的 `OUT` 或 `SP` 仍返回 20 字节 ACK，状态为 `0`，`value` 为当前已经在用的值（`open_uq`，或当前速度目标 / 位置目标）。协议说明里的参考伪代码对这些拒绝写的是 `0`。`PID`、`MODE` 和 `APPMODE` 在新值写入后 ACK。`MODE` 和 `APPMODE` 与该伪代码一样，用 `>= 0.5` 作为阈值。未知命令不回 ACK。校验和错误则丢弃该帧。若 50 ms 内拿不到控制器锁，固件仍返回失败 ACK，`value` 为 0。本仓库不发送协议说明中的图片前导帧。

对齐（`foc_align_sensor()`）会拉高使能脚，并以对齐电压转动电机轴。编码器读不到时跳过对齐，驱动保持关闭。对齐失败时关闭驱动。对齐成功后使能脚保持打开。控制任务随后等待 1 s，再预热 1 s，预热期间不调用 `app_controller_step()`，也不改变使能脚。预热结束后开始闭环步进。

<a id="stm32h7-reference"></a>

# STM32H7 参考说明

> **Scope:** The text below is a preserved STM32H723 reference. It is not the ESP32-C3 firmware in this repository. `Core/`, `User/`, and `STM32H723XG_FLASH.ld` are not in this tree. The `3.0 V` limits and `5.0 rad/s` default speed in that note are not the values in `main/app_config.h` (`6.0 V` voltage limit and alignment voltage, `0.0 rad/s` speed target). The protocol port in this tree is UART1 on GPIO8/GPIO9.
>
> **范围：** 以下文字是保留的 STM32H723 参考说明，不是本仓库的 ESP32-C3 固件。`Core/`、`User/`、`STM32H723XG_FLASH.ld` 不在本仓库中。其中的限压 `3.0 V` 和默认速度 `5.0 rad/s` 不是 `main/app_config.h` 的值（本仓库限压和对齐电压为 `6.0 V`，默认速度目标为 `0.0 rad/s`）。本仓库的协议口是 UART1 GPIO8/GPIO9。

参考工程基于 STM32H723 + HAL。说明中的行为包括串口 DMA 协议、AS5600 DMA 读取、电压型 FOC、速度闭环，以及单圈位置-速度双闭环。

参考工程入口在 `Core/Src/main.c`，可移植驱动和控制模块主要放在 `User/` 目录。

## 功能概览

- 使用 `USART1 + DMA + IDLE` 接收上位机命令，使用 DMA 队列发送 ACK 和遥测。
- 使用 `I2C1 + DMA` 读取 AS5600 编码器角度。
- 使用 `TIM8_CH1/CH2/CH3` 输出三相 PWM。
- 使用 `PC9` 控制电机驱动使能，高电平使能，低电平失能。
- 支持开环力矩输出、速度单闭环、位置-速度双闭环三种运行方式。
- 速度环和位置双环的内层速度环共用同一个 `FOC.speed_pid`。
- 位置环使用 AS5600 单圈角度，协议单位为 degree，范围为 `[-180, 180]`。

## 硬件连接

| 功能 | 外设 | 引脚 |
| --- | --- | --- |
| 串口 TX | USART1_TX | PA9 |
| 串口 RX | USART1_RX | PA10 |
| AS5600 SCL | I2C1_SCL | PB6 |
| AS5600 SDA | I2C1_SDA | PB7 |
| 三相 PWM A | TIM8_CH1 | PC6 |
| 三相 PWM B | TIM8_CH2 | PC7 |
| 三相 PWM C | TIM8_CH3 | PC8 |
| 电机使能 | GPIO Output | PC9 |

串口参数当前为 `115200, 8N1`。AS5600 默认 7bit 地址为 `0x36`，读取寄存器为 `RAW_ANGLE` 高字节地址 `0x0C`。

## 目录结构

| 路径 | 作用 |
| --- | --- |
| `Core/Src/main.c` | 主流程、协议回调、控制调度、UART DMA 收发队列 |
| `User/pid_helper_protocol.c/.h` | PID Helper 串口协议解析、ACK、遥测帧构建 |
| `User/as5600_dev.c/.h` | AS5600 编码器 DMA 读取、角度和速度计算 |
| `User/foc_dev.c/.h` | FOC、速度环、位置-速度双环、对齐校准 |
| `User/pid_lib.c/.h` | 通用 PID 计算模块 |
| `User/filter_lib.c/.h` | 滤波工具 |
| `STM32H723XG_FLASH.ld` | 链接脚本，包含 `.dma_buffer > RAM_D2` |
| `CMakeLists.txt` | 顶层 CMake，手动加入 `User/*.c` 和 `User` include 路径 |

## 主程序运行流程

1. 初始化 HAL、时钟、GPIO、DMA、TIM8、I2C1、USART1。
2. 初始化 PID Helper 协议应用层，默认 `MODE=closed`，`APPMODE=speed-loop`。
3. 拉低 `PC9`，先关闭电机驱动。
4. 配置 AS5600，并启动一次 I2C DMA 读取。
5. 初始化 FOC，设置电源电压、限压、极对数和对齐电压。
6. 读取几次编码器，拉高 `PC9` 使能驱动。
7. 执行 `FOC_AlignmentSensor()`，完成电角度零位和方向校准。
8. 校准成功后初始化速度环 PID 和位置环 PID。
9. 启动 USART1 的 `ReceiveToIdle_DMA` 接收。
10. 主循环中每 1ms 尝试读取 AS5600，每次编码器有新数据后执行一次控制环。
11. 主循环持续解析串口命令，并按周期发送遥测帧。

注意：上电后会执行电机校准，电机会缓慢转动并可能有噪声。调试时应保证电机固定可靠，限压和电源参数正确。

## 控制模式

系统有两个概念：`MODE` 和 `APPMODE`。

| 字段 | 值 | 含义 |
| --- | --- | --- |
| `MODE` | `0` | 闭环控制 |
| `MODE` | `1` | 开环力矩输出 |
| `APPMODE` | `0` | 当前调参对象和 `SP` 语义为速度环 |
| `APPMODE` | `1` | 当前调参对象和 `SP` 语义为位置环 |

组合后的行为：

| 组合 | 行为 |
| --- | --- |
| `MODE=closed, APPMODE=speed-loop` | 速度单闭环，速度 PID 输出 `Uq` |
| `MODE=closed, APPMODE=position-loop` | 位置-速度双闭环，位置环输出目标速度，速度环输出 `Uq` |
| `MODE=open` | 开环模式，`OUT` 直接控制 `Uq` |

速度环反馈使用 `AS5600.speed_filted`。位置环反馈使用 `AS5600.angle_raw` 单圈机械角度，不使用多圈 `angle_consequent` 做位置闭环。

## 位置环规则

位置模式下，上位机发送和接收的角度单位是 degree，范围固定为 `[-180, 180]`。

- `APPMODE=1` 时，`SP arg0` 表示目标单圈角度，单位 degree。
- 下位机会先把目标角度归一化到 `[-180, 180]`，再转换为内部 rad。
- 内部位置误差为最短角度差，范围为 `[-PI, PI]`。
- 位置 PID 输出的是目标速度，单位 `rad/s`，再交给共享速度环 PID。

示例：

| 当前角度 | 目标角度 | 位置误差 |
| --- | --- | --- |
| `179 deg` | `-179 deg` | `+2 deg` |
| `-170 deg` | `170 deg` | `-20 deg` |
| `10 deg` | `170 deg` | `+160 deg` |

## 串口协议

命令帧固定 17 字节：

```text
AA 55 cmd seq arg0 arg1 arg2 sum
```

- `arg0/arg1/arg2` 为 `float32 little-endian`。
- `sum` 为前 16 字节逐字节累加后的低 8 位。
- ACK 和遥测帧使用尾标 `00 00 80 7F`。

当前命令：

| cmd | 命令 | arg0 | arg1 | arg2 |
| --- | --- | --- | --- | --- |
| `1` | `PID` | `kp` | `ki` | `kd` |
| `2` | `MODE` | `0=closed, 1=open` | `0` | `0` |
| `3` | `OUT` | 开环 `Uq` | `0` | `0` |
| `4` | `SP` | 速度目标或位置目标 | `0` | `0` |
| `5` | `APPMODE` | `0=speed-loop, 1=position-loop` | `0` | `0` |

`PID` 和 `SP` 的实际作用由当前 `APPMODE` 决定：

| APPMODE | PID 修改对象 | SP 单位和含义 |
| --- | --- | --- |
| `0` | 共享速度环 `FOC.speed_pid` | 目标速度，单位 `rad/s` |
| `1` | 位置环 `FOC.position_pid` | 目标单圈角度，单位 degree，范围 `[-180, 180]` |

## 遥测数据

遥测帧固定 36 字节：

```text
timestamp_ms, actual, target, input, error, p, i, d, tail
```

速度模式下：

| 字段 | 含义 |
| --- | --- |
| `actual` | 当前速度，单位 `rad/s` |
| `target` | 目标速度，单位 `rad/s` |
| `input` | 速度环输出 `Uq` |
| `error` | 速度误差 |
| `p/i/d` | 共享速度环 PID 参数 |

位置模式下：

| 字段 | 含义 |
| --- | --- |
| `actual` | 当前单圈角度，单位 degree，范围 `[-180, 180]` |
| `target` | 目标单圈角度，单位 degree，范围 `[-180, 180]` |
| `input` | 位置环输出的目标速度，单位 `rad/s` |
| `error` | 最短角度误差，单位 degree，范围 `[-180, 180]` |
| `p/i/d` | 位置环 PID 参数 |

## 关键参数

这些参数在 `Core/Src/main.c` 的 `USER CODE BEGIN PD` 中定义：

| 宏 | 当前值 | 说明 |
| --- | --- | --- |
| `AS5600_POLL_PERIOD_MS` | `1ms` | 编码器读取周期 |
| `FOC_SPEED_LOOP_PERIOD_MS` | `1ms` | 控制环周期 |
| `FOC_SUPPLY_VOLTAGE_V` | `12.0V` | 电源电压 |
| `FOC_VOLTAGE_LIMIT_V` | `3.0V` | FOC 输出限压 |
| `FOC_ALIGNMENT_VOLTAGE_V` | `3.0V` | 校准电压 |
| `FOC_SPEED_TARGET_RAD_PER_S` | `5.0 rad/s` | 默认速度目标 |
| `FOC_POSITION_SPEED_LIMIT_RAD_PER_S` | `10.0 rad/s` | 位置环输出速度限幅 |
| `FOC_MOTOR_POLE_PAIRS` | `7` | 电机极对数 |
| `PID_HELPER_TELEMETRY_PERIOD_MS` | `20ms` | 遥测周期 |

## 构建

工程使用 CMake + Ninja，预设文件为 `CMakePresets.json`。

```powershell
cmake --preset Debug
cmake --build --preset Debug
```

如果完整构建在本机环境中长时间无输出，可先用 `build/Debug/compile_commands.json` 做单文件编译检查。之前调试时发现完整 `ninja` 在该环境中偶尔看起来像卡住，单文件编译更适合快速检查语法问题。

## CubeMX 再生成注意事项

- `Core/Src/main.c` 的业务代码主要放在 `USER CODE` 区域，通常可被 CubeMX 保留。
- `Core/Src/i2c.c` 中 I2C1 EV/ER 中断启用代码在 `USER CODE` 区域，重新生成后仍建议复查。
- `User/` 目录是自定义代码目录，通常不会被 CubeMX 覆盖。
- 顶层 `CMakeLists.txt` 已手动加入 `User/*.c` 和 `User` include 路径，重新生成工程后要确认这些条目仍存在。
- `STM32H723XG_FLASH.ld` 中的 `.dma_buffer > RAM_D2` 对 H7 DMA 很关键，重新生成链接脚本后要确认没有丢失。

## 调试建议

- 电机不动时，先确认 `PC9` 是否为高电平，驱动是否已经使能。
- AS5600 没有数据时，检查 `PB6/PB7` 接线、上拉电阻、I2C 地址 `0x36`，以及 `I2C1_EV_IRQn/I2C1_ER_IRQn` 是否启用。
- 串口无 ACK 时，检查 `PA9/PA10` 是否交叉连接、波特率是否为 `115200`、上位机帧校验和是否正确。
- 方向反了时，优先检查 `FOC_AlignmentSensor()` 校准结果和 `FOC.dir`。
- 位置跨越 `180/-180` 边界时，当前代码应走最短方向；如果出现反向长路，重点检查上位机是否在 `APPMODE=1` 后再发送 degree 单位的 `SP`。

## 当前实现限制

- 当前是电压型 FOC，没有接入电流采样，也没有电流环。
- 位置模式只做单圈机械角度控制，不支持多圈位置定位。
- 速度环和位置双环内层速度环共用同一套速度 PID 参数。
- 上电后会自动校准，校准期间电机会运动，不能在负载或机械限位不安全的条件下直接上电测试。
