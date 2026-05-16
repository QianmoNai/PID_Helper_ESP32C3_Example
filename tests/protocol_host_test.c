#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../main/pid_helper_protocol.h"

static bool closef(float a, float b)
{
    return fabsf(a - b) < 0.0001f;
}

int main(void)
{
    uint8_t pid_frame[PID_HELPER_CMD_FRAME_LEN] = {
        0xAA, 0x55, 0x01, 0x03,
        0x19, 0x04, 0x9E, 0x3F,
        0xBA, 0xDA, 0x8A, 0x3D,
        0x2B, 0x18, 0x15, 0x3C,
        0xEC,
    };
    assert(pid_helper_checksum16(pid_frame) == 0xEC);

    pid_helper_parser_t parser;
    pid_helper_parser_init(&parser);
    pid_helper_command_t command = {0};
    bool parsed = false;
    for (size_t i = 0; i < sizeof(pid_frame); ++i) {
        parsed = pid_helper_parser_push(&parser, pid_frame[i], &command);
    }
    assert(parsed);
    assert(command.command_id == PID_HELPER_CMD_PID);
    assert(command.seq == 3);
    assert(closef(command.arg0, 1.2345f));
    assert(closef(command.arg1, 0.0678f));
    assert(closef(command.arg2, 0.0091f));

    uint8_t ack[PID_HELPER_ACK_FRAME_LEN];
    pid_helper_build_ack(ack, PID_HELPER_CMD_MODE, true, 1.0f, 10);
    assert(closef(pid_helper_read_f32_le(&ack[0]), 2.0f));
    assert(closef(pid_helper_read_f32_le(&ack[4]), 1.0f));
    assert(closef(pid_helper_read_f32_le(&ack[8]), 1.0f));
    assert(closef(pid_helper_read_f32_le(&ack[12]), 10.0f));
    assert(memcmp(&ack[16], "\x00\x00\x80\x7F", 4) == 0);

    uint8_t telemetry[PID_HELPER_TELEMETRY_FRAME_LEN];
    pid_helper_build_telemetry(telemetry, 1234, 11.75f, 12.5f, 0.375f, 0.75f, 1.2f, 0.35f, 0.08f);
    assert(telemetry[0] == 0xD2 && telemetry[1] == 0x04 && telemetry[2] == 0x00 && telemetry[3] == 0x00);
    assert(closef(pid_helper_read_f32_le(&telemetry[4]), 11.75f));
    assert(closef(pid_helper_read_f32_le(&telemetry[28]), 0.08f));
    assert(memcmp(&telemetry[32], "\x00\x00\x80\x7F", 4) == 0);

    puts("protocol_host_test: ok");
    return 0;
}
