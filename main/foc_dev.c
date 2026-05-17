#include "foc_dev.h"

#include <math.h>
#include <string.h>

#include "app_config.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define FOC_SQRT3 1.73205080756887729353f
#define FOC_TWO_PI 6.28318530717958647692f
#define FOC_PI_2 1.57079632679489661923f
#define FOC_3PI_2 4.71238898038468985769f
#define FOC_LEDC_MODE LEDC_LOW_SPEED_MODE
#define FOC_LEDC_TIMER LEDC_TIMER_0
#define FOC_LEDC_CH_A LEDC_CHANNEL_0
#define FOC_LEDC_CH_B LEDC_CHANNEL_1
#define FOC_LEDC_CH_C LEDC_CHANNEL_2
#define FOC_ALIGNMENT_MAX_RETRY 3
#define FOC_ALIGNMENT_ANGLE_EPSILON 0.001f
#define FOC_ALIGNMENT_SWEEP_STEPS 1000
#define FOC_ALIGNMENT_SWEEP_STEP_MS 2

static const char *TAG = "foc";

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

static float normalize_0_2pi(float angle)
{
    while (angle >= FOC_TWO_PI) {
        angle -= FOC_TWO_PI;
    }
    while (angle < 0.0f) {
        angle += FOC_TWO_PI;
    }
    return angle;
}

static void set_pwm_voltage(const foc_t *foc, float ua, float ub, float uc)
{
    const uint32_t duty_max = (1UL << APP_PWM_TIMER_BITS) - 1UL;
    const float inv_supply = (foc->supply_voltage > 0.0f) ? (1.0f / foc->supply_voltage) : 0.0f;
    ua = clampf(ua, 0.0f, foc->voltage_limit);
    ub = clampf(ub, 0.0f, foc->voltage_limit);
    uc = clampf(uc, 0.0f, foc->voltage_limit);

    const uint32_t duty_a = (uint32_t)(clampf(ua * inv_supply, 0.0f, 1.0f) * (float)duty_max);
    const uint32_t duty_b = (uint32_t)(clampf(ub * inv_supply, 0.0f, 1.0f) * (float)duty_max);
    const uint32_t duty_c = (uint32_t)(clampf(uc * inv_supply, 0.0f, 1.0f) * (float)duty_max);

    ledc_set_duty(FOC_LEDC_MODE, FOC_LEDC_CH_A, duty_a);
    ledc_update_duty(FOC_LEDC_MODE, FOC_LEDC_CH_A);
    ledc_set_duty(FOC_LEDC_MODE, FOC_LEDC_CH_B, duty_b);
    ledc_update_duty(FOC_LEDC_MODE, FOC_LEDC_CH_B);
    ledc_set_duty(FOC_LEDC_MODE, FOC_LEDC_CH_C, duty_c);
    ledc_update_duty(FOC_LEDC_MODE, FOC_LEDC_CH_C);
}

static float electrical_angle(const foc_t *foc, float shaft_angle_rad)
{
    const float raw = (float)foc->sensor_direction *
                      (float)foc->pole_pairs *
                      shaft_angle_rad -
                      foc->zero_electric_angle;
    return normalize_0_2pi(raw);
}

