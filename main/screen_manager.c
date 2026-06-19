#include "screen_manager.h"
#include "esp-bsp.h"
#include "esp_log.h"

static const char *TAG = "ScreenManager";

ScreenManager g_screen_manager;

void screen_manager_init(ScreenManager *sm) { sm->top = -1; }

void screen_manager_push(ScreenManager *sm, App *app) {
	if (sm->top >= SCREEN_STACK_MAX - 1) {
		ESP_LOGE(TAG, "Stack full, cannot push %s", app->name);
		return;
	}

	if (!bsp_display_lock(SCREEN_MGR_LOCK_TIMEOUT_TRANSITION_MS)) {
		ESP_LOGE(TAG, "Failed to acquire display lock, aborting push of %s", app->name);
		return;
	}

	if (sm->top >= 0) {
		APP_PAUSE(sm->stack[sm->top]);
	}
	sm->top++;
	sm->stack[sm->top] = app;
	APP_ENTER(app);

	bsp_display_unlock();

	ESP_LOGI(TAG, "Pushed: %s (depth %d)", app->name, sm->top + 1);
}

void screen_manager_pop(ScreenManager *sm) {
	if (sm->top <= 0) {
		ESP_LOGW(TAG, "Cannot pop the root screen");
		return;
	}

	if (!bsp_display_lock(SCREEN_MGR_LOCK_TIMEOUT_TRANSITION_MS)) {
		ESP_LOGE(TAG, "Failed to acquire display lock, aborting pop");
		return;
	}

	App *dying = sm->stack[sm->top];
	APP_EXIT(dying);
	sm->top--;
	APP_RESUME(sm->stack[sm->top]);

	bsp_display_unlock();

	ESP_LOGI(TAG, "Popped: %s, resumed: %s", dying->name, sm->stack[sm->top]->name);
}

void screen_manager_navigate(ScreenManager *sm, App *app) {
	if (!bsp_display_lock(SCREEN_MGR_LOCK_TIMEOUT_TRANSITION_MS)) {
		ESP_LOGE(TAG, "Failed to acquire display lock, aborting navigate to %s", app->name);
		return;
	}

	if (sm->top >= 0) {
		APP_EXIT(sm->stack[sm->top]);
	} else {
		sm->top = 0;
	}
	sm->stack[sm->top] = app;
	APP_ENTER(app);

	bsp_display_unlock();

	ESP_LOGI(TAG, "Navigated to: %s", app->name);
}

void screen_manager_tick(ScreenManager *sm) {
	if (sm->top < 0) {
		return;
	}

	// Short timeout: this runs every ~500ms from ui_tick_task. If the lock
	// is briefly busy (e.g. mid-transition), it's safe and correct to just
	// skip this frame rather than block the sensor/tick task waiting.
	if (bsp_display_lock(SCREEN_MGR_LOCK_TIMEOUT_TICK_MS)) {
		APP_TICK(sm->stack[sm->top]);
		bsp_display_unlock();
	} else {
		ESP_LOGW(TAG, "Tick skipped, display lock busy");
	}
}

App *screen_manager_current(ScreenManager *sm) { return sm->top >= 0 ? sm->stack[sm->top] : NULL; }
