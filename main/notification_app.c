#include "notification_app.h"
#include "notif_history.h"
#include "screen_manager.h"

typedef struct {
	lv_obj_t *screen;
} NotificationState;

static NotificationState notif_state;

static void back_btn_cb(lv_event_t *e) { screen_manager_pop(&g_screen_manager); }

static void notification_on_enter(App *self) {
	NotificationState *s = (NotificationState *)self->state;

	s->screen = lv_obj_create(NULL);

	lv_obj_t *title = lv_label_create(s->screen);
	lv_label_set_text(title, "Notifications");
	lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 15);

	lv_obj_t *list = lv_list_create(s->screen);
	lv_obj_set_size(list, 380, 380);
	lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 50);

	int n = notif_history_count();
	if (n == 0) {
		lv_list_add_text(list, "No notifications yet");
	} else {
		for (int i = 0; i < n; i++) {
			const NotifEntry *entry = notif_history_get(i);
			if (entry) {
				lv_list_add_text(list, entry->text);
			}
		}
	}

	lv_obj_t *back_btn = lv_btn_create(s->screen);
	lv_obj_set_size(back_btn, 100, 50);
	lv_obj_align(back_btn, LV_ALIGN_BOTTOM_MID, 0, -10);
	lv_obj_add_event_cb(back_btn, back_btn_cb, LV_EVENT_CLICKED, NULL);
	lv_obj_t *back_lbl = lv_label_create(back_btn);
	lv_label_set_text(back_lbl, "Back");
	lv_obj_center(back_lbl);

	lv_screen_load(s->screen); // load LAST, after everything's built
}

static void notification_on_exit(App *self) {
	NotificationState *s = (NotificationState *)self->state;
	lv_obj_del_async(s->screen);
}

static void notification_on_pause(App *self) {}
static void notification_on_resume(App *self) {
	NotificationState *s = (NotificationState *)self->state;
	lv_screen_load(s->screen);
}
static void notification_on_tick(App *self) {}

static const AppVTable notification_vtable = {
    .on_enter = notification_on_enter,
    .on_exit = notification_on_exit,
    .on_pause = notification_on_pause,
    .on_resume = notification_on_resume,
    .on_tick = notification_on_tick,
};

App notification_app = {
    .vtable = &notification_vtable,
    .state = &notif_state,
    .name = "Notifications",
};
