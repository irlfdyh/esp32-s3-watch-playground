#include "axp2101.h"
#include "axp2101_registers.h"
#include "ble_notify.h"
#include "ble_secure.h"
#include "esp32_s3_touch_amoled_2_06.h"
#include "esp_err.h"
#include "esp_log.h"
#include "max30102.h"
#include "notif_history.h"
#include "pcf85063a.h"
#include "qmi8658.h"
#include "screen_manager.h"
#include "sensors.h"
#include "ui_tick_task.h"
#include <stdint.h>

static const char *TAG = "WATCH";

qmi8658_dev_t imu_dev;
pcf85063a_dev_t rtc_dev;
volatile uint32_t step_count = 0;

extern App watchface_app;

void app_main(void) {
	ESP_ERROR_CHECK(bsp_i2c_init());
	i2c_master_bus_handle_t i2c_bus = bsp_i2c_get_handle();

	lv_display_t *disp = bsp_display_start();
	if (disp == NULL) {
		ESP_LOGE(TAG, "Display init failed!");
		return;
	}

	bsp_display_brightness_set(20);

	ESP_ERROR_CHECK(qmi8658_init(&imu_dev, i2c_bus, QMI8658_ADDRESS_HIGH));
	qmi8658_set_accel_unit_mps2(&imu_dev, true);
	ESP_ERROR_CHECK(qmi8658_set_accel_range(&imu_dev, QMI8658_ACCEL_RANGE_8G));
	ESP_ERROR_CHECK(qmi8658_set_accel_odr(&imu_dev, QMI8658_ACCEL_ODR_1000HZ));
	ESP_ERROR_CHECK(qmi8658_enable_accel(&imu_dev, true));

	ESP_ERROR_CHECK(pcf85063a_init(&rtc_dev, i2c_bus, PCF85063A_ADDRESS));

	ESP_ERROR_CHECK(axp2101_init(i2c_bus));
	uint8_t battery_pct;
	axp2101_get_battery_percentage(&battery_pct);
	ESP_LOGI(TAG, "Battery: %d%%", battery_pct);

	ESP_ERROR_CHECK(ble_notify_init());

	lv_indev_t *touch = bsp_display_get_input_dev();
	ESP_LOGI(TAG, "Touch device: %s", touch ? "FOUND" : "NOT FOUND");

	notif_history_init();

	screen_manager_init(&g_screen_manager);
	screen_manager_push(&g_screen_manager, &watchface_app);

	xTaskCreate(ui_tick_task, "ui_tick", 4096, &g_screen_manager, 5, NULL); // HIGHEST
	xTaskCreate(imu_task, "imu", 4096, NULL, 3, NULL);
	xTaskCreate(rtc_task, "rtc", 2048, NULL, 3, NULL);
	xTaskCreate(power_task, "power", 2048, NULL, 2, NULL);
	xTaskCreate(notif_consumer_task, "notif_consumer", 2048, NULL, 1,
		    NULL); // LOWEST — truly background

	// ── MAX30102 hardware init ─────────────────────────────────────────────
	esp_err_t hr_ret = max30102_init(i2c_bus);
	if (hr_ret != ESP_OK) {
		ESP_LOGW(TAG, "MAX30102 not found (%d) — HR disabled", hr_ret);
	} else {
		max30102_start_task();
	}
}
