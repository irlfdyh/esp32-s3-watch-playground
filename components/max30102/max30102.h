#pragma once
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdbool.h>
#include <stdint.h>

// ─── I2C wiring ───────────────────────────────────────
#define MAX30102_I2C_PORT I2C_NUM_0
#define MAX30102_SDA_PIN 15
#define MAX30102_SCL_PIN 14
#define MAX30102_I2C_FREQ 400000
#define MAX30102_I2C_ADDR 0x57 // fixed in silicon

// ─── Registers ───────────────────────────────────────────────────────────────
#define MAX30102_REG_INTR_STAT1 0x00
#define MAX30102_REG_INTR_STAT2 0x01
#define MAX30102_REG_INTR_EN1 0x02
#define MAX30102_REG_INTR_EN2 0x03
#define MAX30102_REG_FIFO_WR 0x04
#define MAX30102_REG_FIFO_OVF 0x05
#define MAX30102_REG_FIFO_RD 0x06
#define MAX30102_REG_FIFO_DATA 0x07
#define MAX30102_REG_FIFO_CFG 0x08
#define MAX30102_REG_MODE_CFG 0x09
#define MAX30102_REG_SPO2_CFG 0x0A
#define MAX30102_REG_LED1_PA 0x0C // Red LED
#define MAX30102_REG_LED2_PA 0x0D // IR LED
#define MAX30102_REG_PILOT_PA 0x10
#define MAX30102_REG_MULTI_CTL1 0x11
#define MAX30102_REG_MULTI_CTL2 0x12
#define MAX30102_REG_TEMP_INT 0x1F
#define MAX30102_REG_TEMP_FRAC 0x20
#define MAX30102_REG_TEMP_CFG 0x21
#define MAX30102_REG_PART_ID 0xFF // should read 0x15

// ─── Output struct ───────────────────────────────────────────────────────────
typedef struct {
  float heart_rate_bpm; // 0 if hr_valid == false
  float spo2_pct;       // 0 if spo2_valid == false
  bool hr_valid;
  bool spo2_valid;
} max30102_data_t;

// ─── Public API ──────────────────────────────────────────────────────────────

/**
 * Initialize I2C and the MAX30102 chip.
 * Call once before any other function.
 */
esp_err_t max30102_init(i2c_master_bus_handle_t bus_handle);

/**
 * Start the background FreeRTOS task that continuously reads the sensor and
 * forwards HR/SpO2 data via ble_secure_send_hr().
 */
void max30102_start_task(void);

/**
 * Signal the background task to stop (it will delete itself).
 */
void max30102_stop_task(void);

/**
 * One-shot synchronous read — useful for testing without the task.
 * Returns the latest computed values; may return hr_valid=false if the
 * buffer has not accumulated enough samples yet.
 */
esp_err_t max30102_read_latest(max30102_data_t *out);
