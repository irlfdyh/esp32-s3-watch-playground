#include "ble_notify.h"
#include "esp_log.h"
#include "freertos/idf_additions.h"
#include "notif_history.h"

static const char *TAG = "NotifConsumer";

void notif_consumer_task(void *arg) {
	char *msg;
	while (1) {
		if (xQueueReceive(notif_queue, &msg, portMAX_DELAY) == pdTRUE) {
			ESP_LOGI(TAG, "Got: %s", msg);
			notif_history_add(msg);
			free(msg);
		}
	}
}
