#include "max30102.h"
#include "ble_secure.h" // for ble_secure_send_hr()
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <math.h>
#include <string.h>

static const char *TAG = "MAX30102";

// ─── HR algorithm tunables ───────────────────────────────────────────────────
// Effective sample rate after averaging: 100 sps / 4 = 25 sps
#define EFFECTIVE_SPS 25
#define HR_BUFFER_SAMPLES 100 // ~4 seconds of data
#define BPM_HISTORY 6	      // averaged over this many beat intervals
#define MIN_INTERVAL_MS 300   // 200 BPM max
#define MAX_INTERVAL_MS 2000  // 30  BPM min
#define AC_THRESHOLD_PCT 20   // % of peak-to-peak for crossing detection

// ─── Internal state ──────────────────────────────────────────────────────────
static int32_t s_ir_buf[HR_BUFFER_SAMPLES];
static int32_t s_red_buf[HR_BUFFER_SAMPLES];
static uint8_t s_buf_idx = 0;
static bool s_buf_full = false;

static float s_hr_bpm = 0.0f;
static float s_spo2_pct = 0.0f;
static bool s_hr_valid = false;
static bool s_spo2_valid = false;

static TaskHandle_t s_task_handle = NULL;
static volatile bool s_task_run = false;

// ─── Next-Gen I2C Handle ─────────────────────────────────────────────────────
static i2c_master_dev_handle_t s_i2c_dev_handle = NULL;

// ─── I2C helpers ─────────────────────────────────────────────────────────────
static esp_err_t i2c_write_reg(uint8_t reg, uint8_t val) {
	uint8_t write_buf[2] = {reg, val};
	return i2c_master_transmit(s_i2c_dev_handle, write_buf, 2, pdMS_TO_TICKS(100));
}

static esp_err_t i2c_read_reg(uint8_t reg, uint8_t *val) {
	return i2c_master_transmit_receive(s_i2c_dev_handle, &reg, 1, val, 1, pdMS_TO_TICKS(100));
}

static esp_err_t fifo_read_sample(uint32_t *red_out, uint32_t *ir_out) {
	uint8_t reg = MAX30102_REG_FIFO_DATA;
	uint8_t buf[6];

	esp_err_t ret =
	    i2c_master_transmit_receive(s_i2c_dev_handle, &reg, 1, buf, 6, pdMS_TO_TICKS(100));

	if (ret == ESP_OK) {
		*red_out = ((uint32_t)buf[0] << 16 | (uint32_t)buf[1] << 8 | buf[2]) & 0x3FFFF;
		*ir_out = ((uint32_t)buf[3] << 16 | (uint32_t)buf[4] << 8 | buf[5]) & 0x3FFFF;
	}
	return ret;
}

static uint8_t fifo_available(void) {
	uint8_t wr = 0, rd = 0;

	esp_err_t ret_wr = i2c_read_reg(MAX30102_REG_FIFO_WR, &wr);
	esp_err_t ret_rd = i2c_read_reg(MAX30102_REG_FIFO_RD, &rd);

	// Check if the I2C bus is failing during background operations
	if (ret_wr != ESP_OK || ret_rd != ESP_OK) {
		ESP_LOGE(TAG, "I2C Error inside task! WR_err: %s, RD_err: %s",
			 esp_err_to_name(ret_wr), esp_err_to_name(ret_rd));
		return 0;
	}

	// Print raw values occasionally to see if the sensor's engine is ticking
	static uint16_t trace_ctr = 0;
	if (++trace_ctr >= 50) { // Roughly every 2 seconds
		trace_ctr = 0;
		ESP_LOGI(TAG, "Raw Hardware Pointers -> Write Ptr: %d | Read Ptr: %d", wr, rd);
	}

	return (wr - rd) & 0x1F;
}
// ─── Heart-rate & SpO2 algorithm ─────────────────────────────────────────────

/**
 * Recompute HR and SpO2 from the rolling buffers.
 *
 * Method:
 *   1. DC removal via mean subtraction.
 *   2. Threshold-based rising-edge zero-crossing on the IR AC signal.
 *   3. BPM = average of last BPM_HISTORY inter-crossing intervals.
 *   4. SpO2 from the R ratio (AC_red/DC_red)/(AC_ir/DC_ir) using empirical
 *      coefficients from the MAX30102 datasheet.
 */
