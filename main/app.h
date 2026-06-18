#pragma once
#include "lvgl.h"

typedef struct App App;

typedef struct {
  void (*on_enter)(App *self);
  void (*on_exit)(App *self);
  void (*on_pause)(App *self);
  void (*on_resume)(App *self);
  void (*on_tick)(App *self);
} AppVTable;

struct App {
  const AppVTable *vtable; // which functions this app implements
  void *state;             // app-specific data (e.g. the lv_obj_t* screen)
  const char *name;        // for debugging/logging
};

#define APP_ENTER(app)                                                         \
  do {                                                                         \
    if ((app)->vtable->on_enter)                                               \
      (app)->vtable->on_enter(app);                                            \
  } while (0)

#define APP_EXIT(app)                                                          \
  do {                                                                         \
    if ((app)->vtable->on_exit)                                                \
      (app)->vtable->on_exit(app);                                             \
  } while (0)

#define APP_PAUSE(app)                                                         \
  do {                                                                         \
    if ((app)->vtable->on_pause)                                               \
      (app)->vtable->on_pause(app);                                            \
  } while (0)

#define APP_RESUME(app)                                                        \
  do {                                                                         \
    if ((app)->vtable->on_resume)                                              \
      (app)->vtable->on_resume(app);                                           \
  } while (0)

#define APP_TICK(app)                                                          \
  do {                                                                         \
    if ((app)->vtable->on_tick)                                                \
      (app)->vtable->on_tick(app);                                             \
  } while (0)
