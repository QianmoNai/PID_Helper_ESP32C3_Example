#pragma once

#include <stdbool.h>

typedef struct {
    float kp;
    float ki;
    float kd;
    float integral;
    float previous_error;
    float output_limit;
    float integral_limit;
    bool has_previous_error;
} pid_controller_t;

void pid_init(pid_controller_t *pid,
              float kp,
              float ki,
              float kd,
              float output_limit,
              float integral_limit);
void pid_set_gains(pid_controller_t *pid, float kp, float ki, float kd);
void pid_set_limits(pid_controller_t *pid, float output_limit, float integral_limit);
void pid_reset(pid_controller_t *pid);
float pid_update(pid_controller_t *pid, float error, float dt_s);
