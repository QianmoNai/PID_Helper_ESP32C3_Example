#include "pid_helper_protocol.h"

#include <string.h>

static const uint8_t s_tail[4] = {0x00, 0x00, 0x80, 0x7F};

uint8_t pid_helper_checksum16(const uint8_t *frame16)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < 16; ++i) {
        sum += frame16[i];
    }
    return (uint8_t)(sum & 0xFFU);
}

void pid_helper_write_u32_le(uint8_t *dst, uint32_t value)
{
    dst[0] = (uint8_t)(value & 0xFFU);
    dst[1] = (uint8_t)((value >> 8) & 0xFFU);
    dst[2] = (uint8_t)((value >> 16) & 0xFFU);
    dst[3] = (uint8_t)((value >> 24) & 0xFFU);
}

float pid_helper_read_f32_le(const uint8_t *src)
{
    uint32_t bits = ((uint32_t)src[0]) |
                    ((uint32_t)src[1] << 8) |
                    ((uint32_t)src[2] << 16) |
                    ((uint32_t)src[3] << 24);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

void pid_helper_write_f32_le(uint8_t *dst, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    dst[0] = (uint8_t)(bits & 0xFFU);
    dst[1] = (uint8_t)((bits >> 8) & 0xFFU);
    dst[2] = (uint8_t)((bits >> 16) & 0xFFU);
    dst[3] = (uint8_t)((bits >> 24) & 0xFFU);
}

void pid_helper_parser_init(pid_helper_parser_t *parser)
{
    parser->index = 0;
}

bool pid_helper_parser_push(pid_helper_parser_t *parser, uint8_t byte, pid_helper_command_t *command)
{
    if (parser->index == 0) {
        if (byte != 0xAA) {
            return false;
        }
        parser->buffer[parser->index++] = byte;
        return false;
    }

    if (parser->index == 1) {
        if (byte != 0x55) {
            parser->index = (byte == 0xAA) ? 1 : 0;
            parser->buffer[0] = 0xAA;
            return false;
        }
        parser->buffer[parser->index++] = byte;
        return false;
    }

    parser->buffer[parser->index++] = byte;
    if (parser->index < PID_HELPER_CMD_FRAME_LEN) {
        return false;
    }

    parser->index = 0;
    if (pid_helper_checksum16(parser->buffer) != parser->buffer[16]) {
        return false;
    }

    command->command_id = parser->buffer[2];
    command->seq = parser->buffer[3];
    command->arg0 = pid_helper_read_f32_le(&parser->buffer[4]);
    command->arg1 = pid_helper_read_f32_le(&parser->buffer[8]);
    command->arg2 = pid_helper_read_f32_le(&parser->buffer[12]);
    return true;
}

void pid_helper_build_ack(uint8_t *out20, uint8_t command_id, bool ok, float value, uint8_t seq)
{
    pid_helper_write_f32_le(&out20[0], (float)command_id);
    pid_helper_write_f32_le(&out20[4], ok ? 1.0f : 0.0f);
    pid_helper_write_f32_le(&out20[8], value);
    pid_helper_write_f32_le(&out20[12], (float)seq);
    memcpy(&out20[16], s_tail, sizeof(s_tail));
}

void pid_helper_build_telemetry(uint8_t *out36,
                                uint32_t timestamp_ms,
                                float actual,
                                float target,
                                float input,
                                float error,
                                float kp,
                                float ki,
                                float kd)
{
    pid_helper_write_u32_le(&out36[0], timestamp_ms);
    pid_helper_write_f32_le(&out36[4], actual);
    pid_helper_write_f32_le(&out36[8], target);
    pid_helper_write_f32_le(&out36[12], input);
    pid_helper_write_f32_le(&out36[16], error);
    pid_helper_write_f32_le(&out36[20], kp);
    pid_helper_write_f32_le(&out36[24], ki);
    pid_helper_write_f32_le(&out36[28], kd);
    memcpy(&out36[32], s_tail, sizeof(s_tail));
}
