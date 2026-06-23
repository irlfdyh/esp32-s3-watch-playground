#include "ble_secure.h"
#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include <string.h>

static const char *TAG = "BLE_SECURE";

// ─── GATT UUIDs ──────────────────────────────────────────────────────────────
// 128-bit UUIDs — unique to this application.
// The mobile app must use the same values.

// Service: FA-CE-FA-CE-...
static const ble_uuid128_t s_svc_uuid = BLE_UUID128_INIT(
    0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA);

// Auth CHR (phone → watch, write only): token validation
static const ble_uuid128_t s_auth_uuid = BLE_UUID128_INIT(
    0x01, 0x00, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA);

// CMD CHR (phone → watch, write): command packets
static const ble_uuid128_t s_cmd_uuid = BLE_UUID128_INIT(
    0x02, 0x00, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA);

// DATA CHR (watch → phone, notify): HR, SpO2, status packets
static const ble_uuid128_t s_data_uuid = BLE_UUID128_INIT(
    0x03, 0x00, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA, 0xCE, 0xFA);

// ─── Internal state ──────────────────────────────────────────────────────────
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_data_val_hdl = 0;
static ble_auth_state_t s_auth_state = BLE_AUTH_NONE;
static uint32_t s_session_token = 0;
static uint16_t s_pkt_seq = 0;
static ble_cmd_cb_t s_cmd_cb = NULL;
static TimerHandle_t s_adv_timer = NULL;
static bool s_adv_active = false;

QueueHandle_t ble_cmd_queue = NULL;

// ─── Advertising timeout handler ─────────────────────────────────────────────

static void adv_timeout_cb(TimerHandle_t timer) {
	ESP_LOGW(TAG, "Advertising timed out — no connection received");
	ble_secure_stop_adv();
	// Notify UI: no connection — qr_pairing.c can register a hook here if needed
	// (or use the ble_cmd_queue / an event group)
}

// ─── GATT access callbacks ───────────────────────────────────────────────────

/**
 * AUTH characteristic — phone writes the 8-char hex token from the QR code.
 * On match: mark auth OK and start sensor task.
 * On mismatch: terminate the connection after a short delay.
 */
static int auth_chr_cb(uint16_t conn_hdl, uint16_t attr_hdl, struct ble_gatt_access_ctxt *ctxt,
		       void *arg) {
	if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR)
		return BLE_ATT_ERR_UNLIKELY;

	if (s_auth_state != BLE_AUTH_PENDING) {
		ESP_LOGW(TAG, "Auth write but state is not PENDING");
		return BLE_ATT_ERR_UNLIKELY;
	}

	uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
	if (len > 8)
		len = 8;

	char buf[9] = {0};
	ble_hs_mbuf_to_flat(ctxt->om, buf, len, NULL);
	buf[len] = '\0';

	uint32_t received = (uint32_t)strtoul(buf, NULL, 16);
	ESP_LOGI(TAG, "Token received: %s (expected %08lX)", buf, (unsigned long)s_session_token);

	if (received == s_session_token) {
		s_auth_state = BLE_AUTH_OK;
		ESP_LOGI(TAG, "Authentication PASSED");
		// Send a STATUS notify to confirm auth to the phone
		ble_secure_send_status(100 /*battery placeholder*/, 0);
	} else {
		s_auth_state = BLE_AUTH_FAILED;
		ESP_LOGW(TAG, "Authentication FAILED — terminating connection");
		// Give the phone time to receive the ATT error before we drop
		vTaskDelay(pdMS_TO_TICKS(200));
		ble_gap_terminate(conn_hdl, BLE_ERR_AUTH_FAIL);
	}

	return 0;
}

/**
 * CMD characteristic — phone writes command packets (watch_cmd_pkt_t).
 * Only accepted after successful authentication.
 */
static int cmd_chr_cb(uint16_t conn_hdl, uint16_t attr_hdl, struct ble_gatt_access_ctxt *ctxt,
		      void *arg) {
	if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR)
		return BLE_ATT_ERR_UNLIKELY;

	if (s_auth_state != BLE_AUTH_OK) {
		ESP_LOGW(TAG, "CMD write before auth — rejected");
		return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
	}

	uint16_t len = OS_MBUF_PKTLEN(ctxt->om);
	if (len < 1)
		return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
	if (len > sizeof(watch_cmd_pkt_t))
		len = sizeof(watch_cmd_pkt_t);

	watch_cmd_pkt_t *pkt = malloc(sizeof(watch_cmd_pkt_t));
	if (!pkt)
		return BLE_ATT_ERR_INSUFFICIENT_RES;

	memset(pkt, 0, sizeof(watch_cmd_pkt_t));
	ble_hs_mbuf_to_flat(ctxt->om, pkt, len, NULL);

	ESP_LOGI(TAG, "CMD 0x%02X received", pkt->cmd);

	// Dispatch via callback or queue
	if (s_cmd_cb) {
		s_cmd_cb(pkt->cmd, pkt->params, (uint8_t)(len - 1));
		free(pkt);
	} else if (ble_cmd_queue) {
		if (xQueueSend(ble_cmd_queue, &pkt, pdMS_TO_TICKS(50)) != pdTRUE) {
			ESP_LOGW(TAG, "CMD queue full — dropping");
			free(pkt);
		}
	} else {
		free(pkt);
	}

	return 0;
}

