#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

void app_main(void)
{
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
