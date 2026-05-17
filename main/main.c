#include <stdbool.h>
#include <stdint.h>

#include "app_config.h"
#include "app_controller.h"
#include "as5600_dev.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "foc_dev.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "pid_helper_protocol.h"

#define COMMAND_TASK_STACK 4096
#define CONTROL_TASK_STACK 4096
#define TELEMETRY_TASK_STACK 4096

#define BOOT_PRINT(...) esp_rom_printf(__VA_ARGS__)

static const char *TAG = "pid-helper";

typedef struct {
    app_controller_t controller;
    as5600_t sensor;
    foc_t foc;
    SemaphoreHandle_t controller_lock;
    SemaphoreHandle_t protocol_tx_lock;
    bool sensor_initialized;
    bool alignment_ok;
} app_runtime_t;

static app_runtime_t s_app;

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000ULL);
}

#if APP_ENABLE_PID_HELPER_COMMANDS || APP_ENABLE_PID_HELPER_TELEMETRY
static void protocol_write_frame(app_runtime_t *app, const uint8_t *data, size_t len)
{
    if (xSemaphoreTake(app->protocol_tx_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        uart_write_bytes((uart_port_t)APP_PROTOCOL_UART_NUM, data, len);
        xSemaphoreGive(app->protocol_tx_lock);
    }
}
#endif

#if APP_ENABLE_PID_HELPER_COMMANDS
static const char *command_name(uint8_t command_id)
{
    switch (command_id) {
    case PID_HELPER_CMD_PID:
        return "PID";
    case PID_HELPER_CMD_MODE:
        return "MODE";
    case PID_HELPER_CMD_OUT:
        return "OUT";
    case PID_HELPER_CMD_SP:
        return "SP";
    case PID_HELPER_CMD_APPMODE:
        return "APPMODE";
    default:
        return "UNKNOWN";
    }
}

static void command_task(void *arg)
{
    app_runtime_t *app = (app_runtime_t *)arg;
    pid_helper_parser_t parser;
    pid_helper_parser_init(&parser);

    uint8_t rx[64];
    vTaskDelay(pdMS_TO_TICKS(1000));
    while (true) {
        const int len = uart_read_bytes((uart_port_t)APP_PROTOCOL_UART_NUM,
                                        rx,
                                        sizeof(rx),
                                        pdMS_TO_TICKS(20));
        for (int i = 0; i < len; ++i) {
            pid_helper_command_t command;
            if (!pid_helper_parser_push(&parser, rx[i], &command)) {
                continue;
            }

#if APP_LOG_PID_HELPER_COMMANDS
            BOOT_PRINT("pid-helper: cmd %s seq=%u a0=%.6f a1=%.6f a2=%.6f\r\n",
                       command_name(command.command_id),
                       command.seq,
                       command.arg0,
                       command.arg1,
                       command.arg2);
#endif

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
                protocol_write_frame(app, ack, sizeof(ack));
            }
        }
    }
}
#endif

static void control_task(void *arg)
{
    app_runtime_t *app = (app_runtime_t *)arg;
    TickType_t last_wake = xTaskGetTickCount();
    const TickType_t control_period_ticks = pdMS_TO_TICKS(APP_CONTROL_PERIOD_MS);
    const float dt_s = (float)APP_CONTROL_PERIOD_MS * 0.001f;
    int warmup_ticks = 1000 / APP_CONTROL_PERIOD_MS;

    BOOT_PRINT("pid-helper: control task enter\r\n");
    if (control_period_ticks == 0) {
        BOOT_PRINT("pid-helper: control period invalid for FreeRTOS tick\r\n");
        while (true) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
    last_wake = xTaskGetTickCount();

    while (true) {
        vTaskDelayUntil(&last_wake, control_period_ticks);

        bool sensor_ok = false;
        if (app->sensor_initialized) {
            sensor_ok = (as5600_update(&app->sensor, dt_s) == ESP_OK);
        }

        if (xSemaphoreTake(app->controller_lock, pdMS_TO_TICKS(1)) == pdTRUE) {
            app_controller_set_ready(&app->controller, sensor_ok, app->alignment_ok);
            if (warmup_ticks > 0) {
                warmup_ticks--;
                app_controller_set_ready(&app->controller, sensor_ok, false);
                if (warmup_ticks == 0) {
                    BOOT_PRINT("pid-helper: control task warmup done\r\n");
                }
            } else {
                app_controller_step(&app->controller, &app->sensor, &app->foc, now_ms(), dt_s);
            }
            xSemaphoreGive(app->controller_lock);
        }
    }
}

#if APP_ENABLE_PID_HELPER_TELEMETRY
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
        protocol_write_frame(app, frame, sizeof(frame));
    }
}
#endif

