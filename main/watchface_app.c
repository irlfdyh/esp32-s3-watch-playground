#include "app.h"
#include "esp_log.h"
#include "pcf85063a.h"
#include "sensors.h"

typedef struct {
	lv_obj_t *screen;
	lv_obj_t *time_label;
	lv_obj_t *steps_label;
} WatchFaceState;

static WatchFaceState wf_state;

static void watchface_on_enter(App *self) {
	WatchFaceState *s = (WatchFaceState *)self->state;

	s->screen = lv_obj_create(NULL);
	lv_screen_load(s->screen);

	s->time_label = lv_label_create(s->screen);
	lv_obj_set_style_text_font(s->time_label, &lv_font_montserrat_28, 0);
	lv_obj_align(s->time_label, LV_ALIGN_CENTER, 0, -20);
	lv_label_set_text(s->time_label, "--:--");

	s->steps_label = lv_label_create(s->screen);
	lv_obj_align(s->steps_label, LV_ALIGN_CENTER, 0, 30);
	lv_label_set_text(s->steps_label, "0 Steps");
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
	lv_obj_del(s->screen);
}

static void watchface_on_pause(App *self) { /* nothing needed yet */ }
static void watchface_on_resume(App *self) { /* nothing needed yet */ }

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
