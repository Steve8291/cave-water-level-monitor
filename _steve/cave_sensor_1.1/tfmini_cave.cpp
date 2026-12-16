#include "tfmini_cave.h"
#include <LittleFS.h>
#include <WiFi.h>
#include <math.h>
#include <vector>

const int TFMINI_RX_PIN = 17;                      // ESP32 RX <- TFmini Plus TX (green)
const int TFMINI_TX_PIN = 16;                      // ESP32 TX -> TFmini Plus RX (white)
const gpio_num_t LIDAR_5V_CTRL_PIN = GPIO_NUM_25;  // Controls 5V high-side switch
const gpio_num_t MODE_BUTTON_PIN = GPIO_NUM_33;    // RTC GPIO button to GND (supports wake)
const int BUILTIN_LED_PIN = LED_BUILTIN;

const uint32_t ALIGN_POLL_MS = 200;
const uint64_t SLEEP_DURATION_US = 60ULL * 1000000ULL;

// Persists across deep sleep cycles
RTC_DATA_ATTR bool wifi_enabled = false;
RTC_DATA_ATTR int32_t datum_height_cm = 300;
RTC_DATA_ATTR uint32_t base_epoch_s = 0;

namespace {
constexpr uint32_t TFMINI_BAUD = 115200;
constexpr uint16_t MIN_STRENGTH = 100;
constexpr uint16_t SATURATED_STRENGTH = 65535;
const uint32_t POWER_SETTLE_MS = 400;
const uint32_t FRAME_TIMEOUT_MS = 500;
constexpr int SAMPLE_COUNT = 5;  // Keep odd for a single middle value

constexpr uint8_t LIDAR_5V_ON = HIGH;
constexpr uint8_t LIDAR_5V_OFF = LOW;
constexpr int32_t DEFAULT_DATUM_HEIGHT_CM = 300;
constexpr size_t MAX_STORED_RECORDS = 500;

constexpr const char* DEVICE_ID = "cave-01";
constexpr const char* DATUM_CONFIG_PATH = "/datum_config.json";
constexpr const char* DEPTH_LOG_PATH = "/history.jsonl";

RTC_DATA_ATTR bool rtc_datum_loaded = false;
RTC_DATA_ATTR uint32_t rtc_last_sync_millis = 0;
RTC_DATA_ATTR uint32_t rtc_last_sleep_update_millis = 0;

HardwareSerial tfSerial(2);
bool fs_ready = false;

uint32_t elapsedSecondsSince(uint32_t since_ms) {
    return (millis() - since_ms) / 1000UL;
}

void saveDatumHeightToFS(int32_t value_cm) {
    if (!fs_ready || value_cm < 0) {
        return;
    }
    File file = LittleFS.open(DATUM_CONFIG_PATH, FILE_WRITE);
    if (!file) {
        return;
    }
    JsonDocument doc;
    doc["datum_height_cm"] = value_cm;
    serializeJson(doc, file);
    file.close();
}

void loadDatumHeightOnce() {
    if (rtc_datum_loaded) {
        return;
    }
    rtc_datum_loaded = true;

    if (!fs_ready || !LittleFS.exists(DATUM_CONFIG_PATH)) {
        datum_height_cm = DEFAULT_DATUM_HEIGHT_CM;
        return;
    }

    File file = LittleFS.open(DATUM_CONFIG_PATH, FILE_READ);
    if (!file) {
        datum_height_cm = DEFAULT_DATUM_HEIGHT_CM;
        return;
    }

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, file);
    file.close();

    if (!err && doc["datum_height_cm"].is<int32_t>()) {
        datum_height_cm = doc["datum_height_cm"].as<int32_t>();
    } else {
        datum_height_cm = DEFAULT_DATUM_HEIGHT_CM;
    }
}

void trimLogIfNeeded(size_t max_records) {
    if (!fs_ready || !LittleFS.exists(DEPTH_LOG_PATH)) {
        return;
    }

    File in = LittleFS.open(DEPTH_LOG_PATH, FILE_READ);
    if (!in) {
        return;
    }

    std::vector<String> lines;
    while (in.available()) {
        String line = in.readStringUntil('\n');
        line.trim();
        if (line.length() > 0) {
            lines.push_back(line);
        }
    }
    in.close();

    if (lines.size() <= max_records) {
        return;
    }

    File out = LittleFS.open(DEPTH_LOG_PATH, FILE_WRITE);
    if (!out) {
        return;
    }
    size_t start_idx = lines.size() - max_records;
    for (size_t i = start_idx; i < lines.size(); i++) {
        out.println(lines[i]);
    }
    out.close();
}
}  // namespace

