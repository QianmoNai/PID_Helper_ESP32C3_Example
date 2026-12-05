# ESP32-C3 PID Helper 电机控制固件

[English](README.md) | **简体中文**

面向 ESP32-C3 的 ESP-IDF 固件，实现 PID Helper 上位机协议。协议链路是 UART1，115200 8N1（TX GPIO8，RX GPIO9）。USB Serial/JTAG 是 `idf.py monitor` 使用的控制台，不是协议口。固件通过 I2C 读取 AS5600 磁编码器，并用 LEDC PWM 以电压型 FOC 驱动三相逆变级。

固件持续发送 36 字节 PID Helper 遥测帧，并接收 [SERIAL_PROTOCOL.md](doc/SERIAL_PROTOCOL.md)（[中文原文](doc/下位机串口协议实现说明.md)）中的 17 字节命令帧。支持的命令是 `PID`、`MODE`、`OUT`、`SP` 和 `APPMODE`。命令被应用或拒绝后，各返回一帧 20 字节 ACK。

## 默认硬件

| 功能 | ESP32-C3 GPIO | 说明 |
| --- | ---: | --- |
| USB Serial/JTAG | 片内 USB | 控制台、烧录和监视。不是 PID Helper 链路 |
| 协议 UART TX | GPIO8 | UART1 TX，115200 8N1。strapping 引脚 |
| 协议 UART RX | GPIO9 | UART1 RX，115200 8N1。strapping 引脚 |
| AS5600 SDA | GPIO4 | I2C 主机，使能内部上拉 |
| AS5600 SCL | GPIO5 | 400 kHz |
| PWM A 相 | GPIO6 | LEDC 通道 0 |
| PWM B 相 | GPIO7 | LEDC 通道 1 |
| PWM C 相 | GPIO10 | LEDC 通道 2 |
| 驱动使能 | GPIO3 | 高电平有效 |

改接线前先改 `main/app_config.h`。GPIO8 和 GPIO9 是 ESP32-C3 的 strapping 引脚。使用这些引脚前核对板级原理图和芯片数据手册，尤其是启动配置引脚和 USB 相关引脚。

本 ESP32-C3 示例按 STM32H7 参考工程的 3PWM 方式接线：

| STM32H7 参考 | ESP32-C3 | 接到 |
| --- | --- | --- |
| USART1 PA9/PA10 | UART1 GPIO8/GPIO9 | PID Helper 串口协议，115200 8N1 |
| I2C1 PB7/PB6 | GPIO4/GPIO5 | AS5600 SDA/SCL |
| TIM8_CH1 PC6 | GPIO6 | 电机驱动 PWM/IN A |
| TIM8_CH2 PC7 | GPIO7 | 电机驱动 PWM/IN B |
| TIM8_CH3 PC8 | GPIO10 | 电机驱动 PWM/IN C |
| PC9 使能 | GPIO3 | 电机驱动 EN，高电平有效 |

ESP32-C3、AS5600、电机驱动逻辑地和电机电源地必须共地。不要把电机相线直接接到 ESP32-C3，应接到三相驱动的输出端子。

[doc/README.md](doc/README.md) 里保留的 STM32H7 说明描述的是那份参考工程。`Core/`、`User/` 等路径不在本仓库中。

## 控制行为

上电默认是闭环速度模式，速度目标为 `0.0 rad/s`。初始化 AS5600 期间，驱动使能脚保持关闭。随后的对齐会打开驱动并使轴转动。编码器读不到，或 FOC 对齐失败时，驱动保持关闭，遥测仍继续发送。对齐成功后，使能脚保持打开。控制任务先等待 1 s，再经过 1 s 预热。预热期间不执行控制步进，也不关闭驱动。预热结束后开始闭环控制。

`MODE=1` 进入开环电压输出。此模式下 `OUT` 在限压后应用请求的 `Uq`，`SP` 会被拒绝。`MODE=0` 进入闭环。此模式下接受 `SP`，拒绝 `OUT`。

`APPMODE=0` 是速度环语义：`PID` 更新共用的速度 PID，`SP` 单位是 `rad/s`。`APPMODE=1` 是单圈位置环语义：`PID` 更新位置 PID，`SP` 是角度目标，经 `app_normalize_degree()` 加减 360 度，直到落在 `(-180, 180]`。`-180` 会存成 `180`。位置误差取最短角距离。

## 关键默认值

下表是 `main/app_config.h` 中的宏。

| 设置 | 值 |
| --- | ---: |
| 控制周期 | 1 ms |
| 遥测周期 | 20 ms |
| PWM 频率 | 20 kHz |
| PWM 分辨率 | 11-bit |
| 电源电压 | 12.0 V |
| 限压 | 6.0 V |
| 对齐电压 | 6.0 V |
| 电机极对数 | 7 |
| 位置环速度限幅 | 10.0 rad/s |
| 默认速度目标 | 0.0 rad/s |

## 构建

```sh
idf.py set-target esp32c3
idf.py build
```

## 烧录

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

串口名取决于主机系统和板载 USB 桥。ESP32-C3 片内 USB Serial/JTAG 在 Linux 上经常显示为 `/dev/ttyACM*`。这个口是控制台。PID Helper 上位机应接 UART1（GPIO8 TX，GPIO9 RX），不要接控制台口。

## 主机侧协议检查

协议组帧代码是普通 C，附带一个小型主机测试：

```sh
gcc -std=c11 -Wall -Wextra -I main tests/protocol_host_test.c main/pid_helper_protocol.c -lm -o /tmp/protocol_host_test
/tmp/protocol_host_test
```

## 文档

GitHub 默认显示英文总览 [README.md](README.md)。本文件是同一份总览的中文版本。[doc/README.md](doc/README.md) 是 `doc/` 的索引。

| 文档 | 语言 |
| --- | --- |
| [串口协议](doc/SERIAL_PROTOCOL.md) | 上位机协议说明的英文译本 |
| [下位机串口协议实现说明](doc/下位机串口协议实现说明.md) | 中文原文 |

## 安全说明

这是没有电流采样、也没有电流环的电压型 FOC。对齐会打开驱动并使轴转动。首次上电请把限压保持在较低值，固定好电机，并在提高限压或带载之前确认相序、驱动使能极性、电源电压和编码器方向。
