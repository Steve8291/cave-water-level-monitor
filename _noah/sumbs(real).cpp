#include <Arduino.h>

const int trigPin = GPIO_NUM_5;
const int echoPin = GPIO_NUM_18;
const int buttonPin = GPIO_NUM_19;

// inputted through the GUI
volatile float calibrationDistance = 0.0; // Calibration distance in cm (air-gap to water surface)
volatile float calibrationDepth = 0.0; // Initial depth of water in cm

// calculates these values
volatile float waterDepth = 0.8; // Depth of water in cm
// volatile float streambedDistance = 143.1; // Distance from sensor to ground surface in cm

void clearBuffer() {
    while(Serial.available() > 0) Serial.read();
}

void setup() {
    Serial.begin(115200);
    pinMode(trigPin, OUTPUT);
    pinMode(echoPin, INPUT);
    pinMode(buttonPin, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(buttonPin), button, FALLING);
}

void loop() {
    Serial.print("Calibration Distance (cm): ");
}

void button() {
    if (Serial.available() > 0) {
        Serial.print("What is the calibration distance in cm? : ");
        clearBuffer(); // Clear any remaining input in the buffer
        calibrationDistance = Serial.parseFloat();
        Serial.printf("Calibration distance set to %.2f cm\n", calibrationDistance);
    }

    if (Serial.available() > 0) {
        Serial.print("What is the calibration distance in cm? : ");
        clearBuffer(); // Clear any remaining input in the buffer
        calibrationDistance = Serial.parseFloat();
        Serial.printf("Calibration distance set to %.2f cm\n", calibrationDistance);
    }

    digitalWrite(trigPin, LOW);
    delayMicroseconds(2);
    digitalWrite(trigPin, HIGH);
    delayMicroseconds(10);
    digitalWrite(trigPin, LOW);

    long duration = pulseIn(echoPin, HIGH); // ig bro idk what this means
    float distanceCm = duration * 0.034 / 2;
    float distanceFeet = distanceCm / 30.48;

    Serial.print("Distance: ");
    Serial.print(distanceCm);
    Serial.println("cm");
    Serial.print("Distance: ");
    Serial.print(distanceFeet);
    Serial.println("ft");
    delay(500);
}