void initCaveStorage() {
    if (!fs_ready) {
        fs_ready = LittleFS.begin(true);
    }
    loadDatumHeightOnce();
}

void setEpochTime(uint32_t current_epoch_s) {
    base_epoch_s = current_epoch_s;
    rtc_last_sync_millis = millis();
    rtc_last_sleep_update_millis = rtc_last_sync_millis;
}

uint32_t getCurrentTimestampSec() {
    if (base_epoch_s > 0) {
        uint32_t anchor_ms = (rtc_last_sleep_update_millis > 0)
                                 ? rtc_last_sleep_update_millis
                                 : rtc_last_sync_millis;
        return base_epoch_s + elapsedSecondsSince(anchor_ms);
    }
    return 0;
}

void setLidar5VRail(bool powered) {
    gpio_deep_sleep_hold_dis();
    gpio_hold_dis(LIDAR_5V_CTRL_PIN);
    rtc_gpio_init(LIDAR_5V_CTRL_PIN);
    rtc_gpio_set_direction(LIDAR_5V_CTRL_PIN, RTC_GPIO_MODE_OUTPUT_ONLY);
    rtc_gpio_set_level(LIDAR_5V_CTRL_PIN, powered ? LIDAR_5V_ON : LIDAR_5V_OFF);

    if (!powered) {
        gpio_hold_en(LIDAR_5V_CTRL_PIN);
        gpio_deep_sleep_hold_en();
    }
}

void initTfminiPowerAndUart() {
    setLidar5VRail(true);
    delay(POWER_SETTLE_MS);
    tfSerial.begin(TFMINI_BAUD, SERIAL_8N1, TFMINI_RX_PIN, TFMINI_TX_PIN);
    while (tfSerial.available() > 0) {
        tfSerial.read();
    }
}

void deinitTfminiPowerAndUart() {
    tfSerial.end();
    pinMode(TFMINI_TX_PIN, INPUT);
    setLidar5VRail(false);
}

float calculateWaterDepthCm(uint16_t distance_cm) {
    return static_cast<float>(datum_height_cm) - static_cast<float>(distance_cm);
}

WaterSensorReading readTFmini() {
    uint8_t frame[9];
    uint32_t start_ms = millis();
    uint16_t last_strength = 0;

    while (millis() - start_ms < FRAME_TIMEOUT_MS) {
        if (tfSerial.available() < 9) {
            yield();
            continue;
        }

        if (tfSerial.peek() != 0x59) {
            tfSerial.read();
            yield();
            continue;
        }

        if (tfSerial.readBytes(frame, 9) != 9) {
            continue;
        }

        if (frame[0] != 0x59 || frame[1] != 0x59) {
            continue;
        }

        uint8_t sum = 0;
        for (int i = 0; i < 8; i++) {
            sum += frame[i];
        }
        if (sum != frame[8]) {
            continue;
        }

        uint16_t distance_cm = frame[2] | (static_cast<uint16_t>(frame[3]) << 8);
        uint16_t strength = frame[4] | (static_cast<uint16_t>(frame[5]) << 8);
        last_strength = strength;

        if (distance_cm == 0 || strength < MIN_STRENGTH || strength == SATURATED_STRENGTH) {
            continue;
        }

        return {
            distance_cm,
            strength,
            calculateWaterDepthCm(distance_cm),
            true
        };
    }

    return {0, last_strength, 0.0f, false};
}

uint16_t bubbleSortMedian(uint16_t values[], int count) {
    for (int i = 0; i < count; i++) {
        bool swapped = false;
        for (int j = 0; j + 1 < count - i; j++) {
            if (values[j] > values[j + 1]) {
                uint16_t temp = values[j];
                values[j] = values[j + 1];
                values[j + 1] = temp;
                swapped = true;
            }
        }
        if (!swapped) {
            break;
        }
    }

    return values[count / 2];
}

WaterSensorReading readMedianReading() {
    while (tfSerial.available() > 0) {
        tfSerial.read();
    }

    uint16_t distances[SAMPLE_COUNT];
    uint16_t strengths[SAMPLE_COUNT];
    int valid_count = 0;
    uint16_t latest_strength = 0;

    for (int i = 0; i < SAMPLE_COUNT; i++) {
        WaterSensorReading r = readTFmini();
        latest_strength = r.strength;

        if (r.valid) {
            distances[valid_count] = r.distance_cm;
            strengths[valid_count] = r.strength;
            valid_count++;
        }

        if (i + 1 < SAMPLE_COUNT) {
            delay(20);
        }
    }

    if (valid_count == 0) {
        return {0, latest_strength, 0.0f, false};
    }

    uint16_t med_distance = bubbleSortMedian(distances, valid_count);
    uint16_t med_strength = bubbleSortMedian(strengths, valid_count);

    return {
        med_distance,
        med_strength,
        calculateWaterDepthCm(med_distance),
        true
    };
}

