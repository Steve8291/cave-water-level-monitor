#include <Arduino.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h> 
#include <LittleFS.h>

bool DEBUG = true;

const char* ssid = "Cave-Monitor";

// Define LED GPIO pins
unsigned long lastPrintTime = 0;
const int ledPin1 = 16;
const int ledPin2 = 17;
const int ledPin3 = 18;

// LED states
bool ledState1 = LOW;
bool ledState2 = LOW;
bool ledState3 = LOW;

// Configure an IP address for the Access Point
IPAddress ap_ip(192, 168, 4, 2);
IPAddress gateway(192, 168, 4, 2);
IPAddress  subnet(255, 255, 255, 0);

AsyncWebServer server(80); // AsyncWebServer object on port 80
AsyncWebSocket ws("/ws"); // WebSocket server at /ws
JsonDocument receivedJson; // Json object to hold received data from clients

void notifyClients() {
    String jsonMessage1 = "{\"id\":1,\"state\":" + String(ledState1) + "}";
    String jsonMessage2 = "{\"id\":2,\"state\":" + String(ledState2) + "}";
    String jsonMessage3 = "{\"id\":3,\"state\":" + String(ledState3) + "}";
    ws.textAll(jsonMessage1);
    ws.textAll(jsonMessage2);
    ws.textAll(jsonMessage3);
}

void handleWebSocketMessage(void *arg, uint8_t *data, size_t len) {
    AwsFrameInfo *info = (AwsFrameInfo*)arg;
    if (info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT) {
        
        // Pass pointer and length directly—no null terminator or String copy needed
        DeserializationError error = deserializeJson(receivedJson, (const char*)data, len);
        
        if (error) {
            if (DEBUG) {
                Serial.print("JSON parse failed: ");
                Serial.println(error.c_str());
            }
            return;
        }

        if (DEBUG) {
            // Safely print exact byte length without reading past the buffer
            Serial.printf("Received: %.*s\n", (int)len, (const char*)data);
        }

        int ledId = receivedJson["id"];

        if (ledId == 1) {
            ledState1 = !ledState1;
        } else if (ledId == 2) {
            ledState2 = !ledState2;
        } else if (ledId == 3) {
            ledState3 = !ledState3;
        }
        notifyClients();
    }
}


void onEvent(AsyncWebSocket *server, AsyncWebSocketClient *client, AwsEventType type, void *arg, uint8_t *data, size_t len) {
    switch (type) {
    case WS_EVT_CONNECT:
        Serial.printf("WebSocket client #%u connected from %s\n", client->id(), client->remoteIP().toString().c_str());
        notifyClients(); // Send initial states to newly connected client
        break;
    case WS_EVT_DISCONNECT:
        Serial.printf("WebSocket client #%u disconnected\n", client->id());
        break;
    case WS_EVT_DATA:
        handleWebSocketMessage(arg, data, len);
        break;
    case WS_EVT_PONG:
    case WS_EVT_ERROR:
        break;
    }
}

void initWebSocket() {
    ws.onEvent(onEvent);
    server.addHandler(&ws);

    // Serve static UI files (index.html, script.js, style.css) from LittleFS.
    server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");

    server.begin();
}

// Initialize Wi-Fi Access Point and Web Server
void initAP() {
    WiFi.mode(WIFI_AP);
    

    if (!WiFi.softAPConfig(ap_ip, gateway, subnet) && DEBUG) {
        Serial.println("AP configuration failed");
    }

    WiFi.softAP(ssid);

    if (DEBUG) {
        Serial.print("AP SSID: ");
        Serial.println(ssid);
        Serial.print("AP IP:   ");
        Serial.println(WiFi.softAPIP());
    }
}


void setup() {
    if (DEBUG) {
        Serial.begin(115200);
        delay(5000);
        Serial.println("\nStarting LittleFS...");
    }

    if (!LittleFS.begin(true)) {
        if (DEBUG) {
            Serial.println("LittleFS mount failed");
        }
    }

    // if (!LittleFS.begin(false, "/littlefs", 10, "ffat")){
    //     Serial.println("An Error occurred while mounting LittleFS");
    // } else {
    //     Serial.println("LittleFS mounted successfully");
    // }

    pinMode(ledPin1, OUTPUT);
    pinMode(ledPin2, OUTPUT);
    pinMode(ledPin3, OUTPUT);


    initAP();
    initWebSocket();
}

void loop() {
    ws.cleanupClients();

    digitalWrite(ledPin1, ledState1);
    digitalWrite(ledPin2, ledState2);
    digitalWrite(ledPin3, ledState3);

    if (DEBUG && millis() - lastPrintTime >= 1000) {
        lastPrintTime = millis();
        Serial.println("LED1: " + String(ledState1) + " LED2: " + String(ledState2) + " LED3: " + String(ledState3));
    }
}