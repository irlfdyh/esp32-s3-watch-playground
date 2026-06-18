#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "axp2101.h"

void power_task(void *arg) {
    while (1) {
        uint8_t pct;
        axp2101_get_battery_percentage(&pct);
        if (pct < 15) {
            // Post BATTERY_LOW event — your WatchFace can show a warning
        }
        vTaskDelay(pdMS_TO_TICKS(30000));
    }
}