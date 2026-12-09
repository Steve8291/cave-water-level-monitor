#include <Arduino.h>
#include <Bounce2.h>

Bounce2::Button button = Bounce2::Button();

const int TRIG_PIN = 5;
const int ECHO_PIN = 18;
const int BUTTON_PIN = 19;
const int LASER_PIN = 2; // Onboard blue LED on NodeMCU-32S

//define sound speed in cm/uS
// Need to be able to callibrate this in the cave
float sound_speed = 0.034;

long duration;
float distanceCm;
bool calState = false;
int sampleCount = 15; // Number of samples to take for median calculation (must be odd)

// Enter these values in GUI
float calabrationDistance = 0.0; // Calibration distance in cm (air-gap to water surface)
float calibrationDepth = 0.0; // Initial depth of water in cm


// Program calculates these values
float waterDepth = 0.0; // Depth of water in cm
float streambedDistance = 0.0; // Distance from sensor to ground surface in cm


void callibrate() {
    // Placeholder for calibration logic
    digitalWrite(LASER_PIN, HIGH); // Turn on the laser for calibration
    calabrationDistance = getAverageDistance(10); // Take 10 readings for calibration
    streambedDistance = calabrationDistance + calibrationDepth; // Calculate the distance to the streambed

}

float getAverageDistance(int samples) {
    float total = 0.0;
    int validReadings = 0;

    for (int i = 0; i < samples; i++) {
        float reading = measureDistance();
        
        if (reading > 0) { // Only count valid, non-zero readings
        total += reading;
        validReadings++;
        }
        delay(15); // Determine a suitable delay between readings to avoid interference
    }
    float averageDuration = total / validReadings;
    return averageDuration * sound_speed/2;
}

float getMedianDistance() {
    long readings[sampleCount];

    for (int i = 0; i < sampleCount; i++) {
        readings[i] = pulseIn(ECHO_PIN, HIGH, 30000); // Timeout after 30ms
        delay(60); // Wait 60ms so echoes die down in enclosed cave space
    }

    // Simple bubble sort for median
    for (int i = 0; i < sampleCount - 1; i++) {
        for (int j = i + 1; j < sampleCount; j++) {
            if (readings[j] < readings[i]) {
                long temp = readings[i];
                readings[i] = readings[j];
                readings[j] = temp;
            }
        }
    }

    long medianDuration = readings[sampleCount / 2];
    return medianDuration * sound_speed/2;
}

float measureDistance() {
    // Clears the TRIG_PIN
    digitalWrite(TRIG_PIN, LOW);
    delayMicroseconds(2);
    // Sets the TRIG_PIN on HIGH state for 10 micro seconds
    digitalWrite(TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(TRIG_PIN, LOW);

    // Reads the ECHO_PIN, returns the sound wave travel time in microseconds
    duration = pulseIn(ECHO_PIN, HIGH, 30000); // Timeout after 30ms
    Serial.print("Duration (uS): ");
    Serial.println(duration);

    // Calculate the distance
    distanceCm = duration * sound_speed/2;
    return distanceCm; // Ruturns 0 if no echo is received within the timeout period
}

void setup() {
    Serial.begin(115200);
    pinMode(TRIG_PIN, OUTPUT);
    pinMode(ECHO_PIN, INPUT);
    pinMode(LASER_PIN, OUTPUT);
    button.attach(BUTTON_PIN, INPUT_PULLUP);
    button.interval(25); // Debounce interval in milliseconds
    button.setPressedState(LOW); // Set the pressed state to LOW since we are using INPUT_PULLUP
}

void loop() {
    button.update();
    if (button.pressed()) { calState = !calState; }
    
    if (calState) {
        callibrate();
        Serial.print("Calibration Distance (cm): ");
        Serial.println(calabrationDistance);
    } else {
        digitalWrite(LASER_PIN, LOW); // Turn off the laser when not calibrating
    }

    distanceCm = measureDistance();
    Serial.print("Distance (cm): ");
    Serial.println(distanceCm);

    waterDepth = streambedDistance - distanceCm;
    Serial.print("Water Depth (cm): ");
    Serial.println(waterDepth);
    delay(1000);
}