esp_err_t foc_init(foc_t *foc)
{
    memset(foc, 0, sizeof(*foc));
    foc->supply_voltage = APP_FOC_SUPPLY_VOLTAGE;
    foc->voltage_limit = APP_FOC_VOLTAGE_LIMIT;
    foc->alignment_voltage = APP_FOC_ALIGNMENT_VOLTAGE;
    foc->pole_pairs = APP_FOC_MOTOR_POLE_PAIRS;
    foc->sensor_direction = 1;

    gpio_config_t enable_config = {
        .pin_bit_mask = 1ULL << APP_ENABLE_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&enable_config), "foc", "enable gpio config failed");
    foc->enabled = false;
    gpio_set_level(APP_ENABLE_GPIO, APP_ENABLE_ACTIVE_HIGH ? 0 : 1);

    ledc_timer_config_t timer_config = {
        .speed_mode = FOC_LEDC_MODE,
        .timer_num = FOC_LEDC_TIMER,
        .duty_resolution = APP_PWM_TIMER_BITS,
        .freq_hz = APP_PWM_FREQ_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer_config), "foc", "ledc timer config failed");

    const int gpios[3] = {APP_PWM_GPIO_A, APP_PWM_GPIO_B, APP_PWM_GPIO_C};
    const ledc_channel_t channels[3] = {FOC_LEDC_CH_A, FOC_LEDC_CH_B, FOC_LEDC_CH_C};
    for (int i = 0; i < 3; ++i) {
        ledc_channel_config_t channel_config = {
            .gpio_num = gpios[i],
            .speed_mode = FOC_LEDC_MODE,
            .channel = channels[i],
            .intr_type = LEDC_INTR_DISABLE,
            .timer_sel = FOC_LEDC_TIMER,
            .duty = 0,
            .hpoint = 0,
            .flags.output_invert = 0,
        };
        ESP_RETURN_ON_ERROR(ledc_channel_config(&channel_config), "foc", "ledc channel config failed");
    }

    set_pwm_voltage(foc, foc->voltage_limit * 0.5f, foc->voltage_limit * 0.5f, foc->voltage_limit * 0.5f);
    return ESP_OK;
}

void foc_set_enable(foc_t *foc, bool enabled)
{
    foc->enabled = enabled;
    const int level = enabled ? APP_ENABLE_ACTIVE_HIGH : !APP_ENABLE_ACTIVE_HIGH;
    gpio_set_level(APP_ENABLE_GPIO, level);
    if (!enabled) {
        set_pwm_voltage(foc, foc->voltage_limit * 0.5f, foc->voltage_limit * 0.5f, foc->voltage_limit * 0.5f);
    }
}

float foc_clamp_uq(const foc_t *foc, float uq)
{
    const float limit = fabsf(foc->voltage_limit);
    if (uq > limit) {
        return limit;
    }
    if (uq < -limit) {
        return -limit;
    }
    return uq;
}

void foc_set_torque_voltage(foc_t *foc, float uq, float shaft_angle_rad)
{
    if (!foc->enabled || !foc->aligned) {
        set_pwm_voltage(foc, foc->voltage_limit * 0.5f, foc->voltage_limit * 0.5f, foc->voltage_limit * 0.5f);
        return;
    }

    const float voltage = foc_clamp_uq(foc, uq);
    const float angle_el = electrical_angle(foc, shaft_angle_rad);
    const float u_alpha = -sinf(angle_el) * voltage;
    const float u_beta = cosf(angle_el) * voltage;

    const float ua = u_alpha + foc->voltage_limit * 0.5f;
    const float ub = ((FOC_SQRT3 * u_beta - u_alpha) * 0.5f) + foc->voltage_limit * 0.5f;
    const float uc = ((-u_alpha - FOC_SQRT3 * u_beta) * 0.5f) + foc->voltage_limit * 0.5f;
    set_pwm_voltage(foc, ua, ub, uc);
}

void foc_set_torque_voltage_el(foc_t *foc, float uq, float electrical_angle_rad)
{
    if (!foc->enabled) {
        set_pwm_voltage(foc,
                        foc->voltage_limit * 0.5f,
                        foc->voltage_limit * 0.5f,
                        foc->voltage_limit * 0.5f);
        return;
    }

    const float voltage = foc_clamp_uq(foc, uq);
    const float angle_el = normalize_0_2pi(electrical_angle_rad);
    const float u_alpha = -sinf(angle_el) * voltage;
    const float u_beta = cosf(angle_el) * voltage;

    const float ua = u_alpha + foc->voltage_limit * 0.5f;
    const float ub = ((FOC_SQRT3 * u_beta - u_alpha) * 0.5f) + foc->voltage_limit * 0.5f;
    const float uc = ((-u_alpha - FOC_SQRT3 * u_beta) * 0.5f) + foc->voltage_limit * 0.5f;
    set_pwm_voltage(foc, ua, ub, uc);
}

