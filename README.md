# ESP32-C3 PID Helper Motor Control Firmware

ESP-IDF firmware for the PID Helper upper-computer protocol on ESP32-C3. It uses USB Serial/JTAG for the protocol link, reads an AS5600 magnetic encoder over I2C, and drives a three-phase inverter with LEDC PWM using voltage-mode FOC.

The firmware continuously emits PID Helper 36-byte telemetry frames and accepts the 17-byte command frame format documented in `doc/下位机串口协议实现说明.md`. Supported commands are `PID`, `MODE`, `OUT`, `SP`, and `APPMODE`, each returning a 20-byte ACK after the command is applied or rejected.

## Default Hardware

| Function | ESP32-C3 GPIO | Notes |
| --- | ---: | --- |
| USB Serial/JTAG | native USB | Used for PID Helper protocol |
| AS5600 SDA | GPIO4 | I2C master, internal pullups enabled |
| AS5600 SCL | GPIO5 | 400 kHz |
| PWM phase A | GPIO6 | LEDC channel 0 |
| PWM phase B | GPIO7 | LEDC channel 1 |
| PWM phase C | GPIO10 | LEDC channel 2 |
| Driver enable | GPIO3 | Active high |

Change these defaults in `main/app_config.h` before wiring a different board. Check the board schematic before using these pins, especially boot strapping pins and USB-related pins.

This ESP32-C3 example is wired as the 3PWM equivalent of the STM32H7 reference project:

| STM32H7 reference | ESP32-C3 port | Connect to |
| --- | --- | --- |
| USART1 PA9/PA10 | native USB Serial/JTAG | PID Helper serial protocol |
| I2C1 PB7/PB6 | GPIO4/GPIO5 | AS5600 SDA/SCL |
| TIM8_CH1 PC6 | GPIO6 | Motor driver PWM/IN A |
| TIM8_CH2 PC7 | GPIO7 | Motor driver PWM/IN B |
| TIM8_CH3 PC8 | GPIO10 | Motor driver PWM/IN C |
| PC9 enable | GPIO3 | Motor driver EN, active high |

The ESP32-C3, AS5600, motor driver logic ground, and motor power supply ground must be common. Do not connect the motor phases directly to the ESP32-C3; connect them to the three-phase driver output terminals.

## Control Behavior

Startup defaults to closed-loop speed mode with a `5.0 rad/s` target. The driver enable pin is held disabled while the AS5600 is initialized; if the encoder cannot be read or FOC alignment fails, the motor remains disabled while telemetry continues.

`MODE=1` enters open-loop voltage output. In this mode `OUT` applies the requested `Uq` after voltage limiting, and `SP` is rejected. `MODE=0` enters closed loop. In this mode `SP` is accepted and `OUT` is rejected.

`APPMODE=0` selects speed-loop semantics: `PID` updates the shared speed PID and `SP` is in `rad/s`. `APPMODE=1` selects single-turn position-loop semantics: `PID` updates the position PID and `SP` is a degree target normalized to `[-180, 180]`; the position error uses the shortest angular distance.

## Key Defaults

| Setting | Value |
| --- | ---: |
| Control period | 1 ms |
| Telemetry period | 20 ms |
| PWM frequency | 20 kHz |
| PWM resolution | 11-bit |
| Supply voltage | 12.0 V |
| Voltage limit | 3.0 V |
| Alignment voltage | 3.0 V |
| Motor pole pairs | 7 |
| Position loop speed limit | 10.0 rad/s |

## Build

```sh
idf.py set-target esp32c3
idf.py build
```

## Flash

```sh
idf.py -p /dev/ttyACM0 flash monitor
```

The serial port name depends on the host OS and board USB bridge. ESP32-C3 native USB Serial/JTAG often appears as `/dev/ttyACM*` on Linux.

## Host Protocol Check

The protocol framing code is plain C and has a small host-side test:

```sh
gcc -std=c11 -Wall -Wextra -I main tests/protocol_host_test.c main/pid_helper_protocol.c -lm -o /tmp/protocol_host_test
/tmp/protocol_host_test
```

## Safety Notes

This is voltage-mode FOC without current sensing or a current loop. Keep the voltage limit low for first power-up, secure the motor, and verify phase order, driver enable polarity, power voltage, and encoder direction before increasing limits or attaching a load.
