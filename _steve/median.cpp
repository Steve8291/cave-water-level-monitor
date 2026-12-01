#include <Arduino.h>

const int TRIG_PIN = 5;
const int ECHO_PIN = 18;
const float KNOWN_DISTANCE_CM = 100.0; // Set your exact tape-measured distance

void setup() {
  Serial.begin(115200);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  delay(2000);

  // Take 15 readings and sort them to find the median
  long readings[15];
  for (int i = 0; i < 15; i++) {
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);
    readings[i] = pulseIn(ECHO_PIN, HIGH, 30000);
    delay(60); // Wait 60ms so echoes die down in enclosed cave space
  }

  // Simple bubble sort for median
  for (int i = 0; i < 14; i++) {
    for (int j = i + 1; j < 15; j++) {
      if (readings[j] < readings[i]) {
        long temp = readings[i];
        readings[i] = readings[j];
        readings[j] = temp;
      }
    }
  }

  long medianDuration = readings[7];
  float customSpeed = (KNOWN_DISTANCE_CM * 2.0) / (float)medianDuration;

  Serial.print("Median Duration (us): ");
  Serial.println(medianDuration);
  Serial.print("Use this CUSTOM_SPEED_CM_US: ");
  Serial.println(customSpeed, 6);
}

void loop() {}
