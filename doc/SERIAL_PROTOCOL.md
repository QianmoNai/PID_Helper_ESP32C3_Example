# PID Helper device serial protocol

**English** | [简体中文](下位机串口协议实现说明.md)

This page is an English translation of [下位机串口协议实现说明.md](下位机串口协议实现说明.md). The Chinese note is the original. The text below states what the PID Helper upper computer requires from a device. It is not a second protocol.

On this ESP32-C3 firmware the same bytes are carried on UART1, 115200 8N1, TX GPIO8, RX GPIO9. USB Serial/JTAG is the console, not this link. How this tree fills the fields, and the values in `main/app_config.h`, are in [This firmware](README.md#this-firmware).

## 1. Purpose

This note is for device and firmware developers. It describes the serial protocol, command handling, and feedback the current PID Helper upper computer needs in order to provide every feature.

A device that completes every host feature actually has to supply only three kinds of data:

1. Continuous sample frames in the fixed format
2. Correct parsing of the five control commands the host sends
3. An ACK returned after the command has really taken effect

Notes:

- The three PID coefficients are written `Kp / Ki / Kd` below
- The field names inside the current code are still `p / i / d`
- Where this note writes `Kp / Ki / Kd`, the code fields are `p / i / d`

If those three parts are implemented correctly, the host can provide:

- Live charts
- Stream details
- PID parameter download
- Enter open loop
- Fixed output
- Return to closed loop
- Closed-loop target setting
- Application-mode switching
- Auto identification
- Closed-loop step-response test
- Closed-loop auto tuning

One-click auto identification in the current host code is enabled only in the `speed-loop` application mode. In `position-loop` the host tells the user to use the step-response test or closed-loop auto tuning.

## 2. Protocol overview

### 2.1 Byte order

- Every multi-byte number is sent little-endian
- The first sample-frame field, `timestamp_ms`, is `uint32` little-endian
- The next seven sample-frame fields are `float32` little-endian
- All four ACK fields are `float32` little-endian
- `arg0` / `arg1` / `arg2` in a control command are `float32` little-endian

### 2.2 Frame types

The host and the device exchange three kinds of normal frames:

```text
Upstream sample frame: [timestamp_ms, actual, target, input, error, kp, ki, kd] + tail
Upstream ACK frame:    [commandId, statusCode, value, seq] + tail
Downstream command:    AA 55 + cmd + seq + arg0 + arg1 + arg2 + sum
```

### 2.3 Frame tail

Sample frames and ACK frames share a 4-byte tail:

```text
00 00 80 7F
```

Its bit pattern equals:

```text
0x7F800000
```

## 3. What the host receives from the device

This is what the device must send to the host.

### 3.1 Sample frame

Fixed layout:

```text
[timestamp_ms, actual, target, input, error, kp, ki, kd] + tail
```

| Order | Field | Type | Meaning |
| --- | --- | --- | --- |
| 0 | `timestamp_ms` | `uint32` | Device sample timestamp, milliseconds |
| 1 | `actual` | `float32` | Current measured value |
| 2 | `target` | `float32` | Current target |
| 3 | `input` | `float32` | Current control output / actuator input |
| 4 | `error` | `float32` | Current error. `target - actual` is the suggested definition |
| 5 | `kp` | `float32` | `Kp` that is actually in effect |
| 6 | `ki` | `float32` | `Ki` that is actually in effect |
| 7 | `kd` | `float32` | `Kd` that is actually in effect |

The sample payload is fixed at 32 bytes:

```text
4 bytes (timestamp_ms) + 7 * 4 bytes (float32) = 32 bytes
```

A full frame is:

```text
32 + 4 (tail) = 36 bytes
```

Device requirements:

- Sample frames must be sent continuously, not only after a command
- `kp` / `ki` / `kd` must be the values actually in effect, not an echo of the last command
- `target` must be the target the controller is really using
- `input` must be the control value really applied to the actuator
- `timestamp_ms` must increase monotonically, in milliseconds

Notes:

- The host charts mainly use the receive time `receivedAt`
- Auto identification and tuning analysis consult `timestamp_ms`
- `timestamp_ms` should therefore be real, continuous, and steady

### 3.2 Sample-frame example

```text
timestamp_ms = 1234
actual       = 11.75
target       = 12.5
input        = 0.375
error        = 0.75
kp           = 1.2
ki           = 0.35
kd           = 0.08
```

Full byte stream:

```text
D2 04 00 00 00 00 3C 41 00 00 48 41 00 00 C0 3E 00 00 40 3F 9A 99 99 3F 33 33 B3 3E 0A D7 A3 3D 00 00 80 7F
```

### 3.3 ACK frame

Fixed layout:

```text
[commandId, statusCode, value, seq] + tail
```

| Order | Field | Type | Meaning |
| --- | --- | --- | --- |
| 0 | `commandId` | `float32` (integer value) | Command ID |
| 1 | `statusCode` | `float32` (integer value) | `1` = success, `0` = failure |
| 2 | `value` | `float32` | Extra return value |
| 3 | `seq` | `float32` (integer value) | Must echo the sequence number from the command frame |

Command IDs:

| `commandId` | Command |
| --- | --- |
| `1` | `PID` |
| `2` | `MODE` |
| `3` | `OUT` |
| `4` | `SP` |
| `5` | `APPMODE` |

`value` conventions:

| Command | Meaning of `value` |
| --- | --- |
| `PID` | Return `0` |
| `MODE` | `1` = open, `0` = closed |
| `OUT` | The output value that was actually applied |
| `SP` | The target that was actually applied |
| `APPMODE` | `1` = position-loop, `0` = speed-loop |

ACK requirements:

- Return the ACK only after the command has really taken effect
- The ACK must carry the same `seq`
- The host checks `commandId` and `seq` together
- The host ACK timeout is `1500 ms`
- Return the ACK within `200 ms` when possible, and no later than `1500 ms`
- If the command is rejected, return `statusCode = 0`

### 3.4 ACK example

`MODE` succeeded, the device is in open loop, sequence `10`, return value `1.0`:

```text
[2.0, 1.0, 1.0, 10.0] + tail
```

Full byte stream:

```text
00 00 00 40 00 00 80 3F 00 00 80 3F 00 00 20 41 00 00 80 7F
```

## 4. Control protocol from the host to the device

This is the command frame the device must parse.

### 4.1 Fixed command layout

A command frame is 17 bytes:

```text
AA 55 cmd seq arg0 arg1 arg2 sum
```

| Field | Length | Type | Meaning |
| --- | --- | --- | --- |
| `AA 55` | 2 bytes | raw bytes | Header |
| `cmd` | 1 byte | `uint8` | Command ID |
| `seq` | 1 byte | `uint8` | Sequence, wrapping through `0`–`255` |
| `arg0` | 4 bytes | `float32` | Argument 0 |
| `arg1` | 4 bytes | `float32` | Argument 1 |
| `arg2` | 4 bytes | `float32` | Argument 2 |
| `sum` | 1 byte | `uint8` | Checksum |

Command IDs:

| `cmd` | Command |
| --- | --- |
| `1` | `PID` |
| `2` | `MODE` |
| `3` | `OUT` |
| `4` | `SP` |
| `5` | `APPMODE` |

### 4.2 Checksum

1. Start at the first header byte, `AA`
2. Add through the last byte of `arg2`
3. Sum the first 16 bytes, one byte at a time
4. Keep the low 8 bits
5. That byte is `sum`

```c
uint8_t calc_sum(const uint8_t *buf16) {
    uint32_t acc = 0;
    for (int i = 0; i < 16; ++i) {
        acc += buf16[i];
    }
    return (uint8_t)(acc & 0xFF);
}
```

### 4.3 `PID` command

```text
AA 55 01 seq kp ki kd sum
```

- `arg0 = kp`
- `arg1 = ki`
- `arg2 = kd`

The device must:

1. Parse the three `float32` values
2. Update the PID that is actually in effect
3. Show the new values in `kp` / `ki` / `kd` of later sample frames
4. Return `ACK(PID)`

Example:

```text
PID(seq=3, kp=1.2345, ki=0.0678, kd=0.0091)
```

Full byte stream:

```text
AA 55 01 03 19 04 9E 3F BA DA 8A 3D 2B 18 15 3C EC
```

### 4.4 `MODE` command

```text
AA 55 02 seq mode 0.0 0.0 sum
```

- `arg0 = 1.0f` means `open`
- `arg0 = 0.0f` means `closed`

The device must:

1. Switch to open loop on `1.0f`
2. Switch to closed loop on `0.0f`
3. Return `ACK(MODE)`
4. Make `target` / `input` / `error` in later sample frames match the mode after the switch

Example:

```text
MODE(seq=10, mode=open)
```

Full byte stream:

```text
AA 55 02 0A 00 00 80 3F 00 00 00 00 00 00 00 00 CA
```

### 4.5 `OUT` command

```text
AA 55 03 seq output 0.0 0.0 sum
```

- `arg0 = output`

The device must:

1. Apply it only in open loop
2. Preferably clamp it again
3. Write the applied value into the controller / actuator
4. Return `ACK(OUT)`, with `value` set to the value actually applied

Suggestions:

- If the device is not in open loop, reject the command and return a failure ACK
- If the firmware clamps the value, `value` in the ACK must be the clamped value

### 4.6 `SP` command

```text
AA 55 04 seq setpoint 0.0 0.0 sum
```

- `arg0 = setpoint`

The device must:

1. Apply it only in closed loop
2. Update the closed-loop target
3. Return `ACK(SP)`, with `value` set to the target actually applied
4. Make `target` in later sample frames show the new target
5. In position-loop mode, `setpoint` is an angle. The legal range is `-180.0` to `180.0`

### 4.7 `APPMODE` command

```text
AA 55 05 seq appmode 0.0 0.0 sum
```

- `arg0 = 0.0f` means `speed-loop`
- `arg0 = 1.0f` means `position-loop`

The device must:

1. Switch which PID object is being tuned
2. Leave open/closed control as it is. Open and closed loop stay under the `MODE` command
3. Return `ACK(APPMODE)`, with `value` set to the application mode actually in use
4. Expect this command when the host opens the serial port, reconnects, or switches the application mode in the UI

## 5. What each host feature needs from the device

| Host feature | What the device must do |
| --- | --- |
| Live charts | Send sample frames continuously |
| Stream details | Send sample frames continuously and return command ACKs |
| PID download | Accept `PID` and return `PID ACK` |
| Enter open loop | Accept `MODE(open)` and return `MODE ACK` |
| Fixed output | Accept `OUT` and return `OUT ACK` |
| Return to closed loop | Accept `MODE(closed)` and return `MODE ACK` |
| Set target | Accept `SP` and return `SP ACK` |
| Switch application mode | Accept `APPMODE` and return `APPMODE ACK` |
| Auto identification | Enabled for the speed loop only. Support `APPMODE(speed-loop) + MODE(closed) + SP + repeated PID`, and keep sampling |
| Closed-loop step test | Support `MODE(closed) + PID + SP`, and keep sampling |
| Closed-loop auto tuning | Support `MODE(closed) + repeated PID + SP`, and keep sampling |

Stable support for `PID`, `MODE`, `OUT`, `SP`, and `APPMODE`, plus continuous sample frames and ACKs, is enough for every current host feature.

## 6. Typical host sequences

### 6.1 Application-mode sync

```text
PC -> MCU: APPMODE(speed-loop or position-loop)
MCU -> PC: ACK(APPMODE)
MCU: switch the PID object being tuned, without changing MODE (open/closed)
```

### 6.2 Manual PID edit

```text
PC -> MCU: PID
MCU -> PC: ACK(PID)
MCU -> PC: kp/ki/kd in later sample frames become the new values
```

### 6.3 Enter open loop and set the output

```text
PC -> MCU: MODE(open)
MCU -> PC: ACK(MODE)
PC -> MCU: OUT(xxx)
MCU -> PC: ACK(OUT)
MCU -> PC: continuous samples; actual/input follow the output
```

### 6.4 Return to closed loop

```text
PC -> MCU: MODE(closed)
MCU -> PC: ACK(MODE)
MCU -> PC: continuous samples; target/error/input show the closed-loop state
```

### 6.5 Set the closed-loop target

```text
PC -> MCU: SP(target)
MCU -> PC: ACK(SP)
MCU -> PC: continuous samples; target becomes the new target
```

### 6.6 Speed-loop auto identification

Auto identification is a local host procedure. The device does not need an "auto identification" concept of its own. The current host enables one-click auto identification only in `speed-loop`. A typical sequence is:

```text
Prerequisite: APPMODE(speed-loop) is already in sync
1. MODE(closed)
2. SP(targetSetpoint, absolute value at least 0.5)
3. P stage: repeated PID(candidateP, 0, 0) + samples
4. I stage: repeated PID(P, candidateI, 0) + samples
5. D stage: repeated PID(P, I, candidateD) + samples
6. The PC builds a recommended PID locally
7. PID(new_kp, new_ki, new_kd)
8. MODE(closed)
9. SP(targetSetpoint)
```

During auto identification the device must guarantee:

- `APPMODE(speed-loop)` can switch the object being tuned
- Closed-loop `SP` really takes effect
- Repeated `PID` commands really take effect
- Sample frames stay continuous and steady
- `actual` / `input` / `error` / `target` keep a consistent definition

The current host does not run one-click auto identification in `position-loop`. It tells the user to use the step-response test or closed-loop auto tuning.

### 6.7 Closed-loop step test and auto tuning

These are also arranged on the host. The device needs no extra command. It only has to support:

```text
MODE(closed)
PID(...)
SP(...)
continuous sample frames
```

## 7. Recommended device implementation

### 7.1 Receive parser

Parse the fixed 17-byte command from the byte stream:

1. Find header `0xAA`
2. Then find `0x55`
3. Take the remaining 15 bytes
4. Check `sum`
5. Parse `cmd` / `seq` / `arg0` / `arg1` / `arg2`
6. Run the command
7. Send the ACK

This absorbs split packets, partial packets, and dropped bytes.

### 7.2 Sample transmit task

Use a separate periodic task:

- Sample on a fixed period
- Send sample frames on a fixed period
- Do not make sample transmission and command parsing block each other

Recommended split:

- Interrupt or DMA receives serial data
- The main loop or a task parses the protocol
- Sample transmission runs on its own period

### 7.3 When to return the ACK

- Return a success ACK only after the command has been written into the controller and is ready to take effect
- An illegal command, a command the current mode does not allow, or an out-of-range argument may return a failure ACK
- Still return an ACK on failure when possible, so the host does not wait until timeout

## 8. Reference data layouts

These structs only show field layout. Real code should parse bytes explicitly, so struct padding does not change the frame.

### 8.1 Sample frame

```c
typedef struct {
    uint32_t timestamp_ms;
    float actual;
    float target;
    float input;
    float error;
    float kp;
    float ki;
    float kd;
    uint8_t tail[4];   // 00 00 80 7F
} TelemetryFrame;
```

### 8.2 ACK frame

```c
typedef struct {
    float commandId;
    float statusCode;
    float value;
    float seq;
    uint8_t tail[4];   // 00 00 80 7F
} AckFrame;
```

### 8.3 Command frame

```c
typedef struct {
    uint8_t header[2]; // AA 55
    uint8_t cmd;
    uint8_t seq;
    float arg0;
    float arg1;
    float arg2;
    uint8_t sum;
} ControlFrame;
```

## 9. Reference pseudocode

### 9.1 Send a sample frame

```c
static const uint8_t FRAME_TAIL[4] = {0x00, 0x00, 0x80, 0x7F};

void send_telemetry(uint32_t timestamp_ms,
                    float actual,
                    float target,
                    float input,
                    float error,
                    float kp,
                    float ki,
                    float kd) {
    uint8_t buf[36];

    write_u32_le(buf + 0, timestamp_ms);
    write_f32_le(buf + 4, actual);
    write_f32_le(buf + 8, target);
    write_f32_le(buf + 12, input);
    write_f32_le(buf + 16, error);
    write_f32_le(buf + 20, kp);
    write_f32_le(buf + 24, ki);
    write_f32_le(buf + 28, kd);
    memcpy(buf + 32, FRAME_TAIL, 4);

    uart_write(buf, sizeof(buf));
}
```

### 9.2 Send an ACK

```c
void send_ack(uint8_t command_id, bool ok, float value, uint8_t seq) {
    uint8_t buf[20];

    write_f32_le(buf + 0, (float)command_id);
    write_f32_le(buf + 4, ok ? 1.0f : 0.0f);
    write_f32_le(buf + 8, value);
    write_f32_le(buf + 12, (float)seq);
    buf[16] = 0x00;
    buf[17] = 0x00;
    buf[18] = 0x80;
    buf[19] = 0x7F;

    uart_write(buf, sizeof(buf));
}
```

### 9.3 Parse a command frame

```c
bool parse_control_frame(const uint8_t frame[17],
                         uint8_t *cmd,
                         uint8_t *seq,
                         float *arg0,
                         float *arg1,
                         float *arg2) {
    uint8_t sum = 0;

    if (frame[0] != 0xAA || frame[1] != 0x55) {
        return false;
    }

    for (int i = 0; i < 16; ++i) {
        sum = (uint8_t)((sum + frame[i]) & 0xFF);
    }

    if (sum != frame[16]) {
        return false;
    }

    *cmd = frame[2];
    *seq = frame[3];
    *arg0 = read_f32_le(frame + 4);
    *arg1 = read_f32_le(frame + 8);
    *arg2 = read_f32_le(frame + 12);
    return true;
}
```

### 9.4 Dispatch a command

```c
void on_control_frame(uint8_t cmd, uint8_t seq, float arg0, float arg1, float arg2) {
    switch (cmd) {
    case 1: // PID
        controller_set_pid(arg0, arg1, arg2);
        send_ack(1, true, 0.0f, seq);
        break;

    case 2: // MODE
        if (arg0 >= 0.5f) {
            controller_set_mode_open();
            send_ack(2, true, 1.0f, seq);
        } else {
            controller_set_mode_closed();
            send_ack(2, true, 0.0f, seq);
        }
        break;

    case 3: // OUT
        if (!controller_is_open_mode()) {
            send_ack(3, false, 0.0f, seq);
            break;
        }
        {
            float applied = controller_set_open_output(arg0);
            send_ack(3, true, applied, seq);
        }
        break;

    case 4: // SP
        if (!controller_is_closed_mode()) {
            send_ack(4, false, 0.0f, seq);
            break;
        }
        {
            float applied = controller_set_setpoint(arg0);
            send_ack(4, true, applied, seq);
        }
        break;

    case 5: // APPMODE
        if (arg0 >= 0.5f) {
            controller_set_application_mode_position_loop();
            send_ack(5, true, 1.0f, seq);
        } else {
            controller_set_application_mode_speed_loop();
            send_ack(5, true, 0.0f, seq);
        }
        break;

    default:
        // Unknown command: ignore, or log it
        break;
    }
}
```

## 10. `timestamp_ms`

Suggestions:

- Use the millisecond count since boot
- Put the sample time on every sample frame
- Keep it monotonic

Notes:

- The field type is `uint32`
- The maximum value is `4294967295`
- It wraps to `0` after about `49.7` days

If the device may run for a long time:

- Keep sending `uint32`, so the frame stays compatible with this protocol
- Avoid a wrap in the middle of a critical test

## 11. Image preamble

The current host still accepts a JustFloat / FireWater style image preamble:

```c
int preFrame[7] = {
    IMG_ID,
    IMG_SIZE,
    IMG_WIDTH,
    IMG_HEIGHT,
    IMG_FORMAT,
    0x7F800000,
    0x7F800000
};
```

`IMG_SIZE` bytes of image data follow.

Current host behavior:

- It can recognize the image preamble
- It can skip the raw image bytes
- It does not treat image data as a sample frame
- It has no image display UI

A device that does not send images can leave this out.

## 12. Bring-up checklist

1. With the serial port idle, the device keeps sending the fixed 8-field sample frame
2. The host live chart shows `actual` / `target` / `input` / `error`
3. After the host sends `PID`, the device returns `PID ACK`
4. `kp` / `ki` / `kd` in later sample frames become the new values
5. After the host sends `MODE(open)`, the device returns `MODE ACK`
6. After the host sends `OUT`, the device returns `OUT ACK`
7. In open loop, `actual` changes as `OUT` changes
8. After the host sends `MODE(closed)`, the device returns `MODE ACK`
9. After the host sends `SP`, the device returns `SP ACK`
10. In closed loop, `target` changes as `SP` changes
11. After the host sends `APPMODE`, the device returns `APPMODE ACK`
12. Speed-loop auto identification finishes and downloads a PID
13. The closed-loop step test and auto tuning can sample and converge

## 13. Minimum result

For the current PID Helper upper computer to work completely, the device must at least:

1. Keep sending `[timestamp_ms, actual, target, input, error, kp, ki, kd] + tail`
2. Parse `AA 55 + cmd + seq + 3 * float + sum`
3. Support `PID`, `MODE`, `OUT`, `SP`, and `APPMODE`
4. After each command takes effect, return `[commandId, statusCode, value, seq] + tail`
5. Make `actual` / `target` / `input` / `kp` / `ki` / `kd` in the sample frame reflect the real state, not fixed placeholders

Those five points are enough for every core feature of the current upper computer.
