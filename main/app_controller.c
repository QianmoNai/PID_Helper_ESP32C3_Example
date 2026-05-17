#include "app_controller.h"

#include <math.h>
#include <string.h>

#include "app_config.h"

#define APP_RAD_TO_DEG 57.2957795130823208768f
#define APP_DEG_TO_RAD 0.01745329251994329577f

static float clampf(float value, float min_value, float max_value)
{
    if (value < min_value) {
        return min_value;
    }
    if (value > max_value) {
        return max_value;
    }
    return value;
}

float app_normalize_degree(float degree)
{
    while (degree > 180.0f) {
        degree -= 360.0f;
    }
    while (degree <= -180.0f) {
        degree += 360.0f;
    }
    return degree;
}

static void update_speed_telemetry(app_controller_t *controller, const as5600_t *sensor, uint32_t timestamp_ms)
{
    controller->telemetry.timestamp_ms = timestamp_ms;
    controller->telemetry.actual = sensor->speed_filtered_rad_s;
    controller->telemetry.target = controller->speed_target_rad_s;
    controller->telemetry.input = controller->last_speed_uq;
    controller->telemetry.error = controller->speed_target_rad_s - sensor->speed_filtered_rad_s;
    controller->telemetry.kp = controller->speed_pid.kp;
    controller->telemetry.ki = controller->speed_pid.ki;
    controller->telemetry.kd = controller->speed_pid.kd;
}

static void update_position_telemetry(app_controller_t *controller, const as5600_t *sensor, uint32_t timestamp_ms)
{
    const float actual_deg = app_normalize_degree(sensor->angle_norm_rad * APP_RAD_TO_DEG);
    const float error_deg = app_normalize_degree(controller->position_target_deg - actual_deg);

    controller->telemetry.timestamp_ms = timestamp_ms;
    controller->telemetry.actual = actual_deg;
    controller->telemetry.target = controller->position_target_deg;
    controller->telemetry.input = controller->last_position_speed_target_rad_s;
    controller->telemetry.error = error_deg;
    controller->telemetry.kp = controller->position_pid.kp;
    controller->telemetry.ki = controller->position_pid.ki;
    controller->telemetry.kd = controller->position_pid.kd;
}

void app_controller_init(app_controller_t *controller)
{
    memset(controller, 0, sizeof(*controller));
    controller->control_mode = APP_MODE_CLOSED;
    controller->loop_mode = APP_LOOP_SPEED;
    controller->speed_target_rad_s = APP_DEFAULT_SPEED_TARGET;
    controller->position_target_deg = 0.0f;
    controller->open_uq = 0.0f;

    pid_init(&controller->speed_pid,
             APP_SPEED_PID_KP,
             APP_SPEED_PID_KI,
             APP_SPEED_PID_KD,
             APP_FOC_VOLTAGE_LIMIT,
             APP_SPEED_PID_SUM_LIMIT);
    pid_init(&controller->position_pid,
             APP_POSITION_PID_KP,
             APP_POSITION_PID_KI,
             APP_POSITION_PID_KD,
             APP_POSITION_SPEED_LIMIT,
             APP_POSITION_PID_SUM_LIMIT);
}

void app_controller_set_ready(app_controller_t *controller, bool sensor_ok, bool foc_ready)
{
    controller->sensor_ok = sensor_ok;
    controller->foc_ready = foc_ready;
}