// ─── GATT service table ──────────────────────────────────────────────────────

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
	.type = BLE_GATT_SVC_TYPE_PRIMARY,
	.uuid = &s_svc_uuid.u,
	.characteristics =
	    (struct ble_gatt_chr_def[]){
		// ── Auth (write, no security required before auth) ──────────────
		{
		    .uuid = &s_auth_uuid.u,
		    .access_cb = auth_chr_cb,
		    .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_WRITE,
		},
		// ── CMD (write, token auth enforced inside callback) ────────────
		{
		    .uuid = &s_cmd_uuid.u,
		    .access_cb = cmd_chr_cb,
		    .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP,
		},
		// ── DATA (notify — watch pushes HR/SpO2/status) ─────────────────
		{
		    .uuid = &s_data_uuid.u,
		    .access_cb = NULL, // read not supported; notify only
		    .val_handle = &s_data_val_hdl,
		    .flags = BLE_GATT_CHR_F_NOTIFY,
		},
		{0} // terminator
	    },
    },
    {0} // terminator
};

// ─── GAP event handler ───────────────────────────────────────────────────────

static int gap_event_cb(struct ble_gap_event *event, void *arg) {
	switch (event->type) {

	case BLE_GAP_EVENT_CONNECT:
		if (event->connect.status == 0) {
			s_conn_handle = event->connect.conn_handle;
			s_auth_state = BLE_AUTH_PENDING;
			ESP_LOGI(TAG, "Phone connected — waiting for token auth");

			// Stop advertising immediately; only one connection supported
			ble_secure_stop_adv();
		} else {
			s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
			s_auth_state = BLE_AUTH_NONE;
			ESP_LOGW(TAG, "Connection failed (status %d)", event->connect.status);
		}
		break;

	case BLE_GAP_EVENT_DISCONNECT:
		ESP_LOGI(TAG, "Disconnected (reason %d)", event->disconnect.reason);
		s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
		s_auth_state = BLE_AUTH_NONE;
		// Do NOT re-advertise — the user must scan a new QR to reconnect.
		break;

	case BLE_GAP_EVENT_MTU:
		ESP_LOGI(TAG, "MTU updated to %d", event->mtu.value);
		break;

	default:
		break;
	}
	return 0;
}

// ─── BLE host task ───────────────────────────────────────────────────────────

static void ble_host_task(void *arg) {
	nimble_port_run();
	nimble_port_freertos_deinit();
}

static void on_ble_sync(void) {
	// BLE stack is ready; do NOT advertise yet.
	// Advertising starts only when the user requests a QR pairing session.
	ESP_LOGI(TAG, "BLE stack synced and ready");
}

// ─── Public API ──────────────────────────────────────────────────────────────

esp_err_t ble_secure_init(void) {
	ble_cmd_queue = xQueueCreate(8, sizeof(watch_cmd_pkt_t *));
	if (!ble_cmd_queue)
		return ESP_ERR_NO_MEM;

	s_adv_timer =
	    xTimerCreate("adv_timeout", pdMS_TO_TICKS(60000), pdFALSE, NULL, adv_timeout_cb);
	if (!s_adv_timer)
		return ESP_ERR_NO_MEM;

	esp_err_t ret = nimble_port_init();
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "nimble_port_init: %d", ret);
		return ret;
	}

	ble_hs_cfg.sync_cb = on_ble_sync;

	ble_svc_gap_init();
	ble_svc_gatt_init();
	ble_gatts_count_cfg(s_gatt_svcs);
	ble_gatts_add_svcs(s_gatt_svcs);

	// Device name used in GAP (not in the advertising packet — see start_adv)
	ble_svc_gap_device_name_set("MyWatch");

	nimble_port_freertos_init(ble_host_task);

	ESP_LOGI(TAG, "BLE secure module initialized (advertising is OFF)");
	return ESP_OK;
}

