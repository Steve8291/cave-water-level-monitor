#include <Arduino.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <Bounce2.h>
#include "tfmini_cave.h"

bool DEBUG = true;

const char* ssid = "Cave-Monitor";

// Configure an IP address for the Access Point
IPAddress ap_ip(192, 168, 4, 2);
IPAddress gateway(192, 168, 4, 2);
IPAddress subnet(255, 255, 255, 0);

AsyncWebServer server(80);
AsyncWebSocket ws("/ws");
Bounce2::Button radioButton = Bounce2::Button();

uint32_t last_align_poll_ms = 0;
uint32_t last_debug_print_ms = 0;
bool server_started = false;

void broadcastLiveReading(const WaterSensorReading& r) {
    if (!wifi_enabled || ws.count() == 0) {
        return;
    }
    JsonDocument doc;
    buildLiveReadingJson(doc, r);
    String payload;
    serializeJson(doc, payload);
    ws.textAll(payload);
}

void handleWebSocketMessage(void* arg, uint8_t* data, size_t len) {
    AwsFrameInfo* info = static_cast<AwsFrameInfo*>(arg);
    if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) {
        return;
    }

    JsonDocument msg;
    DeserializationError error = deserializeJson(msg, reinterpret_cast<const char*>(data), len);
    if (error) {
        if (DEBUG) {
            Serial.printf("WS JSON parse failed: %s\n", error.c_str());
        }
        return;
    }

    if (DEBUG) {
        Serial.printf("WS Received: %.*s\n", static_cast<int>(len), reinterpret_cast<const char*>(data));
    }

    // Optional time sync from phone browser: {"ts": 1796822500}
    if (msg["ts"].is<uint32_t>()) {
        setEpochTime(msg["ts"].as<uint32_t>());
    }

    // Optional datum calibration from phone UI: {"set_datum_depth_cm": 142.5}
    if (msg["set_datum_depth_cm"].is<float>() || msg["set_datum_depth_cm"].is<int>()) {
        float initial_depth = msg["set_datum_depth_cm"].as<float>();
        bool ok = setDatumHeightCm(initial_depth);
        JsonDocument resp;
        resp["datum_set_ok"] = ok;
        resp["datum_height_cm"] = datum_height_cm;
        String out;
        serializeJson(resp, out);
        ws.textAll(out);
    }

    // Optional history request over WS: {"action": "get_history"}
    if (msg["action"] == "get_history") {
        JsonDocument hist;
        buildHistoryJson(hist, 200);
        String out;
        serializeJson(hist, out);
        ws.textAll(out);
    }
}

void onWsEvent(AsyncWebSocket* srv, AsyncWebSocketClient* client, AwsEventType type,
               void* arg, uint8_t* data, size_t len) {
    (void)srv;
    switch (type) {
        case WS_EVT_CONNECT:
            if (DEBUG) {
                Serial.printf("WS client #%u connected from %s\n",
                              client->id(), client->remoteIP().toString().c_str());
            }
            {
                WaterSensorReading r = readTFmini();
                JsonDocument doc;
                buildLiveReadingJson(doc, r);
                String out;
                serializeJson(doc, out);
                client->text(out);
            }
            break;
        case WS_EVT_DISCONNECT:
            if (DEBUG) {
                Serial.printf("WS client #%u disconnected\n", client->id());
            }
            break;
        case WS_EVT_DATA:
            handleWebSocketMessage(arg, data, len);
            break;
        case WS_EVT_PONG:
        case WS_EVT_ERROR:
            break;
    }
}

void initWebServerAndSocket() {
    if (server_started) {
        return;
    }
    server_started = true;

    ws.onEvent(onWsEvent);
    server.addHandler(&ws);

    server.on("/api/data", HTTP_GET, [](AsyncWebServerRequest* request) {
        JsonDocument doc;
        buildHistoryJson(doc, 200);
        String body;
        serializeJson(doc, body);
        request->send(200, "application/json", body);
    });

    server.on("/api/live", HTTP_GET, [](AsyncWebServerRequest* request) {
        WaterSensorReading r = readTFmini();
        JsonDocument doc;
        buildLiveReadingJson(doc, r);
        String body;
        serializeJson(doc, body);
        request->send(200, "application/json", body);
    });

    // Serve static UI files (index.html, script.js, style.css) from LittleFS
    server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");
    server.begin();
}

void applyRadioAndLedState() {
    if (wifi_enabled) {
        digitalWrite(BUILTIN_LED_PIN, HIGH);
        WiFi.mode(WIFI_AP);
        if (!WiFi.softAPConfig(ap_ip, gateway, subnet) && DEBUG) {
            Serial.println("AP configuration failed");
        }
        WiFi.softAP(ssid);
        initWebServerAndSocket();

        if (DEBUG) {
            Serial.print("AP SSID: ");
            Serial.println(ssid);
            Serial.print("AP IP:   ");
            Serial.println(WiFi.softAPIP());
        }
    } else {
        digitalWrite(BUILTIN_LED_PIN, LOW);
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
#if defined(CONFIG_BT_ENABLED)
        btStop();
#endif
    }
}

void setup() {
    if (DEBUG) {
        Serial.begin(115200);
    }

    pinMode(BUILTIN_LED_PIN, OUTPUT);
    rtc_gpio_deinit(MODE_BUTTON_PIN);
    radioButton.attach(MODE_BUTTON_PIN, INPUT_PULLUP);
    radioButton.interval(25);
    radioButton.setPressedState(LOW);

    initCaveStorage();

    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
        wifi_enabled = !wifi_enabled;
    }

    applyRadioAndLedState();

    // Power up TFmini Plus 5V rail, settle, and start UART
    initTfminiPowerAndUart();

    // Take a burst reading and log valid depth + timestamp to non-volatile LittleFS
    WaterSensorReading reading = readMedianReading();
    if (reading.valid) {
        appendDepthLogEntry(getCurrentTimestampSec(), reading.water_depth_cm);
    }
    sendReadingJson(Serial, reading);

    // Stay awake for phone connection/alignment if Wi-Fi mode is enabled;
    // otherwise cut 5V rail, turn off radios/LED, and enter deep sleep.
    if (!wifi_enabled) {
        enterCaveDeepSleep();
    }
}

void loop() {
    radioButton.update();
    if (radioButton.pressed()) {
        wifi_enabled = !wifi_enabled;
        applyRadioAndLedState();
        if (!wifi_enabled) {
            enterCaveDeepSleep();
        }
    }

    if (wifi_enabled) {
        ws.cleanupClients();

        uint32_t now_ms = millis();
        if (now_ms - last_align_poll_ms >= ALIGN_POLL_MS) {
            last_align_poll_ms = now_ms;
            WaterSensorReading live = readTFmini();
            sendReadingJson(Serial, live);
            broadcastLiveReading(live);
        }

        if (DEBUG && now_ms - last_debug_print_ms >= 2000) {
            last_debug_print_ms = now_ms;
            Serial.printf("WiFi AP active | datum=%ld cm | clients=%u\n",
                          static_cast<long>(datum_height_cm), ws.count());
        }
    }
}