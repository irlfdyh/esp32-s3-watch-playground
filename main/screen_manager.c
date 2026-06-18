#include "screen_manager.h"
#include "esp_log.h"

static const char *TAG = "ScreenManager";

void screen_manager_init(ScreenManager *sm) { sm->top = -1; }

void screen_manager_push(ScreenManager *sm, App *app) {

	if (sm->top >= SCREEN_STACK_MAX - 1) {
		ESP_LOGE(TAG, "Stack full, cannot push %s", app->name);
		return;
	}

	if (sm->top >= 0) {
		APP_PAUSE(sm->stack[sm->top]);
	}

	sm->top++;
	sm->stack[sm->top] = app;
	APP_ENTER(app);
	ESP_LOGI(TAG, "Pushed: %s (depth %d)", app->name, sm->top + 1);
}

void screen_manager_pop(ScreenManager *sm) {
	if (sm->top <= 0) {
		ESP_LOGW(TAG, "Cannot pop the root screen");
		return;
	}

	App *dying = sm->stack[sm->top];
	APP_EXIT(dying);
	sm->top--;
	APP_RESUME(sm->stack[sm->top]);
	ESP_LOGI(TAG, "Popped: %s, resumed: %s", dying->name, sm->stack[sm->top]->name);
}

void screen_manager_navigate(ScreenManager *sm, App *app) {
	if (sm->top >= 0) {
		APP_EXIT(sm->stack[sm->top]);
	} else {
		sm->top = 0; // First screen ever
	}

	sm->stack[sm->top] = app;
	APP_ENTER(app);
	ESP_LOGI(TAG, "Navigated to: %s", app->name);
}

void screen_manager_tick(ScreenManager *sm) {
	if (sm->top >= 0) {
		APP_TICK(sm->stack[sm->top]);
	}
}

App *screen_manager_current(ScreenManager *sm) { return sm->top >= 0 ? sm->stack[sm->top] : NULL; }