static void algorithm_update(void) {
	if (!s_buf_full) {
		ESP_LOGI(TAG, "Filling buffer... (%d/%d samples)", s_buf_idx, HR_BUFFER_SAMPLES);
		return; // need a full buffer first
	}

	// ── 1. compute DC means ──────────────────────────────────────────────────
	int64_t sum_ir = 0, sum_red = 0;
	for (int i = 0; i < HR_BUFFER_SAMPLES; i++) {
		sum_ir += s_ir_buf[i];
		sum_red += s_red_buf[i];
	}
	int32_t dc_ir = (int32_t)(sum_ir / HR_BUFFER_SAMPLES);
	int32_t dc_red = (int32_t)(sum_red / HR_BUFFER_SAMPLES);

	if (dc_ir < 50000 || dc_red < 50000) {
		ESP_LOGW(TAG, "No finger or low signal (DC_IR: %ld, DC_RED: %ld)", (long)dc_ir,
			 (long)dc_red);
		s_hr_valid = false;
		s_spo2_valid = false;
		return;
	}

	// ── 2. AC peak-to-peak for SpO2 ─────────────────────────────────────────
	int32_t ir_min = INT32_MAX, ir_max = INT32_MIN;
	int32_t red_min = INT32_MAX, red_max = INT32_MIN;
	int64_t sq_ir = 0, sq_red = 0;

	for (int i = 0; i < HR_BUFFER_SAMPLES; i++) {
		int32_t ac_ir = s_ir_buf[i] - dc_ir;
		int32_t ac_red = s_red_buf[i] - dc_red;
		if (ac_ir < ir_min)
			ir_min = ac_ir;
		if (ac_ir > ir_max)
			ir_max = ac_ir;
		if (ac_red < red_min)
			red_min = ac_red;
		if (ac_red > red_max)
			red_max = ac_red;
		sq_ir += (int64_t)ac_ir * ac_ir;
		sq_red += (int64_t)ac_red * ac_red;
	}

	float rms_ir = sqrtf((float)sq_ir / HR_BUFFER_SAMPLES);
	float rms_red = sqrtf((float)sq_red / HR_BUFFER_SAMPLES);

	if (rms_ir > 0 && dc_ir > 0) {
		float R = (rms_red / (float)dc_red) / (rms_ir / (float)dc_ir);
		// Empirical: from MAX30102 app note (Maxim AN6409)
		s_spo2_pct = -45.060f * R * R + 30.354f * R + 94.845f;
		s_spo2_pct = (s_spo2_pct > 100.0f)  ? 100.0f
			     : (s_spo2_pct < 70.0f) ? 0.0f
						    : s_spo2_pct;
		s_spo2_valid = (s_spo2_pct > 70.0f);
	}

	// ── 3. HR via zero-crossing on IR AC ────────────────────────────────────
	int32_t pp = ir_max - ir_min;
	int32_t thresh = ir_min + pp * AC_THRESHOLD_PCT / 100;

	// Ordered traversal of the circular buffer from oldest to newest
	static uint32_t s_crossing_ms[BPM_HISTORY];
	static uint8_t s_cross_idx = 0;
	static uint8_t s_cross_count = 0;
	static bool s_prev_above = false;

	// We iterate sample-by-sample using a wall-clock approximation.
	// Each sample represents (1000 / EFFECTIVE_SPS) ms.
	uint32_t sample_ms = 1000 / EFFECTIVE_SPS;
	uint32_t now_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;
	// Oldest sample was HR_BUFFER_SAMPLES samples ago
	uint32_t oldest_ms = now_ms - (uint32_t)(HR_BUFFER_SAMPLES * sample_ms);

	s_cross_count = 0; // reset for a fresh scan of the whole buffer
	s_cross_idx = 0;

	for (int i = 0; i < HR_BUFFER_SAMPLES; i++) {
		// Map ring-buffer index to chronological order
		int idx = (s_buf_idx + i) % HR_BUFFER_SAMPLES;
		int32_t ac = s_ir_buf[idx] - dc_ir;
		uint32_t t = oldest_ms + (uint32_t)(i * sample_ms);

		bool above = (ac > thresh);
		if (above && !s_prev_above) {
			// Rising edge = start of a new beat
			if (s_cross_count > 0) {
				uint32_t interval =
				    t -
				    s_crossing_ms[(s_cross_idx - 1 + BPM_HISTORY) % BPM_HISTORY];
				if (interval >= MIN_INTERVAL_MS && interval <= MAX_INTERVAL_MS) {
					s_crossing_ms[s_cross_idx % BPM_HISTORY] = t;
					s_cross_idx++;
					s_cross_count++;
				}
			} else {
				s_crossing_ms[s_cross_idx % BPM_HISTORY] = t;
				s_cross_idx++;
				s_cross_count++;
			}
		}
		s_prev_above = above;
	}

	if (s_cross_count >= 2) {
		// Average BPM from all consecutive intervals in our crossing list
		float bpm_sum = 0;
		int valid = 0;
		int n = (s_cross_count < BPM_HISTORY) ? s_cross_count : BPM_HISTORY;
		for (int i = 1; i < n; i++) {
			uint32_t iv = s_crossing_ms[i] - s_crossing_ms[i - 1];
			if (iv >= MIN_INTERVAL_MS && iv <= MAX_INTERVAL_MS) {
				bpm_sum += 60000.0f / (float)iv;
				valid++;
			}
		}
		if (valid > 0) {
			s_hr_bpm = bpm_sum / (float)valid;
			s_hr_valid = true;
		}
	}
}

