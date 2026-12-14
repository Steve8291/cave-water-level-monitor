#include <Arduino.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Bounce2.h>
#include "driver/rtc_io.h"
#include "esp_sleep.h"

const int TFMINI_RX_PIN = 16;                  // ESP32 RX <- TFmini Plus TX (green)
const int TFMINI_TX_PIN = 17;                  // ESP32 TX -> TFmini Plus RX (white)
const gpio_num_t LIDAR_5V_CTRL_PIN = GPIO_NUM_25;  // Controls 5V high-side switch
const gpio_num_t MODE_BUTTON_PIN = GPIO_NUM_33;    // RTC GPIO button to GND (supports wake)
const int BUILTIN_LED_PIN = LED_BUILTIN;           // Usually GPIO 2 on ESP32 boards

const uint32_t TFMINI_BAUD = 115200;
const uint16_t MIN_STRENGTH = 100;
const uint16_t SATURATED_STRENGTH = 65535;
const uint32_t POWER_SETTLE_MS = 400;
const uint32_t FRAME_TIMEOUT_MS = 500;
const uint32_t ALIGN_POLL_MS = 200;
const int SAMPLE_COUNT = 5;  // Keep odd for a single middle value

const uint64_t SLEEP_DURATION_US = 60ULL * 1000000ULL;
const char* DATUM_CONFIG_PATH = "/datum_config.json";

// Active-high control pin assumption (invert if your 5V high-side switch is active-low)
const uint8_t LIDAR_5V_ON = HIGH;
const uint8_t LIDAR_5V_OFF = LOW;

// Fallback datum height in cm if no saved value exists yet
const int32_t DEFAULT_DATUM_HEIGHT_CM = 300;

HardwareSerial tfSerial(2);
Bounce2::Button radioButton = Bounce2::Button();
AsyncWebServer server(80);

RTC_DATA_ATTR bool wifi_enabled = false;
RTC_DATA_ATTR bool datum_loaded_rtc = false;
RTC_DATA_ATTR int32_t datum_height_cm = DEFAULT_DATUM_HEIGHT_CM;

uint32_t last_align_poll_ms = 0;

struct WaterSensorReading {
    uint16_t distance_cm;
    uint16_t strength;
    int32_t water_depth_cm;
    bool valid;
};

int32_t calculateWaterDepthCm(uint16_t distance_cm) {
    return datum_height_cm - static_cast<int32_t>(distance_cm);
}

