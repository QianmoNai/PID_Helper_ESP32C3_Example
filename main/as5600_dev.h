#pragma once

#include <stdbool.h>

#include "driver/i2c_master.h"
#include "esp_err.h"
#include "filter_lib.h"

typedef struct {
    i2c_master_bus_handle_t bus;
    i2c_master_dev_handle_t dev;
    float angle_raw_rad;
    float angle_norm_rad;
    float angle_continuous_rad;
    float speed_raw_rad_s;
    float speed_filtered_rad_s;
    float last_angle_norm_rad;
    uint16_t count;
    uint16_t last_count;
    uint8_t status;
    bool initialized;
    low_pass_filter_t speed_filter;
} as5600_t;

esp_err_t as5600_init(as5600_t *sensor);
esp_err_t as5600_update(as5600_t *sensor, float dt_s);
esp_err_t as5600_read_status(as5600_t *sensor, uint8_t *status);
float as5600_normalize_pm_pi(float angle_rad);
float as5600_shortest_delta(float to_rad, float from_rad);
