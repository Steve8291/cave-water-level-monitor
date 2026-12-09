#include <Arduino.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h> 
#include <LittleFS.h>
#include <Bounce2.h>


const int TFMINI_RX_PIN = 16;  // Connects to TFmini Plus TX (green)
const int TFMINI_TX_PIN = 17;  // Connects to TFmini Plus RX (white)

const uint32_t TFMINI_BAUD = 115200;
const uint16_t MIN_STRENGTH = 100;
const uint16_t SATURATED_STRENGTH = 65535;
const uint32_t FRAME_TIMEOUT_MS = 100;
const int SAMPLE_COUNT = 5;  // Keep odd for a single middle value

// Distance from ceiling/sensor mount down to a reference/datum level in cm.
// water_depth_cm = SENSOR_DATUM_HEIGHT_CM - distance_cm
const int32_t SENSOR_DATUM_HEIGHT_CM = 300;
int32_t datum_height_cm = 0; // Set automatically through GUI.

HardwareSerial tfSerial(2);

struct WaterSensorReading {
    uint16_t distance_cm;
    uint16_t strength;
    int32_t water_depth_cm;
    bool valid;
};

int32_t calculateWaterDepthCm(uint16_t distance_cm) {
    return datum_height_cm - static_cast<int32_t>(distance_cm);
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

void setDatumHeightCm(uint16_t initial_water_depth_cm) {
    WaterSensorReading r = readMedianReading();
    datum_height_cm = r.distance_cm + initial_water_depth_cm;
    // Need to store this datum_height_cm in non-volatile memory (EEPROM or SPIFFS) for future use.
}

void sendReadingJson(Stream& out, const WaterSensorReading& r) {
    JsonDocument doc;
    doc["distance_cm"] = r.distance_cm;
    doc["strength"] = r.strength;
    doc["water_depth_cm"] = r.valid ? r.water_depth_cm : 0;
    doc["valid"] = r.valid;

    serializeJson(doc, out);
    out.println();
}

void setup() {
  Serial.begin(115200);
  tfSerial.begin(TFMINI_BAUD, SERIAL_8N1, TFMINI_RX_PIN, TFMINI_TX_PIN);
}

void loop() {
  // For live mount alignment, you can call readTFmini() directly in a fast loop
  // and pass the struct to sendReadingJson(). For battery-conserving water logging,
  // use readMedianReading() and sleep between bursts.
  WaterSensorReading reading = readMedianReading();
  sendReadingJson(Serial, reading);

  // Replace with ESP32 deep sleep between intervals to conserve battery
  delay(5000);
}