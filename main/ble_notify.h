#pragma once
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

extern QueueHandle_t notif_queue;

esp_err_t ble_notify_init(void);

void notif_consumer_task(void *arg);