// ─── Sensor init ─────────────────────────────────────────────────────────────

esp_err_t max30102_init(i2c_master_bus_handle_t bus_handle) {
	if (bus_handle == NULL) {
		ESP_LOGE(TAG, "Invalid I2C bus handle passed.");
		return ESP_ERR_INVALID_ARG;
	}

	// Give the sensor plenty of time to stabilize its hardware rails on boot
	vTaskDelay(pdMS_TO_TICKS(100));

	i2c_device_config_t dev_cfg = {
	    .dev_addr_length = I2C_ADDR_BIT_LEN_7,
	    .device_address = MAX30102_I2C_ADDR,
	    .scl_speed_hz = MAX30102_I2C_FREQ,
	};

	esp_err_t ret = i2c_master_bus_add_device(bus_handle, &dev_cfg, &s_i2c_dev_handle);
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "Failed to add MAX30102 to shared bus (%s)", esp_err_to_name(ret));
		return ret;
	}

	// ── Verify part ID ───────────────────────────────────────────────────────
	uint8_t part_id = 0;
	ret = i2c_read_reg(MAX30102_REG_PART_ID, &part_id);
	if (ret != ESP_OK || part_id != 0x15) {
		ESP_LOGE(TAG, "Unexpected part ID 0x%02X (expected 0x15)", part_id);
		return ESP_ERR_NOT_FOUND;
	}
	ESP_LOGI(TAG, "MAX30102 found (part ID 0x15)");

	// ── Safe Software Reset Sequence ─────────────────────────────────────────
	ret = i2c_write_reg(MAX30102_REG_MODE_CFG, 0x40); // Trigger Reset
	if (ret != ESP_OK) {
		ESP_LOGE(TAG, "Failed to send software reset command");
		return ret;
	}

	// The MAX30102 requires a longer delay to clean its internal registers
	vTaskDelay(pdMS_TO_TICKS(50));

	uint8_t mode = 0;
	for (int i = 0; i < 20; i++) {
		ret = i2c_read_reg(MAX30102_REG_MODE_CFG, &mode);
		if (ret == ESP_OK && !(mode & 0x40)) {
			break; // Reset bit cleared successfully
		}
		vTaskDelay(pdMS_TO_TICKS(10));
	}

	// ── Write Configuration with Strict Error Checking ───────────────────────
	if (i2c_write_reg(MAX30102_REG_FIFO_CFG, 0x4F) != ESP_OK)
		goto write_fail;
	if (i2c_write_reg(MAX30102_REG_SPO2_CFG, 0x2D) != ESP_OK)
		goto write_fail; // 25sps
	if (i2c_write_reg(MAX30102_REG_LED1_PA, 0x3A) != ESP_OK)
		goto write_fail; // Red LED current
	if (i2c_write_reg(MAX30102_REG_LED2_PA, 0x24) != ESP_OK)
		goto write_fail; // IR LED current
	if (i2c_write_reg(MAX30102_REG_INTR_EN1, 0x80) != ESP_OK)
		goto write_fail;

	// Clear FIFO pointers explicitly
	if (i2c_write_reg(MAX30102_REG_FIFO_WR, 0x00) != ESP_OK)
		goto write_fail;
	if (i2c_write_reg(MAX30102_REG_FIFO_OVF, 0x00) != ESP_OK)
		goto write_fail;
	if (i2c_write_reg(MAX30102_REG_FIFO_RD, 0x00) != ESP_OK)
		goto write_fail;

	// Enable SpO2 Mode (0x03) last to wake up the internal sampling engine
	if (i2c_write_reg(MAX30102_REG_MODE_CFG, 0x03) != ESP_OK)
		goto write_fail;

	// ── Final Verification Read ──────────────────────────────────────────────
	uint8_t verify_mode = 0;
	i2c_read_reg(MAX30102_REG_MODE_CFG, &verify_mode);
	ESP_LOGI(TAG, "Hardware Mode verification register reads: 0x%02X", verify_mode);

	ESP_LOGI(TAG, "MAX30102 successfully configured and active");
	return ESP_OK;

