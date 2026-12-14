#include <Arduino.h>

const int LIDAR_5V_CTRL_PIN = 25;  // HIGH = sensor ON, LOW = sensor OFF
const int TFMINI_RX_PIN = 17;      // ESP32 RX2 <- TFmini Plus TX (green)
const int TFMINI_TX_PIN = 16;      // ESP32 TX2 -> TFmini Plus RX (white)

const uint32_t TFMINI_BAUD = 115200;
const uint16_t MIN_STRENGTH = 100;
const uint16_t SATURATED_STRENGTH = 65535;
const uint32_t POWER_SETTLE_MS = 100;
const uint32_t FRAME_TIMEOUT_MS = 150;
const uint32_t LOOP_DELAY_MS = 2000;

HardwareSerial tfSerial(2);

struct TfminiReading {
    uint16_t distance_cm;
    uint16_t strength;
    bool valid;
};

void setLidarPower(bool enabled) {
    digitalWrite(LIDAR_5V_CTRL_PIN, enabled ? HIGH : LOW);
    if (enabled) {
        delay(POWER_SETTLE_MS);
        while (tfSerial.available() > 0) {
            tfSerial.read();  // Discard stale bytes from previous power cycle
        }
    }
}

TfminiReading readTfminiFrame() {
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

        return {distance_cm, strength, true};
    }

    return {0, last_strength, false};
}

void setup() {
    Serial.begin(115200);
    delay(500);

    pinMode(LIDAR_5V_CTRL_PIN, OUTPUT);
    digitalWrite(LIDAR_5V_CTRL_PIN, LOW);

    tfSerial.begin(TFMINI_BAUD, SERIAL_8N1, TFMINI_RX_PIN, TFMINI_TX_PIN);
    Serial.println("TFmini Plus power-gate test starting...");
}

void loop() {
    setLidarPower(true);
    TfminiReading r = readTfminiFrame();
    setLidarPower(false);

    if (r.valid) {
        Serial.printf("OK | distance=%u cm | strength=%u\n", r.distance_cm, r.strength);
    } else {
        Serial.printf("NO VALID FRAME | last_strength=%u\n", r.strength);
    }

    delay(LOOP_DELAY_MS);
}