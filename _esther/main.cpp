#include <Arduino.h>


const int RAIN_PIN = 23;                 // GPIO connected to reed switch (other side to GND)
const float MM_PER_TIP = 0.28f;          // Adjust to your gauge's calibration (e.g., 0.28 mm = 0.011 in)
const unsigned long DEBOUNCE_MS = 250;   // Ignore switch bounce after a tip


volatile uint32_t tipCountISR = 0;
volatile unsigned long lastTipMillis = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;


void IRAM_ATTR onBucketTip() {
 unsigned long now = millis();
 if (now - lastTipMillis > DEBOUNCE_MS) {
   portENTER_CRITICAL_ISR(&mux);
   tipCountISR++;
   lastTipMillis = now;
   portEXIT_CRITICAL_ISR(&mux);
 }
}


uint32_t totalTips = 0;


void setup() {
 Serial.begin(115200);
 pinMode(RAIN_PIN, INPUT_PULLUP);
 attachInterrupt(digitalPinToInterrupt(RAIN_PIN), onBucketTip, FALLING);
 Serial.println("Tipping bucket rain gauge ready.");
}


void loop() {
 uint32_t newTips = 0;


 portENTER_CRITICAL(&mux);
 newTips = tipCountISR;
 tipCountISR = 0;
 portEXIT_CRITICAL(&mux);


 if (newTips > 0) {
   totalTips += newTips;
   float totalRainMm = totalTips * MM_PER_TIP;
   float totalRainIn = totalRainMm / 25.4f;


   Serial.printf("Tips: %lu | Total Rain: %.2f mm (%.3f in)\n",
                 static_cast<unsigned long>(totalTips),
                 totalRainMm,
                 totalRainIn);
 }


 delay(100);
}