static esp_err_t protocol_uart_init(void)
{
    const uart_port_t uart_num = (uart_port_t)APP_PROTOCOL_UART_NUM;
    const uart_config_t uart_config = {
        .baud_rate = APP_PROTOCOL_UART_BAUDRATE,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_param_config(uart_num, &uart_config);
    if (err != ESP_OK) {
        return err;
    }

    err = uart_set_pin(uart_num,
                       APP_PROTOCOL_UART_TX_GPIO,
                       APP_PROTOCOL_UART_RX_GPIO,
                       UART_PIN_NO_CHANGE,
                       UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        return err;
    }

    return uart_driver_install(uart_num,
                               APP_PROTOCOL_UART_RX_BUF_SIZE,
                               APP_PROTOCOL_UART_TX_BUF_SIZE,
                               0,
                               NULL,
                               0);
}

void app_main(void)
{
    BOOT_PRINT("pid-helper: app_main enter\r\n");
    app_controller_init(&s_app.controller);
    s_app.controller_lock = xSemaphoreCreateMutex();
    s_app.protocol_tx_lock = xSemaphoreCreateMutex();
    if ((s_app.controller_lock == NULL) || (s_app.protocol_tx_lock == NULL)) {
        BOOT_PRINT("pid-helper: mutex init failed\r\n");
        return;
    }
    BOOT_PRINT("pid-helper: mutex init ok\r\n");

    esp_err_t err = ESP_OK;
#if APP_ENABLE_PID_HELPER_PROTOCOL
    err = protocol_uart_init();
    if (err != ESP_OK) {
        BOOT_PRINT("pid-helper: protocol uart init failed %d\r\n", (int)err);
        return;
    }
    BOOT_PRINT("pid-helper: protocol uart%d init ok tx=%d rx=%d baud=%d\r\n",
               APP_PROTOCOL_UART_NUM,
               APP_PROTOCOL_UART_TX_GPIO,
               APP_PROTOCOL_UART_RX_GPIO,
               APP_PROTOCOL_UART_BAUDRATE);
#else
    BOOT_PRINT("pid-helper: pid helper protocol uart disabled\r\n");
#endif

    err = foc_init(&s_app.foc);
    if (err != ESP_OK) {
        BOOT_PRINT("pid-helper: foc init failed %d\r\n", (int)err);
        return;
    }
    BOOT_PRINT("pid-helper: foc init ok\r\n");

    err = as5600_init(&s_app.sensor);
    s_app.sensor_initialized = (err == ESP_OK);
    if (!s_app.sensor_initialized) {
        ESP_LOGE(TAG, "AS5600 init failed: %s", esp_err_to_name(err));
        BOOT_PRINT("pid-helper: as5600 init failed %d\r\n", (int)err);
    } else {
        BOOT_PRINT("pid-helper: as5600 init ok count=%d status=0x%02x\r\n",
                   s_app.sensor.count,
                   s_app.sensor.status);
    }

    if (s_app.sensor_initialized) {
        BOOT_PRINT("pid-helper: alignment begin\r\n");
        err = foc_align_sensor(&s_app.foc, &s_app.sensor);
        s_app.alignment_ok = (err == ESP_OK);
        if (!s_app.alignment_ok) {
            ESP_LOGE(TAG, "FOC alignment failed: %s", esp_err_to_name(err));
            BOOT_PRINT("pid-helper: alignment failed %d\r\n", (int)err);
            foc_set_enable(&s_app.foc, false);
        } else {
            BOOT_PRINT("pid-helper: alignment ok count=%d\r\n", s_app.sensor.count);
        }
    }

    if (xSemaphoreTake(s_app.controller_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        app_controller_set_ready(&s_app.controller, s_app.sensor_initialized, s_app.alignment_ok);
        xSemaphoreGive(s_app.controller_lock);
        BOOT_PRINT("pid-helper: ready ok\r\n");
    } else {
        BOOT_PRINT("pid-helper: ready lock timeout\r\n");
    }

    BOOT_PRINT("pid-helper: create control task begin\r\n");
    BaseType_t task_ok = xTaskCreate(control_task, "pid_control", CONTROL_TASK_STACK, &s_app, 10, NULL);
    BOOT_PRINT("pid-helper: control task %s\r\n", task_ok == pdPASS ? "ok" : "failed");
    vTaskDelay(pdMS_TO_TICKS(100));
#if APP_ENABLE_PID_HELPER_PROTOCOL
#if APP_ENABLE_PID_HELPER_TELEMETRY
    task_ok = xTaskCreate(telemetry_task, "pid_telem", TELEMETRY_TASK_STACK, &s_app, 8, NULL);
    BOOT_PRINT("pid-helper: telemetry task %s\r\n", task_ok == pdPASS ? "ok" : "failed");
#else
    BOOT_PRINT("pid-helper: telemetry task disabled\r\n");
#endif
#if APP_ENABLE_PID_HELPER_COMMANDS
    task_ok = xTaskCreate(command_task, "pid_cmd", COMMAND_TASK_STACK, &s_app, 6, NULL);
    BOOT_PRINT("pid-helper: command task %s\r\n", task_ok == pdPASS ? "ok" : "failed");
#else
    BOOT_PRINT("pid-helper: command task disabled\r\n");
#endif
#else
    BOOT_PRINT("pid-helper: pid helper protocol tasks disabled\r\n");
#endif
    BOOT_PRINT("pid-helper: tasks started\r\n");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
