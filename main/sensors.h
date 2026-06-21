#pragma once

#include "esp_err.h"
#include "qmi8658.h"
#include "pcf85063a.h"

// Shared device handles — declared here, defined once in app_main.c
extern qmi8658_dev_t imu_dev;
extern pcf85063a_dev_t rtc_dev;

// Shared sensor state, used across tasks
extern volatile uint32_t step_count;

#define STEP_THRESHOLD  (ONE_G * 1.3f)   // tune this once you see real accel magnitude readings

void imu_task(void *arg);
void rtc_task(void *arg);
void power_task(void *arg);
