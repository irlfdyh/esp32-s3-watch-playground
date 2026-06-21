#pragma once
#include <stdbool.h>
#include <stdint.h>

#define NOTIF_HISTORY_MAX 10
#define NOTIF_MSG_MAX_LEN 64

typedef struct {
  char text[NOTIF_MSG_MAX_LEN];
  uint32_t timestamp_ms; // from xTaskGetTickCount-based time, just for ordering
} NotifEntry;

void notif_history_init(void);
void notif_history_add(const char *text);
int notif_history_count(void);
const NotifEntry *notif_history_get(int index); // 0 = most recent

// For the watch face banner: returns true once per new arrival, then clears the
// flag
bool notif_history_has_unread(void);
void notif_history_mark_read(void);
const NotifEntry *notif_history_latest(void);
