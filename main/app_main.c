#include "axp2101.h"
#include "axp2101_registers.h"
#include "esp32_s3_touch_amoled_2_06.h"
#include "esp_err.h"
#include "esp_log.h"
#include "misc/lv_types.h"
#include "pcf85063a.h"
#include "qmi8658.h"
#include <stdint.h>
#include "sensors.h"

static const char *TAG = "WATCH";

qmi8658_dev_t imu_dev;
pcf85063a_dev_t rtc_dev;
volatile uint32_t step_count = 0;

static void btn_event_cb(lv_event_t *e) { ESP_LOGI(TAG, "Button tapped!"); }

void app_main(void) {
    ESP_ERROR_CHECK(bsp_i2c_init());
    i2c_master_bus_handle_t i2c_bus = bsp_i2c_get_handle();

    lv_display_t *disp = bsp_display_start();
    if (disp == NULL) {
      ESP_LOGE(TAG, "Display init failed!");
      return;
    }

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

    lv_indev_t *touch = bsp_display_get_input_dev();
    ESP_LOGI(TAG, "Touch device: %s", touch ? "FOUND" : "NOT FOUND");

	xTaskCreate(imu_task,   "imu",   4096, NULL, 4, NULL);
	xTaskCreate(rtc_task,   "rtc",   2048, NULL, 5, NULL);
	xTaskCreate(power_task, "power", 2048, NULL, 3, NULL);

    bsp_display_lock(0);

    lv_obj_t *label = lv_label_create(lv_scr_act());
    lv_label_set_text(label, "Hello, Watch OS!");
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
    lv_obj_center(label);

    lv_obj_t *btn = lv_btn_create(lv_scr_act());
    lv_obj_align(btn, LV_ALIGN_BOTTOM_MID, 0, -40);
    lv_obj_t *btn_label = lv_label_create(btn);
    lv_label_set_text(btn_label, "Tap me");

    lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_CLICKED, NULL);

    bsp_display_unlock();
}
