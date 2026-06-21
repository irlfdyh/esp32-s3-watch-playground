#include "notif_history.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <string.h>

static NotifEntry history[NOTIF_HISTORY_MAX];
static int count = 0; // how many slots are filled (caps at MAX)
static int head = 0;  // index where the NEXT entry will be written
static volatile bool unread = false;
static SemaphoreHandle_t history_mutex;

void notif_history_init(void) { history_mutex = xSemaphoreCreateMutex(); }

void notif_history_add(const char *text) {
	xSemaphoreTake(history_mutex, portMAX_DELAY);

	strncpy(history[head].text, text, NOTIF_MSG_MAX_LEN - 1);
	history[head].text[NOTIF_MSG_MAX_LEN - 1] = '\0';
	history[head].timestamp_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;

	head = (head + 1) % NOTIF_HISTORY_MAX;
	if (count < NOTIF_HISTORY_MAX)
		count++;
	unread = true;

	xSemaphoreGive(history_mutex);
}

int notif_history_count(void) { return count; }

const NotifEntry *notif_history_get(int index) {
	// index 0 = most recently added
	if (index < 0 || index >= count)
		return NULL;
	int real_index = (head - 1 - index + NOTIF_HISTORY_MAX) % NOTIF_HISTORY_MAX;
	return &history[real_index];
}

const NotifEntry *notif_history_latest(void) { return notif_history_get(0); }

bool notif_history_has_unread(void) { return unread; }

void notif_history_mark_read(void) { unread = false; }
