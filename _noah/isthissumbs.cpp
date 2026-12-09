#include <Arduino.h>

/*
    alr so this code is supposed to measure the depth of water when a drop of water is dropped on a bucket or sum (represented as a button)
    the inital depth of water is 2.3cm (hypothetically)
*/

const int trigPin = GPIO_NUM_5;
const int echoPin = GPIO_NUM_18;
const int buttonPin = GPIO_NUM_19;

float initialDepthCm = 2.3;
float calibrationDistanceCm = 200.0;

void measureWaterDepth() {
    digitalWrite(trigPin, LOW);
    delayMicroseconds(2);
    digitalWrite(trigPin, HIGH);
    delayMicroseconds(10);
    digitalWrite(trigPin, LOW);

    long duration = pulseIn(echoPin, HIGH); // ig bro idk what this means
    float distanceCm = duration * 0.034 / 2;
    float depthCm = calibrationDistanceCm - distanceCm + initialDepthCm;
    Serial.println("Distance: " + String(depthCm) + "cm"); // could also print this to an LCD
}

void setup() {
    Serial.begin(115200);
    pinMode(trigPin, OUTPUT);
    pinMode(echoPin, INPUT);
    pinMode(buttonPin, INPUT_PULLUP);
}

void loop() {
    if (digitalRead(buttonPin) == LOW) {
        measureWaterDepth();
        delay(1000); // Wait for a second before the next measurement
    }
}