static esp_err_t sensor_update_many(as5600_t *sensor, int count, float dt_s)
{
    for (int i = 0; i < count; ++i) {
        ESP_RETURN_ON_ERROR(as5600_update(sensor, dt_s), "foc", "sensor update failed");
        vTaskDelay(pdMS_TO_TICKS((int)(dt_s * 1000.0f)));
    }
    return ESP_OK;
}

esp_err_t foc_align_sensor(foc_t *foc, as5600_t *sensor)
{
    if (!sensor->initialized) {
        return ESP_ERR_INVALID_STATE;
    }

    float alignment_voltage = foc->alignment_voltage;
    if (alignment_voltage <= 0.0f) {
        alignment_voltage = foc->voltage_limit;
    }
    if (alignment_voltage > foc->voltage_limit) {
        alignment_voltage = foc->voltage_limit;
    }

    foc->aligned = false;
    foc_set_enable(foc, true);
    foc->aligned = true;

    ESP_LOGI(TAG, "alignment start: voltage=%.3fV pole_pairs=%d angle=%.5frad",
             alignment_voltage,
             foc->pole_pairs,
             sensor->angle_norm_rad);

    for (int retry = 0; retry < FOC_ALIGNMENT_MAX_RETRY; ++retry) {
        foc->zero_electric_angle = 0.0f;
        foc->sensor_direction = 1;

        set_pwm_voltage(foc,
                        foc->voltage_limit * 0.5f,
                        foc->voltage_limit * 0.5f,
                        foc->voltage_limit * 0.5f);
        vTaskDelay(pdMS_TO_TICKS(100));

        foc_set_torque_voltage_el(foc, alignment_voltage, 0.0f);
        vTaskDelay(pdMS_TO_TICKS(1500));
        ESP_RETURN_ON_ERROR(sensor_update_many(sensor, 4, 0.1f), "foc", "alignment start read failed");
        const float start_angle = sensor->angle_continuous_rad;
        ESP_LOGI(TAG, "alignment retry %d: start_angle=%.5frad raw=%.5frad count=%u",
                 retry + 1,
                 start_angle,
                 sensor->angle_raw_rad,
                 sensor->count);

        for (int step = 0; step <= FOC_ALIGNMENT_SWEEP_STEPS; ++step) {
            const float electrical_target = (float)step * 0.001f * FOC_3PI_2;
            foc_set_torque_voltage_el(foc, alignment_voltage, electrical_target);
            vTaskDelay(pdMS_TO_TICKS(FOC_ALIGNMENT_SWEEP_STEP_MS));
        }

        foc_set_torque_voltage_el(foc, alignment_voltage, FOC_3PI_2);
        vTaskDelay(pdMS_TO_TICKS(1500));
        ESP_RETURN_ON_ERROR(sensor_update_many(sensor, 4, 0.1f), "foc", "alignment end read failed");

        const float delta = sensor->angle_continuous_rad - start_angle;
        ESP_LOGI(TAG, "alignment retry %d: end_angle=%.5frad raw=%.5frad count=%u delta=%.5frad",
                 retry + 1,
                 sensor->angle_continuous_rad,
                 sensor->angle_raw_rad,
                 sensor->count,
                 delta);
        if (fabsf(delta) <= FOC_ALIGNMENT_ANGLE_EPSILON) {
            ESP_LOGW(TAG, "alignment retry %d: encoder delta too small", retry + 1);
            continue;
        }

        foc->sensor_direction = (delta > 0.0f) ? 1 : -1;
        foc->zero_electric_angle = normalize_0_2pi((float)foc->sensor_direction *
                                                   (float)foc->pole_pairs *
                                                   sensor->angle_raw_rad);
        foc->aligned = true;
        ESP_LOGI(TAG, "alignment ok: direction=%d zero_electric_angle=%.5frad",
                 foc->sensor_direction,
                 foc->zero_electric_angle);
        foc_set_torque_voltage_el(foc, 0.0f, FOC_3PI_2);
        return ESP_OK;
    }

    foc->aligned = false;
    foc_set_enable(foc, false);
    ESP_LOGE(TAG, "alignment failed: encoder did not show enough movement");
    return ESP_FAIL;
}
