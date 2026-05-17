#pragma once

#include <stdbool.h>

#include "as5600_dev.h"
#include "driver/ledc.h"
#include "esp_err.h"

typedef struct {
    float supply_voltage;
    float voltage_limit;
    float alignment_voltage;
    int pole_pairs;
    int sensor_direction;
    float zero_electric_angle;
    bool enabled;
    bool aligned;
} foc_t;

esp_err_t foc_init(foc_t *foc);
void foc_set_enable(foc_t *foc, bool enabled);
esp_err_t foc_align_sensor(foc_t *foc, as5600_t *sensor);
void foc_set_torque_voltage(foc_t *foc, float uq, float shaft_angle_rad);
void foc_set_torque_voltage_el(foc_t *foc, float uq, float electrical_angle_rad);
float foc_clamp_uq(const foc_t *foc, float uq);
