idf_component_register(
    SRCS
        "main.c"
        "app_controller.c"
        "as5600_dev.c"
        "filter_lib.c"
        "foc_dev.c"
        "pid_helper_protocol.c"
        "pid_lib.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_gpio
        esp_driver_i2c
        esp_driver_ledc
        esp_driver_usb_serial_jtag
        esp_timer
)
