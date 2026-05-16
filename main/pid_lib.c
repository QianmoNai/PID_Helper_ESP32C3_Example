#include "pid_lib.h"

#include <math.h>

static float clampf(float value, float limit)
{
    if (limit <= 0.0f) {
        return value;
    }
    if (value > limit) {
        return limit;
    }
    if (value < -limit) {
        return -limit;
    }
    return value;
}

void pid_init(pid_controller_t *pid,
              float kp,
              float ki,
              float kd,
              float output_limit,
              float integral_limit)
{
    pid->kp = kp;
    pid->ki = ki;
    pid->kd = kd;
    pid->integral = 0.0f;
    pid->previous_error = 0.0f;
    pid->output_limit = fabsf(output_limit);
    pid->integral_limit = fabsf(integral_limit);
    pid->has_previous_error = false;
}

void pid_set_gains(pid_controller_t *pid, float kp, float ki, float kd)
{
    pid->kp = kp;
    pid->ki = ki;
    pid->kd = kd;
}

void pid_set_limits(pid_controller_t *pid, float output_limit, float integral_limit)
{
    pid->output_limit = fabsf(output_limit);
    pid->integral_limit = fabsf(integral_limit);
}

void pid_reset(pid_controller_t *pid)
{
    pid->integral = 0.0f;
    pid->previous_error = 0.0f;
    pid->has_previous_error = false;
}

float pid_update(pid_controller_t *pid, float error, float dt_s)
{
    if (dt_s <= 0.0f) {
        dt_s = 0.001f;
    }

    pid->integral += error * dt_s;
    pid->integral = clampf(pid->integral, pid->integral_limit);

    float derivative = 0.0f;
    if (pid->has_previous_error) {
        derivative = (error - pid->previous_error) / dt_s;
    }
    pid->previous_error = error;
    pid->has_previous_error = true;

    const float output = pid->kp * error + pid->ki * pid->integral + pid->kd * derivative;
    return clampf(output, pid->output_limit);
}
