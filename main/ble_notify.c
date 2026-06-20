#include "ble_notify.h"
#include "esp_log.h"
#include "esp_nimble_hci.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include <string.h>

static const char *TAG = "BLE";

QueueHandle_t notif_queue;

#define NOTIF_MSG_MAX_LEN 64

// Custom 128-bit UUIDs for our service/characteristic — randomly generated,
// just needs to be unique and match whatever phone-side app you write/use
static const ble_uuid128_t notif_svc_uuid = BLE_UUID128_INIT(
    0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf0);

static const ble_uuid128_t notif_chr_uuid = BLE_UUID128_INIT(
    0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf1, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc, 0xde, 0xf1);

static uint16_t notif_chr_val_handle;
static uint16_t conn_handle = BLE_HS_CONN_HANDLE_NONE;

// Called when the phone WRITES a notification message to our characteristic
static int notif_chr_access_cb(uint16_t conn_handle, uint16_t attr_handle,
			       struct ble_gatt_access_ctxt *ctxt, void *arg) {
	if (ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
		uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
		if (len >= NOTIF_MSG_MAX_LEN)
			len = NOTIF_MSG_MAX_LEN - 1;

		char *msg = malloc(NOTIF_MSG_MAX_LEN);
		if (!msg)
			return BLE_ATT_ERR_INSUFFICIENT_RES;

		ble_hs_mbuf_to_flat(ctxt->om, msg, len, NULL);
		msg[len] = '\0';

		ESP_LOGI(TAG, "Received: %s", msg);

		// Post to queue — NEVER touch LVGL from here directly
		if (xQueueSend(notif_queue, &msg, pdMS_TO_TICKS(100)) != pdTRUE) {
			ESP_LOGW(TAG, "Queue full, dropping notification");
			free(msg);
		}
		return 0;
	}
	return BLE_ATT_ERR_UNLIKELY;
}

static const struct ble_gatt_svc_def gatt_svcs[] = {
    {
	.type = BLE_GATT_SVC_TYPE_PRIMARY,
	.uuid = &notif_svc_uuid.u,
	.characteristics =
	    (struct ble_gatt_chr_def[]){
		{
		    .uuid = &notif_chr_uuid.u,
		    .access_cb = notif_chr_access_cb,
		    .val_handle = &notif_chr_val_handle,
		    .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_NOTIFY,
		},
		{0} // terminator
	    },
    },
    {0} // terminator
};

static void ble_advertise(void) {
	struct ble_gap_adv_params adv_params = {0};
	struct ble_hs_adv_fields fields = {0};

	fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
	fields.name = (uint8_t *)"MyWatch";
	fields.name_len = strlen("MyWatch");
	fields.name_is_complete = 1;

	ble_gap_adv_set_fields(&fields);

	adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
	adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

	ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL, BLE_HS_FOREVER, &adv_params, NULL, NULL);
	ESP_LOGI(TAG, "Advertising started as 'MyWatch'");
}

static void ble_on_sync(void) { ble_advertise(); }

static void ble_host_task(void *param) {
	nimble_port_run();
	nimble_port_freertos_deinit();
}

esp_err_t ble_notify_init(void) {
	notif_queue = xQueueCreate(8, sizeof(char *));
	if (!notif_queue)
		return ESP_ERR_NO_MEM;

	esp_err_t ret = nimble_port_init();
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "nimble_port_init failed: %d", ret);
		return ret;
	}

	ble_hs_cfg.sync_cb = ble_on_sync;

	ble_svc_gap_init();
	ble_svc_gatt_init();

	ble_gatts_count_cfg(gatt_svcs);
	ble_gatts_add_svcs(gatt_svcs);

	ble_svc_gap_device_name_set("MyWatch");

	nimble_port_freertos_init(ble_host_task);

	ESP_LOGI(TAG, "BLE initialized");
	return ESP_OK;
}