void saveDatumHeightToFS(int32_t value_cm) {
    if (!LittleFS.begin(true)) {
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
    if (datum_loaded_rtc) {
        return;
    }
    datum_loaded_rtc = true;

    if (!LittleFS.begin(true) || !LittleFS.exists(DATUM_CONFIG_PATH)) {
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

void setLidar5VRail(bool powered) {
    gpio_hold_dis(LIDAR_5V_CTRL_PIN);
    rtc_gpio_init(LIDAR_5V_CTRL_PIN);
    rtc_gpio_set_direction(LIDAR_5V_CTRL_PIN, RTC_GPIO_MODE_OUTPUT_ONLY);
    rtc_gpio_set_level(LIDAR_5V_CTRL_PIN, powered ? LIDAR_5V_ON : LIDAR_5V_OFF);

    if (!powered) {
        gpio_hold_en(LIDAR_5V_CTRL_PIN);
    }
}

void applyRadioAndLedState() {
    if (wifi_enabled) {
        digitalWrite(BUILTIN_LED_PIN, HIGH);
        WiFi.mode(WIFI_AP);
        // WiFi.softAP("CaveWater-AP", "change-me");
        // Configure and start AsyncWebServer routes here
    } else {
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
#if defined(CONFIG_BT_ENABLED)
        btStop();
#endif
        digitalWrite(BUILTIN_LED_PIN, LOW);
    }
}

// Reads a 9-byte UART packet from the TFmini Plus within FRAME_TIMEOUT_MS.
// Keeps looking if a frame has a bad checksum or weak/saturated signal,
// while preserving the latest decoded strength for alignment feedback.
WaterSensorReading readTFmini() {
    uint8_t frame[9];
    uint32_t start_ms = millis();
    uint16_t last_strength = 0;

    while (millis() - start_ms < FRAME_TIMEOUT_MS) {
        if (tfSerial.available() < 9) {
            yield();
            continue;
        }

        // Align to two-byte 0x59 0x59 header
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
            continue;  // Bad checksum; keep looking within timeout window
        }

        uint16_t distance_cm = frame[2] | (static_cast<uint16_t>(frame[3]) << 8);
        uint16_t strength = frame[4] | (static_cast<uint16_t>(frame[5]) << 8);
        last_strength = strength;

        if (distance_cm == 0 || strength < MIN_STRENGTH || strength == SATURATED_STRENGTH) {
            continue;  // Unreliable return; try another frame before timing out
        }

        return {
            distance_cm,
            strength,
            calculateWaterDepthCm(distance_cm),
            true
        };
    }

    return {0, last_strength, 0, false};
}

// Simple bubble sort on a plain array; returns the middle element.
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

// Collects a short burst of valid readings and returns a median WaterSensorReading.
WaterSensorReading readMedianReading() {
    while (tfSerial.available() > 0) {
        tfSerial.read();  // Flush stale bytes from serial buffer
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
        return {0, latest_strength, 0, false};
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

bool setDatumHeightCm(uint16_t initial_water_depth_cm) {
    WaterSensorReading r = readMedianReading();
    if (!r.valid) {
        return false;
    }

    datum_height_cm = static_cast<int32_t>(r.distance_cm) +
                      static_cast<int32_t>(initial_water_depth_cm);
    saveDatumHeightToFS(datum_height_cm);
    return true;
}

void sendReadingJson(Stream& out, const WaterSensorReading& r) {
    JsonDocument doc;
    doc["wifi_enabled"] = wifi_enabled;
    doc["datum_height_cm"] = datum_height_cm;
    doc["distance_cm"] = r.distance_cm;
    doc["strength"] = r.strength;
    doc["water_depth_cm"] = r.valid ? r.water_depth_cm : 0;
    doc["valid"] = r.valid;

    serializeJson(doc, out);
    out.println();
}

void enterCaveDeepSleep() {
    setLidar5VRail(false);
    digitalWrite(BUILTIN_LED_PIN, LOW);

    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
#if defined(CONFIG_BT_ENABLED)
    btStop();
#endif

    tfSerial.end();
    pinMode(TFMINI_TX_PIN, INPUT);

    esp_sleep_enable_timer_wakeup(SLEEP_DURATION_US);
    esp_sleep_enable_ext0_wakeup(MODE_BUTTON_PIN, 0);

    Serial.flush();
    esp_deep_sleep_start();
}

void setup() {
    Serial.begin(115200);

    pinMode(BUILTIN_LED_PIN, OUTPUT);
    rtc_gpio_deinit(MODE_BUTTON_PIN);
    radioButton.attach(MODE_BUTTON_PIN, INPUT_PULLUP);
    radioButton.interval(25);
    radioButton.setPressedState(LOW);

    loadDatumHeightOnce();

    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
        wifi_enabled = !wifi_enabled;
    }

    applyRadioAndLedState();

    // Power up TFmini Plus 5V rail, let it settle, and start UART
    setLidar5VRail(true);
    delay(POWER_SETTLE_MS);
    tfSerial.begin(TFMINI_BAUD, SERIAL_8N1, TFMINI_RX_PIN, TFMINI_TX_PIN);

    // Take a burst reading right away
    WaterSensorReading reading = readMedianReading();
    sendReadingJson(Serial, reading);

    // If Wi-Fi mode is OFF, cut 5V power and sleep to conserve battery
    if (!wifi_enabled) {
        enterCaveDeepSleep();
    }
}

void loop() {
    // Only reached while wifi_enabled is true so you can connect and align
    radioButton.update();
    if (radioButton.pressed()) {
        wifi_enabled = !wifi_enabled;
        applyRadioAndLedState();
        if (!wifi_enabled) {
            enterCaveDeepSleep();
        }
    }

    uint32_t now_ms = millis();
    if (now_ms - last_align_poll_ms >= ALIGN_POLL_MS) {
        last_align_poll_ms = now_ms;
        WaterSensorReading live = readTFmini();
        sendReadingJson(Serial, live);
    }
}