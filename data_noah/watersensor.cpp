#include <Arduino.h>

// it is nov 30th 2026

const int waterSensorPin = GPIO_NUM_22;
const int buzzerPin = GPIO_NUM_21;

void setup() {
    pinMode(waterSensorPin, INPUT_PULLUP);
    pinMode(buzzerPin, OUTPUT);
}

void loop() {
    digitalWrite(buzzerPin, LOW); // Ensure buzzer is off initially
    while (true) {
        if (digitalRead(waterSensorPin) == LOW) { // Water detected
            digitalWrite(buzzerPin, HIGH); // Turn on buzzer
            delay(10); // Buzzer on for 1 second
            digitalWrite(buzzerPin, LOW); // Turn off buzzer
            delay(10); // Wait for 1 second before checking again
            digitalWrite(buzzerPin, HIGH); // Turn on buzzer
            delay(10); // Buzzer on for 1 second
            digitalWrite(buzzerPin, LOW); // Turn off buzzer
            delay(10); // Wait for 1 second before checking again
            digitalWrite(buzzerPin, HIGH); // Turn on buzzer
        } else {
            digitalWrite(buzzerPin, LOW); // Ensure buzzer is off if no water detected
        }
    }
    
}