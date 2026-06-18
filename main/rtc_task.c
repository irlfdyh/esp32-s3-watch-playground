#include "sensors.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

void rtc_task(void *arg) {
    pcf85063a_datetime_t now;
    while (1) {
        pcf85063a_get_time_date(&rtc_dev, &now);
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}