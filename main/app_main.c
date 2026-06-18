#include "bsp/esp-bsp.h"
#include "lvgl.h"
#include "esp_log.h"

static const char *TAG = "WATCH";

static void btn_event_cb(lv_event_t *e) {
    ESP_LOGI(TAG, "Button tapped!");
}

void app_main(void) {
    ESP_ERROR_CHECK(bsp_i2c_init());

    lv_display_t *disp = bsp_display_start();
    if (disp == NULL) {
        ESP_LOGE(TAG, "Display init failed!");
        return;
    }

    lv_indev_t *touch = bsp_display_get_input_dev();
    ESP_LOGI(TAG, "Touch device: %s", touch ? "FOUND" : "NOT FOUND");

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