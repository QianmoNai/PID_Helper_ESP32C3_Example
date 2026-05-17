#pragma once

#define APP_I2C_PORT                  0
#define APP_I2C_SDA_GPIO              4
#define APP_I2C_SCL_GPIO              5
#define APP_I2C_FREQ_HZ               400000

#define APP_PWM_GPIO_A                6
#define APP_PWM_GPIO_B                7
#define APP_PWM_GPIO_C                10
#define APP_PWM_FREQ_HZ               20000
#define APP_PWM_TIMER_BITS            11

#define APP_ENABLE_GPIO               3
#define APP_ENABLE_ACTIVE_HIGH        1

#define APP_FOC_SUPPLY_VOLTAGE        12.0f
#define APP_FOC_VOLTAGE_LIMIT         6.0f
#define APP_FOC_ALIGNMENT_VOLTAGE     6.0f
#define APP_FOC_MOTOR_POLE_PAIRS      7

#define APP_CONTROL_PERIOD_MS         1
#define APP_TELEMETRY_PERIOD_MS       20

#define APP_ENABLE_PID_HELPER_PROTOCOL 1
#define APP_ENABLE_PID_HELPER_TELEMETRY 1
#define APP_ENABLE_PID_HELPER_COMMANDS 1
#define APP_LOG_PID_HELPER_COMMANDS    1
#define APP_PROTOCOL_UART_NUM         1
#define APP_PROTOCOL_UART_TX_GPIO     8
#define APP_PROTOCOL_UART_RX_GPIO     9
#define APP_PROTOCOL_UART_BAUDRATE    115200
#define APP_PROTOCOL_UART_RX_BUF_SIZE 256
#define APP_PROTOCOL_UART_TX_BUF_SIZE 256

#define APP_DEFAULT_SPEED_TARGET      0.0f
#define APP_POSITION_SPEED_LIMIT      10.0f

#define APP_SPEED_PID_KP              0.08f
#define APP_SPEED_PID_KI              0.002f
#define APP_SPEED_PID_KD              0.0f
#define APP_SPEED_PID_SUM_LIMIT       3000.0f

#define APP_POSITION_PID_KP           5.0f
#define APP_POSITION_PID_KI           0.0f
#define APP_POSITION_PID_KD           0.0f
#define APP_POSITION_PID_SUM_LIMIT    1000.0f
