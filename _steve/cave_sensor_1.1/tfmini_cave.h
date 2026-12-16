#pragma once

#include <Arduino.h>
#include <ArduinoJson.h>
#include "driver/rtc_io.h"
#include "esp_sleep.h"

constexpr uint32_t BUTTON_DEBOUNCE_MS = 25;

struct WaterSensorReading {
    uint16_t distance_cm;
    uint16_t strength;
    float water_depth_cm;
    bool valid;
};

extern const int TFMINI_RX_PIN;
extern const int TFMINI_TX_PIN;
extern const gpio_num_t LIDAR_5V_CTRL_PIN;
extern const gpio_num_t MODE_BUTTON_PIN;
extern const int BUILTIN_LED_PIN;
extern const uint32_t ALIGN_POLL_MS;
extern const uint64_t SLEEP_DURATION_US;

extern bool wifi_enabled;
extern int32_t datum_height_cm;
extern uint32_t base_epoch_s;

void initTfminiPowerAndUart();
void deinitTfminiPowerAndUart();
void setLidar5VRail(bool powered);

void initCaveStorage();
void setEpochTime(uint32_t current_epoch_s);
uint32_t getCurrentTimestampSec();

float calculateWaterDepthCm(uint16_t distance_cm);
WaterSensorReading readTFmini();
uint16_t bubbleSortMedian(uint16_t values[], int count);
WaterSensorReading readMedianReading();
bool setDatumHeightCm(float initial_water_depth_cm);

bool appendDepthLogEntry(uint32_t ts, float water_depth_cm);
void buildHistoryJson(JsonDocument& doc, size_t max_entries = 200);
void buildLiveReadingJson(JsonDocument& doc, const WaterSensorReading& r);
void sendReadingJson(Stream& out, const WaterSensorReading& r);

void enterCaveDeepSleep();