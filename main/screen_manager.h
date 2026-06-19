#pragma once
#include "app.h"

#define SCREEN_STACK_MAX 8

// How long to wait for the display lock before giving up.
// Transitions (push/pop/navigate) wait longer since they're user-triggered
// and rare; tick waits briefly since it runs every 500ms and a missed
// frame is harmless.
#define SCREEN_MGR_LOCK_TIMEOUT_TRANSITION_MS 500
#define SCREEN_MGR_LOCK_TIMEOUT_TICK_MS 20

typedef struct {
  App *stack[SCREEN_STACK_MAX];
  int top;
} ScreenManager;

extern ScreenManager g_screen_manager;

void screen_manager_init(ScreenManager *sm);

// NOTE: push/pop/navigate/tick all internally take bsp_display_lock()
// with a real timeout, and check its return value. Callers must NOT
// hold the lock themselves when calling these — app on_enter/on_exit/
// on_pause/on_resume implementations should NOT call bsp_display_lock()
// /unlock() either; ScreenManager owns that entirely.
//
// IMPORTANT: on_enter/on_exit/on_pause/on_resume run WHILE the lock is
// held. Do not put blocking work in them (I2C reads, file I/O, network,
// vTaskDelay) — only LVGL object creation/teardown. Blocking work belongs
// in a separate task that feeds data through shared state (the same
// pattern as imu_dev/rtc_dev/step_count).
void screen_manager_push(ScreenManager *sm, App *app);
void screen_manager_pop(ScreenManager *sm);
void screen_manager_navigate(ScreenManager *sm, App *app);
void screen_manager_tick(ScreenManager *sm);
App *screen_manager_current(ScreenManager *sm);
