#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "app_controller.h"
#include "as5600_dev.h"
#include "driver/usb_serial_jtag.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "foc_dev.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "pid_helper_protocol.h"

#define USB_RX_BUF_SIZE 256
#define USB_TX_BUF_SIZE 256
#define COMMAND_TASK_STACK 4096
#define CONTROL_TASK_STACK 4096
#define TELEMETRY_TASK_STACK 4096

static const char *TAG = "pid-helper";

typedef struct {
    app_controller_t controller;
    as5600_t sensor;
    foc_t foc;
    SemaphoreHandle_t controller_lock;
    SemaphoreHandle_t usb_tx_lock;
    bool sensor_initialized;
    bool alignment_ok;
} app_runtime_t;

static app_runtime_t s_app;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

static void usb_write_frame(app_runtime_t *app, const uint8_t *data, size_t len)
{
    if (xSemaphoreTake(app->usb_tx_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        usb_serial_jtag_write_bytes(data, len, pdMS_TO_TICKS(100));
        xSemaphoreGive(app->usb_tx_lock);
    }
}

static void command_task(void *arg)
{
    app_runtime_t *app = (app_runtime_t *)arg;
    pid_helper_parser_t parser;
    pid_helper_parser_init(&parser);

    uint8_t rx[64];
    while (true) {
        const int len = usb_serial_jtag_read_bytes(rx, sizeof(rx), pdMS_TO_TICKS(20));
        for (int i = 0; i < len; ++i) {
            pid_helper_command_t command;
            if (!pid_helper_parser_push(&parser, rx[i], &command)) {
                continue;
            }

            app_command_result_t result;
            if (xSemaphoreTake(app->controller_lock, pdMS_TO_TICKS(50)) == pdTRUE) {
                result = app_controller_handle_command(&app->controller, &command, &app->foc);
                xSemaphoreGive(app->controller_lock);
            } else {
                result = (app_command_result_t){
                    .should_ack = true,
                    .ok = false,
                    .command_id = command.command_id,
                    .seq = command.seq,
                    .value = 0.0f,
                };
            }

            if (result.should_ack) {
                uint8_t ack[PID_HELPER_ACK_FRAME_LEN];
                pid_helper_build_ack(ack, result.command_id, result.ok, result.value, result.seq);
                usb_write_frame(app, ack, sizeof(ack));
            }
        }
    }
}

static void control_task(void *arg)
{
    app_runtime_t *app = (app_runtime_t *)arg;
    TickType_t last_wake = xTaskGetTickCount();
    const float dt_s = (float)APP_CONTROL_PERIOD_MS * 0.001f;

    while (true) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_CONTROL_PERIOD_MS));

        bool sensor_ok = false;
        if (app->sensor_initialized) {
            sensor_ok = (as5600_update(&app->sensor, dt_s) == ESP_OK);
        }

        if (xSemaphoreTake(app->controller_lock, pdMS_TO_TICKS(1)) == pdTRUE) {
            app_controller_set_ready(&app->controller, sensor_ok, app->alignment_ok);
            app_controller_step(&app->controller, &app->sensor, &app->foc, now_ms(), dt_s);
            xSemaphoreGive(app->controller_lock);
        }
    }
}

static void telemetry_task(void *arg)
{
    app_runtime_t *app = (app_runtime_t *)arg;
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(APP_TELEMETRY_PERIOD_MS));

        app_telemetry_t telemetry;
        if (xSemaphoreTake(app->controller_lock, pdMS_TO_TICKS(10)) == pdTRUE) {
            app_controller_get_telemetry(&app->controller, &telemetry);
            xSemaphoreGive(app->controller_lock);
        } else {
            continue;
        }

        uint8_t frame[PID_HELPER_TELEMETRY_FRAME_LEN];
        pid_helper_build_telemetry(frame,
                                   telemetry.timestamp_ms,
                                   telemetry.actual,
                                   telemetry.target,
                                   telemetry.input,
                                   telemetry.error,
                                   telemetry.kp,
                                   telemetry.ki,
                                   telemetry.kd);
        usb_write_frame(app, frame, sizeof(frame));
    }
}

void app_main(void)
{
    app_controller_init(&s_app.controller);
    s_app.controller_lock = xSemaphoreCreateMutex();
    s_app.usb_tx_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(s_app.controller_lock == NULL ? ESP_ERR_NO_MEM : ESP_OK);
    ESP_ERROR_CHECK(s_app.usb_tx_lock == NULL ? ESP_ERR_NO_MEM : ESP_OK);

    usb_serial_jtag_driver_config_t usb_config = {
        .rx_buffer_size = USB_RX_BUF_SIZE,
        .tx_buffer_size = USB_TX_BUF_SIZE,
    };
    ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb_config));

    ESP_ERROR_CHECK(foc_init(&s_app.foc));

    esp_err_t err = as5600_init(&s_app.sensor);
    s_app.sensor_initialized = (err == ESP_OK);
    if (!s_app.sensor_initialized) {
        ESP_LOGE(TAG, "AS5600 init failed: %s", esp_err_to_name(err));
    }

    if (s_app.sensor_initialized) {
        err = foc_align_sensor(&s_app.foc, &s_app.sensor);
        s_app.alignment_ok = (err == ESP_OK);
        if (!s_app.alignment_ok) {
            ESP_LOGE(TAG, "FOC alignment failed: %s", esp_err_to_name(err));
            foc_set_enable(&s_app.foc, false);
        }
    }

    if (xSemaphoreTake(s_app.controller_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        app_controller_set_ready(&s_app.controller, s_app.sensor_initialized, s_app.alignment_ok);
        app_controller_step(&s_app.controller,
                            &s_app.sensor,
                            &s_app.foc,
                            now_ms(),
                            (float)APP_CONTROL_PERIOD_MS * 0.001f);
        xSemaphoreGive(s_app.controller_lock);
    }

    xTaskCreate(command_task, "pid_cmd", COMMAND_TASK_STACK, &s_app, 10, NULL);
    xTaskCreate(control_task, "pid_control", CONTROL_TASK_STACK, &s_app, 12, NULL);
    xTaskCreate(telemetry_task, "pid_telem", TELEMETRY_TASK_STACK, &s_app, 8, NULL);
}
