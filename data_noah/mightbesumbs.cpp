#include <Arduino.h>

/*
    I got really mad when writing this and idk if it even works but IDC 🎉
    THIS SCRIPT FUCKING SUCKS 🎉🎉🎉🎉🎉🎉🎉🎉🎉🎉🎉
*/

const int trigPin = GPIO_NUM_5;
const int echoPin = GPIO_NUM_18;
const int buttonPin = GPIO_NUM_19;
const int potPin = GPIO_NUM_36;

float initialDepthCm; // THIS WILL BE INPUTTED BY THE USER VIA THE APP, RIGHT NOW THE POTENTIOMETER
float calibrationDistanceCm = 143.8; // ?????????????????????????????????????
// WE ARE MEASURING THE CHANGE IN WATER LEVEL

float measureWaterChange() {
    digitalWrite(trigPin, LOW);
    delayMicroseconds(2);
    digitalWrite(trigPin, HIGH);
    delayMicroseconds(10);
    digitalWrite(trigPin, LOW);

    long duration = pulseIn(echoPin, HIGH); // ig bro idk what this means
    float distanceCm = duration * 0.034 / 2;
    float changeInDepth = calibrationDistanceCm - distanceCm + initialDepthCm;
    return changeInDepth;
}

void setup() {
    Serial.begin(115200);
    pinMode(trigPin, OUTPUT);
    pinMode(echoPin, INPUT);
    pinMode(buttonPin, INPUT_PULLUP);
    pinMode(potPin, INPUT);
}

void loop() {
    if (digitalRead(buttonPin) == LOW) {
        while (true) {
            float Ihateyou = measureWaterChange();
            Serial.println("Water Change: " + String(Ihateyou) + "cm");
            delay(5000);
        }
    } else {
        float inputWaterCm = analogRead(potPin) / 4;
        Serial.print ("Press button to start measuring the change in water depth. Current input water depth: ");
        Serial.print(inputWaterCm);
        Serial.println("cm");
        delay(1000);
    }
}
