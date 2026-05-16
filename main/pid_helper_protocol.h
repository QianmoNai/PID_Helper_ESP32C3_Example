#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PID_HELPER_CMD_FRAME_LEN       17
#define PID_HELPER_ACK_FRAME_LEN       20
#define PID_HELPER_TELEMETRY_FRAME_LEN 36

typedef enum {
    PID_HELPER_CMD_PID = 1,
    PID_HELPER_CMD_MODE = 2,
    PID_HELPER_CMD_OUT = 3,
    PID_HELPER_CMD_SP = 4,
    PID_HELPER_CMD_APPMODE = 5,
} pid_helper_command_id_t;

typedef struct {
    uint8_t command_id;
    uint8_t seq;
    float arg0;
    float arg1;
    float arg2;
} pid_helper_command_t;

typedef struct {
    uint8_t buffer[PID_HELPER_CMD_FRAME_LEN];
    size_t index;
} pid_helper_parser_t;

void pid_helper_parser_init(pid_helper_parser_t *parser);
bool pid_helper_parser_push(pid_helper_parser_t *parser, uint8_t byte, pid_helper_command_t *command);
uint8_t pid_helper_checksum16(const uint8_t *frame16);
void pid_helper_build_ack(uint8_t *out20, uint8_t command_id, bool ok, float value, uint8_t seq);
void pid_helper_build_telemetry(uint8_t *out36,
                                uint32_t timestamp_ms,
                                float actual,
                                float target,
                                float input,
                                float error,
                                float kp,
                                float ki,
                                float kd);
float pid_helper_read_f32_le(const uint8_t *src);
void pid_helper_write_f32_le(uint8_t *dst, float value);
void pid_helper_write_u32_le(uint8_t *dst, uint32_t value);
