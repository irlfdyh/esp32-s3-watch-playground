#include "app.h"
#include "app_launcher.h"
#include "core/lv_obj_style.h"
#include "core/lv_obj_style_gen.h"
#include "display/lv_display.h"
#include "esp_log.h"
#include "indev/lv_indev.h"
#include "lv_api_map_v8.h"
#include "misc/lv_color.h"
#include "pcf85063a.h"
#include "screen_manager.h"
#include "sensors.h"

typedef struct {
	lv_obj_t *screen;
	lv_obj_t *time_label;
	lv_obj_t *steps_label;
} WatchFaceState;

static WatchFaceState wf_state;

static const char *TAG = "WatchFace";

static void watchface_gesture_cb(lv_event_t *e) {
	ESP_LOGI(TAG, "Retrieve gesture event");

	lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_active());
	if (dir == LV_DIR_TOP) {
		screen_manager_push(&g_screen_manager, &applauncher_app);
	}
}

static void watchface_on_enter(App *self) {
	WatchFaceState *s = (WatchFaceState *)self->state;

	s->screen = lv_obj_create(NULL);
	lv_obj_set_style_bg_color(s->screen, lv_color_black(), LV_PART_MAIN);

	s->time_label = lv_label_create(s->screen);
	lv_obj_set_style_text_font(s->time_label, &lv_font_montserrat_28, 0);
	lv_obj_set_style_text_color(s->time_label, lv_color_white(), 0);
	lv_label_set_text(s->time_label, "--:--");
	lv_obj_align(s->time_label, LV_ALIGN_CENTER, 0, -40);

	s->steps_label = lv_label_create(s->screen);
	lv_obj_set_style_text_color(s->steps_label, lv_color_white(), 0);
	lv_label_set_text(s->steps_label, "0 Steps");
	lv_obj_align(s->steps_label, LV_ALIGN_CENTER, 0, 40);

	// Enable gesture detection and listen for swipe-up
	lv_obj_add_flag(s->screen, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_remove_flag(s->screen, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_add_event_cb(s->screen, watchface_gesture_cb, LV_EVENT_GESTURE, NULL);

	lv_screen_load(s->screen);
}

static void watchface_on_tick(App *self) {
	WatchFaceState *s = (WatchFaceState *)self->state;

	pcf85063a_datetime_t now;
	if (pcf85063a_get_time_date(&rtc_dev, &now) == ESP_OK) {
		char buf[9];
		snprintf(buf, sizeof(buf), "%02d:%02d", now.hour, now.min);
		lv_label_set_text(s->time_label, buf);
	}

	char steps_buf[16];
	snprintf(steps_buf, sizeof(steps_buf), "%lu steps", step_count);
	lv_label_set_text(s->steps_label, steps_buf);
}

static void watchface_on_exit(App *self) {
	WatchFaceState *s = (WatchFaceState *)self->state;
	lv_obj_del_async(s->screen);
}

static void watchface_on_pause(App *self) { /* nothing needed yet */ }
static void watchface_on_resume(App *self) {
	WatchFaceState *s = (WatchFaceState *)self->state;
	lv_screen_load(s->screen);
}

static const AppVTable watchface_vtable = {
    .on_enter = watchface_on_enter,
    .on_exit = watchface_on_exit,
    .on_pause = watchface_on_pause,
    .on_resume = watchface_on_resume,
    .on_tick = watchface_on_tick,
};

App watchface_app = {
    .vtable = &watchface_vtable,
    .state = &wf_state,
    .name = "WatchFace",
};
