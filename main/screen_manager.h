#pragma once
#include "app.h"

#define SCREEN_STACK_MAX 8   // plenty for a watch — avoid heap churn on embedded

typedef struct {
    App *stack[SCREEN_STACK_MAX];
    int top;   // -1 means empty
} ScreenManager;

extern ScreenManager g_screen_manager;

void screen_manager_init(ScreenManager *sm);
void screen_manager_push(ScreenManager *sm, App *app);
void screen_manager_pop(ScreenManager *sm);
void screen_manager_navigate(ScreenManager *sm, App *app);
void screen_manager_tick(ScreenManager *sm);
App *screen_manager_current(ScreenManager *sm);