#include "as5600_dev.h"

#include <math.h>
#include <string.h>

#include "app_config.h"
#include "driver/i2c_master.h"
#include "esp_check.h"

#define AS5600_ADDR              0x36
#define AS5600_STATUS_REG        0x0B
#define AS5600_RAW_ANGLE_REG     0x0C
#define AS5600_CPR               4096.0f
#define AS5600_TWO_PI            6.28318530717958647692f
#define AS5600_PI                3.14159265358979323846f

float as5600_normalize_pm_pi(float angle_rad)
{
    while (angle_rad > AS5600_PI) {
        angle_rad -= AS5600_TWO_PI;
    }
    while (angle_rad <= -AS5600_PI) {
        angle_rad += AS5600_TWO_PI;
    }
    return angle_rad;
}

float as5600_shortest_delta(float to_rad, float from_rad)
{
    return as5600_normalize_pm_pi(to_rad - from_rad);
}

esp_err_t as5600_init(as5600_t *sensor)
{
    memset(sensor, 0, sizeof(*sensor));
    lpf_init(&sensor->speed_filter, 0.01f);

    i2c_master_bus_config_t bus_config = {
        .i2c_port = APP_I2C_PORT,
        .sda_io_num = APP_I2C_SDA_GPIO,
        .scl_io_num = APP_I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_config, &sensor->bus), "as5600", "new i2c bus failed");

    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = AS5600_ADDR,
        .scl_speed_hz = APP_I2C_FREQ_HZ,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(sensor->bus, &dev_config, &sensor->dev),
                        "as5600",
                        "add i2c device failed");

    ESP_RETURN_ON_ERROR(as5600_read_status(sensor, &sensor->status), "as5600", "read status failed");
    return as5600_update(sensor, 0.001f);
}

esp_err_t as5600_read_status(as5600_t *sensor, uint8_t *status)
{
    uint8_t reg = AS5600_STATUS_REG;
    uint8_t value = 0;
    esp_err_t err = i2c_master_transmit_receive(sensor->dev, &reg, 1, &value, 1, 20);
    if (err != ESP_OK) {
        return err;
    }

    sensor->status = value;
    if (status != NULL) {
        *status = value;
    }
    return ESP_OK;
}

esp_err_t as5600_update(as5600_t *sensor, float dt_s)
{
    uint8_t reg = AS5600_RAW_ANGLE_REG;
    uint8_t raw[2] = {0};
    esp_err_t err = i2c_master_transmit_receive(sensor->dev, &reg, 1, raw, sizeof(raw), 20);
    if (err != ESP_OK) {
        return err;
    }

    const uint16_t count = (uint16_t)(((raw[0] & 0x0FU) << 8) | raw[1]);
    const float angle_raw = ((float)count / AS5600_CPR) * AS5600_TWO_PI;
    const float angle_norm = as5600_normalize_pm_pi(angle_raw);

    if (!sensor->initialized) {
        sensor->count = count;
        sensor->last_count = count;
        sensor->angle_raw_rad = angle_raw;
        sensor->angle_norm_rad = angle_norm;
        sensor->angle_continuous_rad = angle_norm;
        sensor->speed_raw_rad_s = 0.0f;
        sensor->speed_filtered_rad_s = 0.0f;
        sensor->last_angle_norm_rad = angle_norm;
        lpf_reset(&sensor->speed_filter, 0.0f);
        sensor->initialized = true;
        return ESP_OK;
    }

    const float delta = as5600_shortest_delta(angle_norm, sensor->last_angle_norm_rad);
    sensor->last_count = sensor->count;
    sensor->count = count;
    sensor->angle_raw_rad = angle_raw;
    sensor->angle_norm_rad = angle_norm;
    sensor->angle_continuous_rad += delta;
    sensor->speed_raw_rad_s = (dt_s > 0.0f) ? (delta / dt_s) : 0.0f;
    sensor->speed_filtered_rad_s = lpf_update(&sensor->speed_filter, sensor->speed_raw_rad_s, dt_s);
    sensor->last_angle_norm_rad = angle_norm;
    return ESP_OK;
}
