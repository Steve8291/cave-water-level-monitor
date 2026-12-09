#include <Arduino.h>

// chatgpt code bruh :skull:

const int trigPin = GPIO_NUM_5;
const int echoPin = GPIO_NUM_18;

void setup() {
    Serial.begin(115200);
    pinMode(trigPin, OUTPUT);
    pinMode(echoPin, INPUT);
}

void loop() {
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