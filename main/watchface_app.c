#include "app.h"
#include "app_launcher.h"
#include "core/lv_obj_style.h"
#include "core/lv_obj_style_gen.h"
#include "display/lv_display.h"
#include "esp_log.h"
#include "freertos/idf_additions.h"
#include "indev/lv_indev.h"
#include "lv_api_map_v8.h"
#include "misc/lv_color.h"
#include "notif_history.h"
#include "pcf85063a.h"
#include "screen_manager.h"
#include "sensors.h"

typedef struct {
	lv_obj_t *screen;
	lv_obj_t *time_label;
	lv_obj_t *steps_label;
	lv_obj_t *banner;	// NEW
	lv_obj_t *banner_label; // NEW
	TickType_t banner_shown_at;
	bool banner_visible;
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

	s->banner = lv_obj_create(s->screen);
	lv_obj_set_size(s->banner, 380, 50);
	lv_obj_align(s->banner, LV_ALIGN_TOP_MID, 0, 10);
	lv_obj_set_style_bg_color(s->banner, lv_color_hex(0x2196F3), 0);
	lv_obj_set_style_radius(s->banner, 10, 0);
	lv_obj_add_flag(s->banner, LV_OBJ_FLAG_HIDDEN); // hidden by default

	s->banner_label = lv_label_create(s->banner);
	lv_obj_set_style_text_color(s->banner_label, lv_color_white(), 0);
	lv_obj_center(s->banner_label);

	s->banner_visible = false;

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

	// Check for a new notification
	if (notif_history_has_unread()) {
		const NotifEntry *latest = notif_history_latest();
		if (latest) {
			lv_label_set_text(s->banner_label, latest->text);
			lv_obj_clear_flag(s->banner, LV_OBJ_FLAG_HIDDEN);
			s->banner_visible = true;
			s->banner_shown_at = xTaskGetTickCount();
		}
		notif_history_mark_read();
	}

	// Auto-hide the banner after 3 seconds
	if (s->banner_visible && (xTaskGetTickCount() - s->banner_shown_at) > pdMS_TO_TICKS(3000)) {
		lv_obj_add_flag(s->banner, LV_OBJ_FLAG_HIDDEN);
		s->banner_visible = false;
	}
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