bool setDatumHeightCm(float initial_water_depth_cm) {
    WaterSensorReading r = readMedianReading();
    if (!r.valid) {
        return false;
    }

    datum_height_cm = static_cast<int32_t>(
        lroundf(static_cast<float>(r.distance_cm) + initial_water_depth_cm)
    );
    saveDatumHeightToFS(datum_height_cm);
    return true;
}

bool appendDepthLogEntry(uint32_t ts, float water_depth_cm) {
    if (!fs_ready) {
        return false;
    }

    File out = LittleFS.open(DEPTH_LOG_PATH, FILE_APPEND);
    if (!out) {
        return false;
    }

    JsonDocument entry;
    entry["ts"] = ts;
    entry["w"] = roundf(water_depth_cm * 10.0f) / 10.0f;

    serializeJson(entry, out);
    out.println();
    out.close();

    // Trim oldest entries only once the log exceeds MAX_STORED_RECORDS
    trimLogIfNeeded(MAX_STORED_RECORDS);
    return true;
}

void buildHistoryJson(JsonDocument& doc, size_t max_entries) {
    doc.clear();
    doc["id"] = DEVICE_ID;
    JsonArray out_arr = doc["data"].to<JsonArray>();

    if (!fs_ready || !LittleFS.exists(DEPTH_LOG_PATH) || max_entries == 0) {
        return;
    }

    File file = LittleFS.open(DEPTH_LOG_PATH, FILE_READ);
    if (!file) {
        return;
    }

    std::vector<String> recent_lines;
    recent_lines.reserve(max_entries);

    while (file.available()) {
        String line = file.readStringUntil('\n');
        line.trim();
        if (line.length() == 0) {
            continue;
        }
        if (recent_lines.size() == max_entries) {
            recent_lines.erase(recent_lines.begin());
        }
        recent_lines.push_back(line);
    }
    file.close();

    for (const String& line : recent_lines) {
        JsonDocument item;
        if (deserializeJson(item, line) == DeserializationError::Ok) {
            JsonObject copy = out_arr.add<JsonObject>();
            copy["ts"] = item["ts"];
            copy["w"] = item["w"];
        }
    }
}

void buildLiveReadingJson(JsonDocument& doc, const WaterSensorReading& r) {
    doc.clear();
    doc["id"] = DEVICE_ID;
    doc["wifi_enabled"] = wifi_enabled;
    doc["datum_height_cm"] = datum_height_cm;
    doc["ts"] = getCurrentTimestampSec();
    doc["distance_cm"] = r.distance_cm;
    doc["strength"] = r.strength;
    doc["w"] = r.valid ? (roundf(r.water_depth_cm * 10.0f) / 10.0f) : 0.0f;
    doc["valid"] = r.valid;
}

void sendReadingJson(Stream& out, const WaterSensorReading& r) {
    JsonDocument doc;
    buildLiveReadingJson(doc, r);
    serializeJson(doc, out);
    out.println();
}

void enterCaveDeepSleep() {
    digitalWrite(BUILTIN_LED_PIN, LOW);
    WiFi.mode(WIFI_OFF);
#if defined(CONFIG_BT_ENABLED)
    btStop();
#endif

    deinitTfminiPowerAndUart();

    // EXT0 wakes on a low level, so wait until the button is stably released.
    uint32_t released_since_ms = millis();
    while (millis() - released_since_ms < BUTTON_DEBOUNCE_MS) {
        if (digitalRead(MODE_BUTTON_PIN) == LOW) {
            released_since_ms = millis();
        }
        delay(1);
    }

    if (base_epoch_s > 0) {
        uint32_t anchor_ms = (rtc_last_sleep_update_millis > 0)
                                 ? rtc_last_sleep_update_millis
                                 : rtc_last_sync_millis;
        uint32_t awake_delta_s = elapsedSecondsSince(anchor_ms);
        uint32_t sleep_delta_s = static_cast<uint32_t>(SLEEP_DURATION_US / 1000000ULL);
        base_epoch_s += awake_delta_s + sleep_delta_s;
        rtc_last_sleep_update_millis = 0;
        rtc_last_sync_millis = 0;
    }

    esp_sleep_enable_timer_wakeup(SLEEP_DURATION_US);
    esp_sleep_enable_ext0_wakeup(MODE_BUTTON_PIN, 0);

    Serial.flush();
    esp_deep_sleep_start();
}