esp_err_t ble_secure_start_adv(uint32_t timeout_ms) {
	if (s_adv_active) {
		ESP_LOGW(TAG, "Already advertising");
		return ESP_OK;
	}

	// Rotate the session token each time we show a new QR
	s_session_token = esp_random();
	s_pkt_seq = 0;
	ESP_LOGI(TAG, "New session token: %08lX", (unsigned long)s_session_token);

	// ── Minimal advertising payload: flags only, NO name ────────────────────
	// An unaware scanner sees only an anonymous connectable device.
	struct ble_hs_adv_fields fields = {0};
	fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
	// Deliberately omit .name to prevent passive discovery

	int rc = ble_gap_adv_set_fields(&fields);
	if (rc != 0) {
		ESP_LOGE(TAG, "adv_set_fields: %d", rc);
		return ESP_FAIL;
	}

	struct ble_gap_adv_params adv_params = {
	    .conn_mode = BLE_GAP_CONN_MODE_UND,
	    .disc_mode = BLE_GAP_DISC_MODE_GEN,
	};

	rc = ble_gap_adv_start(BLE_OWN_ADDR_PUBLIC, NULL,
			       BLE_HS_FOREVER, // we control stop via timer / connect
			       &adv_params, gap_event_cb, NULL);
	if (rc != 0) {
		ESP_LOGE(TAG, "adv_start: %d", rc);
		return ESP_FAIL;
	}

	s_adv_active = true;
	xTimerChangePeriod(s_adv_timer, pdMS_TO_TICKS(timeout_ms), 0);
	xTimerStart(s_adv_timer, 0);

	ESP_LOGI(TAG, "Advertising started (anon, %lu ms window)", (unsigned long)timeout_ms);
	return ESP_OK;
}

void ble_secure_stop_adv(void) {
	xTimerStop(s_adv_timer, 0);
	if (s_adv_active) {
		ble_gap_adv_stop();
		s_adv_active = false;
		ESP_LOGI(TAG, "Advertising stopped");
	}
}

bool ble_secure_is_connected(void) { return s_conn_handle != BLE_HS_CONN_HANDLE_NONE; }

bool ble_secure_is_authenticated(void) { return s_auth_state == BLE_AUTH_OK; }

void ble_secure_get_addr_str(char *buf, size_t len) {
	if (!buf || len < 13)
		return;
	uint8_t addr[6];
	uint8_t addr_type;
	ble_hs_id_infer_auto(0, &addr_type);
	ble_hs_id_copy_addr(addr_type, addr, NULL);
	// BLE address bytes are little-endian; reverse to human-readable order
	snprintf(buf, len, "%02X%02X%02X%02X%02X%02X", addr[5], addr[4], addr[3], addr[2], addr[1],
		 addr[0]);
}

uint32_t ble_secure_get_session_token(void) { return s_session_token; }

void ble_secure_set_cmd_cb(ble_cmd_cb_t cb) { s_cmd_cb = cb; }

// ─── Data send helpers ───────────────────────────────────────────────────────

static esp_err_t send_notify(const void *data, size_t len) {
	if (!ble_secure_is_authenticated())
		return ESP_ERR_INVALID_STATE;

	struct os_mbuf *om = ble_hs_mbuf_from_flat(data, len);
	if (!om)
		return ESP_ERR_NO_MEM;

	int rc = ble_gatts_notify_custom(s_conn_handle, s_data_val_hdl, om);
	if (rc != 0) {
		ESP_LOGW(TAG, "notify_custom: %d", rc);
		return ESP_FAIL;
	}
	return ESP_OK;
}

esp_err_t ble_secure_send_hr(float hr_bpm, float spo2_pct, bool hr_valid) {
	watch_data_pkt_t pkt = {
	    .type = DATA_TYPE_HR,
	    .seq = s_pkt_seq++,
	    .timestamp_ms = xTaskGetTickCount() * portTICK_PERIOD_MS,
	    .hr =
		{
		    .hr_x10 = (uint16_t)(hr_bpm * 10.0f),
		    .spo2 = (uint8_t)spo2_pct,
		    .valid = (uint8_t)((hr_valid ? 0x01 : 0x00) | (spo2_pct > 70.0f ? 0x02 : 0x00)),
		},
	};
	return send_notify(&pkt, sizeof(pkt));
}

esp_err_t ble_secure_send_status(uint8_t battery_pct, uint32_t steps) {
	watch_data_pkt_t pkt = {
	    .type = DATA_TYPE_STATUS,
	    .seq = s_pkt_seq++,
	    .timestamp_ms = xTaskGetTickCount() * portTICK_PERIOD_MS,
	    .status =
		{
		    .battery_pct = battery_pct,
		    .steps = steps,
		},
	};
	return send_notify(&pkt, sizeof(pkt));
}
