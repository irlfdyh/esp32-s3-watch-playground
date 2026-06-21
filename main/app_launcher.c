#include "app_launcher.h"
#include "core/lv_obj_pos.h"
#include "display/lv_display.h"
#include "esp32_s3_touch_amoled_2_06.h"
#include "esp_log.h"
#include "lv_api_map_v8.h"
#include "notification_app.h"
#include "screen_manager.h"
#include "settings_app.h"
#include <string.h>

static const char *TAG = "Launcher";

typedef struct {
	lv_obj_t *screen;
} LauncherState;

static LauncherState launcher_state;

static void back_btn_cb(lv_event_t *e) { screen_manager_pop(&g_screen_manager); }

static void icon_placeholder_cb(lv_event_t *e) {
	lv_obj_t *btn = lv_event_get_target(e);
	const char *label_text = lv_label_get_text(lv_obj_get_child(btn, 0));

	if (strcmp(label_text, "Settings") == 0) {
		screen_manager_push(&g_screen_manager, &settings_app);
	} else if (strcmp(label_text, "Notif") ==
		   0) { // rename one of your launcher icons to "Notif"
		screen_manager_push(&g_screen_manager, &notification_app);
	} else {
		ESP_LOGI(TAG, "Tapped icon: %s", label_text);
	}
}

static void applauncher_on_enter(App *self) {
	LauncherState *s = (LauncherState *)self->state;

	s->screen = lv_obj_create(NULL);
	lv_obj_set_style_bg_color(s->screen, lv_color_black(), LV_PART_MAIN);

	// Simple grid: a few placeholder app icons
	static const char *icon_names[] = {"Steps", "Battery", "Notif", "Settings"};
	int cols = 2;
	int btn_w = 160, btn_h = 90, gap = 20;

	for (int i = 0; i < 4; i++) {
		int row = i / cols;
		int col = i % cols;

		lv_obj_t *btn = lv_btn_create(s->screen);
		lv_obj_set_size(btn, btn_w, btn_h);
		lv_obj_set_pos(btn, gap + col * (btn_w + gap), 60 + row * (btn_h + gap));
		lv_obj_add_event_cb(btn, icon_placeholder_cb, LV_EVENT_CLICKED, NULL);

		lv_obj_t *lbl = lv_label_create(btn);
		lv_label_set_text(lbl, icon_names[i]);
		lv_obj_center(lbl);
	}

	// Back button at the bottom
	lv_obj_t *back_btn = lv_btn_create(s->screen);
	lv_obj_set_size(back_btn, 100, 50);
	lv_obj_align(back_btn, LV_ALIGN_BOTTOM_MID, 0, -20);
	lv_obj_add_event_cb(back_btn, back_btn_cb, LV_EVENT_CLICKED, NULL);

	lv_obj_t *back_lbl = lv_label_create(back_btn);
	lv_label_set_text(back_lbl, "Back");
	lv_obj_center(back_lbl);

	lv_screen_load(s->screen);
}

static void applauncher_on_exit(App *self) {
	LauncherState *s = (LauncherState *)self->state;
	lv_obj_del_async(s->screen);
}

static void applauncher_on_pause(App *self) {}
static void applauncher_on_resume(App *self) {
	LauncherState *s = (LauncherState *)self->state;
	lv_screen_load(s->screen);
}
static void applauncher_on_tick(App *self) {}

static const AppVTable applauncher_vtable = {
    .on_enter = applauncher_on_enter,
    .on_exit = applauncher_on_exit,
    .on_pause = applauncher_on_pause,
    .on_resume = applauncher_on_resume,
    .on_tick = applauncher_on_tick,
};

App applauncher_app = {
    .vtable = &applauncher_vtable,
    .state = &launcher_state,
    .name = "AppLauncher",
};