write_fail:
	ESP_LOGE(TAG, "Configuration write dropped due to I2C bus collision!");
	return ESP_FAIL;
}

// ─── Background task ─────────────────────────────────────────────────────────

static void max30102_task(void *arg) {
	ESP_LOGI(TAG, "Sensor task started");

	// 40 ms tick → roughly matches 25 effective sps
	const TickType_t period = pdMS_TO_TICKS(40);
	TickType_t last_wake = xTaskGetTickCount();

	while (s_task_run) {
		vTaskDelayUntil(&last_wake, period);

		uint8_t avail = fifo_available();
		for (uint8_t i = 0; i < avail && s_task_run; i++) {
			uint32_t raw_red = 0, raw_ir = 0;
			if (fifo_read_sample(&raw_red, &raw_ir) != ESP_OK)
				continue;

			// Push into ring buffer
			s_ir_buf[s_buf_idx] = (int32_t)raw_ir;
			s_red_buf[s_buf_idx] = (int32_t)raw_red;
			s_buf_idx = (s_buf_idx + 1) % HR_BUFFER_SAMPLES;
			if (s_buf_idx == 0)
				s_buf_full = true;
		}

		// Recompute every ~2 seconds (50 samples at 25 sps)
		static uint16_t s_compute_ctr = 0;
		if (++s_compute_ctr >= 50) {
			s_compute_ctr = 0;
			algorithm_update();

			if (s_hr_valid || s_spo2_valid) {
				ESP_LOGI(TAG, "HR: %.1f BPM  SpO2: %.1f%%  (valid hr=%d spo2=%d)",
					 s_hr_bpm, s_spo2_pct, s_hr_valid, s_spo2_valid);
			}

			// Forward to phone only when BLE is authenticated
			ble_secure_send_hr(s_hr_bpm, s_spo2_pct, s_hr_valid);
		}
	}

	ESP_LOGI(TAG, "Sensor task stopping");
	s_task_handle = NULL;
	vTaskDelete(NULL);
}

void max30102_start_task(void) {
	if (s_task_handle)
		return;
	s_task_run = true;
	xTaskCreate(max30102_task, "max30102", 4096, NULL, 4, &s_task_handle);
}

void max30102_stop_task(void) {
	s_task_run = false;
	// task deletes itself; give it time
	vTaskDelay(pdMS_TO_TICKS(200));
}

esp_err_t max30102_read_latest(max30102_data_t *out) {
	if (!out)
		return ESP_ERR_INVALID_ARG;
	algorithm_update();
	out->heart_rate_bpm = s_hr_bpm;
	out->spo2_pct = s_spo2_pct;
	out->hr_valid = s_hr_valid;
	out->spo2_valid = s_spo2_valid;
	return ESP_OK;
}
