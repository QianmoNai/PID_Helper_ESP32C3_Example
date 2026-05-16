#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "as5600_dev.h"
#include "foc_dev.h"
#include "pid_helper_protocol.h"
#include "pid_lib.h"

typedef enum {
    APP_MODE_CLOSED = 0,
    APP_MODE_OPEN = 1,
} app_control_mode_t;

typedef enum {
    APP_LOOP_SPEED = 0,
    APP_LOOP_POSITION = 1,
} app_loop_mode_t;

typedef struct {
    uint32_t timestamp_ms;
    float actual;
    float target;
    float input;
    float error;
    float kp;
    float ki;
    float kd;
} app_telemetry_t;

typedef struct {
    app_control_mode_t control_mode;
    app_loop_mode_t loop_mode;
    float speed_target_rad_s;
    float position_target_deg;
    float open_uq;
    float last_speed_uq;
    float last_position_speed_target_rad_s;
    bool sensor_ok;
    bool foc_ready;
    pid_controller_t speed_pid;
    pid_controller_t position_pid;
    app_telemetry_t telemetry;
} app_controller_t;

typedef struct {
    bool should_ack;
    bool ok;
    uint8_t command_id;
    uint8_t seq;
    float value;
} app_command_result_t;

void app_controller_init(app_controller_t *controller);
void app_controller_set_ready(app_controller_t *controller, bool sensor_ok, bool foc_ready);
app_command_result_t app_controller_handle_command(app_controller_t *controller,
                                                   const pid_helper_command_t *command,
                                                   const foc_t *foc);
void app_controller_step(app_controller_t *controller,
                         const as5600_t *sensor,
                         foc_t *foc,
                         uint32_t timestamp_ms,
                         float dt_s);
void app_controller_get_telemetry(const app_controller_t *controller, app_telemetry_t *telemetry);
float app_normalize_degree(float degree);
