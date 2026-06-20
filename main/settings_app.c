#include "settings_app.h"
#include "display/lv_display.h"
#include "esp-bsp.h"
#include "esp_log.h"
#include "lvgl.h"
#include "screen_manager.h"
#include <stdio.h>

static const char *TAG = "Settings";

typedef struct {
	lv_obj_t *screen;
	lv_obj_t *brightness_label;
} SettingsState;

static SettingsState settings_state;

static void back_btn_cb(lv_event_t *e) { screen_manager_pop(&g_screen_manager); }

static void brightness_slider_cb(lv_event_t *e) {
	lv_obj_t *slider = lv_event_get_target(e);
	int value = lv_slider_get_value(slider);

	bsp_display_brightness_set(value);

	SettingsState *s = (SettingsState *)lv_event_get_user_data(e);
	char buf[16];
	snprintf(buf, sizeof(buf), "%d%%", value);
	lv_label_set_text(s->brightness_label, buf);

	ESP_LOGI(TAG, "Brightness set to %d%%", value);
}

static void settings_on_enter(App *self) {
	SettingsState *s = (SettingsState *)self->state;

	s->screen = lv_obj_create(NULL);
	lv_obj_set_style_bg_color(s->screen, lv_color_white(), LV_PART_MAIN);

	lv_obj_t *title = lv_label_create(s->screen);
	lv_label_set_text(title, "Brightness");
	lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 30);

	s->brightness_label = lv_label_create(s->screen);
	lv_obj_align(s->brightness_label, LV_ALIGN_TOP_MID, 0, 60);
	char buf[16];
	snprintf(buf, sizeof(buf), "%d%%", bsp_display_brightness_get());
	lv_label_set_text(s->brightness_label, buf);

	lv_obj_t *slider = lv_slider_create(s->screen);
	lv_obj_set_width(slider, 250);
	lv_obj_align(slider, LV_ALIGN_CENTER, 0, 0);
	lv_slider_set_range(slider, 5,
			    100); // floor at 5%, not 0 — avoid a totally black/confusing screen
	lv_slider_set_value(slider, bsp_display_brightness_get(), LV_ANIM_OFF);
	lv_obj_add_event_cb(slider, brightness_slider_cb, LV_EVENT_VALUE_CHANGED, s);

	lv_obj_t *back_btn = lv_btn_create(s->screen);
	lv_obj_set_size(back_btn, 100, 50);
	lv_obj_align(back_btn, LV_ALIGN_BOTTOM_MID, 0, -20);
	lv_obj_add_event_cb(back_btn, back_btn_cb, LV_EVENT_CLICKED, NULL);

	lv_obj_t *back_lbl = lv_label_create(back_btn);
	lv_label_set_text(back_lbl, "Back");
	lv_obj_center(back_lbl);

	lv_screen_load(s->screen);
}

static void settings_on_exit(App *self) {
	SettingsState *s = (SettingsState *)self->state;
	lv_obj_del_async(s->screen);
}

static void settings_on_pause(App *self) {}
static void settings_on_resume(App *self) {
	SettingsState *s = (SettingsState *)self->state;
	lv_screen_load(s->screen);
}
static void settings_on_tick(App *self) {}

static const AppVTable settings_vtable = {
    .on_enter = settings_on_enter,
    .on_exit = settings_on_exit,
    .on_pause = settings_on_pause,
    .on_resume = settings_on_resume,
    .on_tick = settings_on_tick,
};

App settings_app = {
    .vtable = &settings_vtable,
    .state = &settings_state,
    .name = "Settings",
};