app_command_result_t app_controller_handle_command(app_controller_t *controller,
                                                   const pid_helper_command_t *command,
                                                   const foc_t *foc)
{
    app_command_result_t result = {
        .should_ack = false,
        .ok = false,
        .command_id = command->command_id,
        .seq = command->seq,
        .value = 0.0f,
    };

    switch (command->command_id) {
    case PID_HELPER_CMD_PID:
        result.should_ack = true;
        if (controller->loop_mode == APP_LOOP_SPEED) {
            pid_set_gains(&controller->speed_pid, command->arg0, command->arg1, command->arg2);
            pid_reset(&controller->speed_pid);
            controller->last_speed_uq = 0.0f;
        } else {
            pid_set_gains(&controller->position_pid, command->arg0, command->arg1, command->arg2);
            pid_reset(&controller->position_pid);
            controller->last_position_speed_target_rad_s = 0.0f;
        }
        result.ok = true;
        result.value = 0.0f;
        break;

    case PID_HELPER_CMD_MODE:
        result.should_ack = true;
        const app_control_mode_t new_control_mode = (command->arg0 >= 0.5f) ? APP_MODE_OPEN : APP_MODE_CLOSED;
        if (controller->control_mode != new_control_mode) {
            controller->control_mode = new_control_mode;
            pid_reset(&controller->speed_pid);
            pid_reset(&controller->position_pid);
            controller->last_speed_uq = 0.0f;
            controller->last_position_speed_target_rad_s = 0.0f;
        }
        result.ok = true;
        result.value = (float)controller->control_mode;
        break;

    case PID_HELPER_CMD_OUT:
        result.should_ack = true;
        if (controller->control_mode != APP_MODE_OPEN) {
            result.ok = false;
            result.value = controller->open_uq;
            break;
        }
        controller->open_uq = foc_clamp_uq(foc, command->arg0);
        result.ok = true;
        result.value = controller->open_uq;
        break;

    case PID_HELPER_CMD_SP:
        result.should_ack = true;
        if (controller->control_mode != APP_MODE_CLOSED) {
            result.ok = false;
            result.value = (controller->loop_mode == APP_LOOP_SPEED) ?
                           controller->speed_target_rad_s :
                           controller->position_target_deg;
            break;
        }
        if (controller->loop_mode == APP_LOOP_SPEED) {
            controller->speed_target_rad_s = command->arg0;
            result.value = controller->speed_target_rad_s;
        } else {
            controller->position_target_deg = app_normalize_degree(command->arg0);
            result.value = controller->position_target_deg;
        }
        result.ok = true;
        break;

    case PID_HELPER_CMD_APPMODE:
        result.should_ack = true;
        const app_loop_mode_t new_loop_mode = (command->arg0 >= 0.5f) ? APP_LOOP_POSITION : APP_LOOP_SPEED;
        if (controller->loop_mode != new_loop_mode) {
            controller->loop_mode = new_loop_mode;
            pid_reset(&controller->speed_pid);
            pid_reset(&controller->position_pid);
            controller->last_speed_uq = 0.0f;
            controller->last_position_speed_target_rad_s = 0.0f;
        }
        result.ok = true;
        result.value = (float)controller->loop_mode;
        break;

    default:
        break;
    }

    return result;
}

void app_controller_step(app_controller_t *controller,
                         const as5600_t *sensor,
                         foc_t *foc,
                         uint32_t timestamp_ms,
                         float dt_s)
{
    if (!controller->sensor_ok || !controller->foc_ready) {
        controller->last_speed_uq = 0.0f;
        controller->last_position_speed_target_rad_s = 0.0f;
        foc_set_enable(foc, false);
        if (controller->loop_mode == APP_LOOP_POSITION) {
            update_position_telemetry(controller, sensor, timestamp_ms);
        } else {
            update_speed_telemetry(controller, sensor, timestamp_ms);
        }
        return;
    }

    if (!foc->enabled) {
        foc_set_enable(foc, true);
    }

    if (controller->control_mode == APP_MODE_OPEN) {
        const float uq = foc_clamp_uq(foc, controller->open_uq);
        controller->open_uq = uq;
        controller->last_speed_uq = uq;
        controller->last_position_speed_target_rad_s = 0.0f;
        foc_set_torque_voltage(foc, uq, sensor->angle_raw_rad);
        if (controller->loop_mode == APP_LOOP_POSITION) {
            update_position_telemetry(controller, sensor, timestamp_ms);
            controller->telemetry.input = uq;
        } else {
            update_speed_telemetry(controller, sensor, timestamp_ms);
            controller->telemetry.input = uq;
        }
        return;
    }

    if (controller->loop_mode == APP_LOOP_POSITION) {
        const float actual_rad = sensor->angle_norm_rad;
        const float target_rad = controller->position_target_deg * APP_DEG_TO_RAD;
        const float position_error_rad = as5600_shortest_delta(target_rad, actual_rad);
        const float speed_target = pid_update(&controller->position_pid, position_error_rad, dt_s);
        const float speed_error = speed_target - sensor->speed_filtered_rad_s;
        const float uq = pid_update(&controller->speed_pid, speed_error, dt_s);

        controller->last_position_speed_target_rad_s = clampf(speed_target,
                                                              -APP_POSITION_SPEED_LIMIT,
                                                              APP_POSITION_SPEED_LIMIT);
        controller->last_speed_uq = uq;
        foc_set_torque_voltage(foc, uq, sensor->angle_raw_rad);
        update_position_telemetry(controller, sensor, timestamp_ms);
        return;
    }

    const float speed_error = controller->speed_target_rad_s - sensor->speed_filtered_rad_s;
    const float uq = pid_update(&controller->speed_pid, speed_error, dt_s);
    controller->last_speed_uq = uq;
    controller->last_position_speed_target_rad_s = 0.0f;
    foc_set_torque_voltage(foc, uq, sensor->angle_raw_rad);
    update_speed_telemetry(controller, sensor, timestamp_ms);
}

void app_controller_get_telemetry(const app_controller_t *controller, app_telemetry_t *telemetry)
{
    *telemetry = controller->telemetry;
}
