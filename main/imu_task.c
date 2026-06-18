#include "sensors.h"
#include <math.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

const char *TAG = "ImuTask";

void imu_task(void *arg) {
    float ax, ay, az;
    bool was_above_threshold = false;
    TickType_t last_step_time = 0;

    while (1) {
        if (qmi8658_read_accel(&imu_dev, &ax, &ay, &az) == ESP_OK) {
            float magnitude = sqrtf(ax * ax + ay * ay + az * az);
            bool is_above_threshold = magnitude > STEP_THRESHOLD;

            // ESP_LOGI(TAG, "accel mag: %.2f m/s^2", magnitude);

            TickType_t now = xTaskGetTickCount();
            if (is_above_threshold && !was_above_threshold &&
                (now - last_step_time) > pdMS_TO_TICKS(250)) {
                step_count++;
                last_step_time = now;
                ESP_LOGI(TAG, "Step detected! total: %lu", step_count);
            }
            was_above_threshold = is_above_threshold;
        } else {
            ESP_LOGW(TAG, "Failed to read IMU data");
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}