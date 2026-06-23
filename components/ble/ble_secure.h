#pragma once
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <stdbool.h>
#include <stdint.h>

// ─── Wire protocol: Watch → Phone (DATA notify) ──────────────────────────────

#define DATA_TYPE_HR 0x01     // heart-rate + SpO2 payload
#define DATA_TYPE_STATUS 0x02 // battery, step count, etc.
#define DATA_TYPE_ACK 0x03    // command acknowledgement

typedef struct __attribute__((packed)) {
  uint8_t type;          // DATA_TYPE_*
  uint16_t seq;          // monotonic sequence number
  uint32_t timestamp_ms; // xTaskGetTickCount * portTICK_PERIOD_MS

  union {
    struct __attribute__((packed)) {
      uint16_t hr_x10; // BPM * 10  (e.g. 725 → 72.5 BPM)
      uint8_t spo2;    // integer %
      uint8_t valid;   // bit0=hr_valid, bit1=spo2_valid
    } hr;

    struct __attribute__((packed)) {
      uint8_t battery_pct;
      uint32_t steps;
    } status;

    struct __attribute__((packed)) {
      uint8_t acked_cmd;
      uint8_t result; // 0=OK
    } ack;
  };
} watch_data_pkt_t;

// ─── Wire protocol: Phone → Watch (CMD write) ────────────────────────────────

#define CMD_START_HR 0x01 // param[0]=interval_s (0=continuous)
#define CMD_STOP_HR 0x02
#define CMD_SET_NAME 0x03       // param[0..n]=UTF-8 name, null-terminated
#define CMD_SYNC_TIME 0x04      // param[0..3]=unix epoch (big-endian)
#define CMD_REQUEST_STATUS 0x05 // watch replies with DATA_TYPE_STATUS notify

typedef struct __attribute__((packed)) {
  uint8_t cmd;
  uint8_t params[15]; // up to 15 bytes of parameters
} watch_cmd_pkt_t;

// ─── Callback for incoming commands ──────────────────────────────────────────
typedef void (*ble_cmd_cb_t)(uint8_t cmd, const uint8_t *params, uint8_t len);

// ─── Auth states (internal; exposed for logging) ─────────────────────────────
typedef enum {
  BLE_AUTH_NONE = 0,
  BLE_AUTH_PENDING, // connected, waiting for token write
  BLE_AUTH_OK,      // token validated
  BLE_AUTH_FAILED,  // wrong token → connection terminated
} ble_auth_state_t;

// ─── Public API ──────────────────────────────────────────────────────────────

/**
 * Initialize the NimBLE stack and register GATT services.
 * Does NOT start advertising — advertising is started on demand via
 * ble_secure_start_adv() (called by qr_pairing_show()).
 */
esp_err_t ble_secure_init(void);

/**
 * Start BLE advertising for at most timeout_ms milliseconds.
 * The advertising packet intentionally contains NO device name —
 * only the mandatory flags field.  The phone discovers the device
 * address from the QR code, not by scanning for a name.
 */
esp_err_t ble_secure_start_adv(uint32_t timeout_ms);

/** Stop advertising immediately. */
void ble_secure_stop_adv(void);

/** Returns true while a phone is connected (regardless of auth state). */
bool ble_secure_is_connected(void);

/** Returns true only after the phone has supplied the correct session token. */
bool ble_secure_is_authenticated(void);

/**
 * Copy the device's public BLE address as a 12-char uppercase hex string.
 * e.g. "AABBCCDDEEFF\0"
 * buf must be at least 13 bytes.
 */
void ble_secure_get_addr_str(char *buf, size_t len);

/**
 * Return the current session token (32-bit, hex in QR = 8 chars).
 * A new random token is generated automatically on each call to
 * ble_secure_start_adv() so every QR code session is unique.
 */
uint32_t ble_secure_get_session_token(void);

/**
 * Send a heart-rate / SpO2 notify to the connected + authenticated phone.
 * Safe to call from any FreeRTOS task.
 * Returns ESP_ERR_INVALID_STATE if not authenticated yet.
 */
esp_err_t ble_secure_send_hr(float hr_bpm, float spo2_pct, bool hr_valid);

/**
 * Send a generic status packet (battery %, step count).
 */
esp_err_t ble_secure_send_status(uint8_t battery_pct, uint32_t steps);

/**
 * Register a callback to be invoked when the phone sends a CMD write.
 * Invoked from the NimBLE host task — keep it short or post to a queue.
 */
void ble_secure_set_cmd_cb(ble_cmd_cb_t cb);

/** Queue handle for incoming command packets (alternative to callback). */
extern QueueHandle_t ble_cmd_queue;
