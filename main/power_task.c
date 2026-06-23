#include "axp2101.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdint.h>

static const char *TAG = "PowerTask";

void power_task(void *arg) {
	while (1) {
		uint8_t pct;
		axp2101_get_battery_percentage(&pct);

		ESP_LOGI(TAG, "Current battery pct: %d", pct);

		if (pct < 15) {
			// Post BATTERY_LOW event — your WatchFace can show a warning
		}
		vTaskDelay(pdMS_TO_TICKS(30000));
	}
}
