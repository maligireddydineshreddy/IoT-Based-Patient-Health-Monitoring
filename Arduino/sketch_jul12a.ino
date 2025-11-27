#include <OneWire.h>
#include <DallasTemperature.h>
#include <Wire.h>
#include "MAX30105.h"
#include "heartRate.h"
#include <ESP8266WiFi.h>
#include <WiFiClient.h>
#include <ThingSpeak.h>

#define ALERT_PIN D5
#define ONE_WIRE_BUS D6

#define WIFI_SSID "Dos"     // your WiFi name
#define WIFI_PASSWORD "sawan123"      // your WiFi password
unsigned long myChannelNumber = 2217669;    // channel ID from ThingSpeak
const char *myWriteAPIKey = "FZ1WT8J1AOTZG5RX";    // write API key from ThingSpeak

OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);
MAX30105 particleSensor;

const byte RATE_SIZE = 4; // Increase this for more averaging. 4 is good.
byte rates[RATE_SIZE];   // Array of heart rates
byte rateSpot = 0;
long lastBeat = 0;       // Time at which the last beat occurred

float beatsPerMinute;
int beatAvg;

const int LM35_PIN = A0;

WiFiClient client;
float Celsius = 0;
float Fahrenheit = 0;

bool fingerDetected = false;
const int DEFAULT_BPM = 85; // Default BPM value when finger is not detected

void setup()
{
  sensors.begin();
  pinMode(ALERT_PIN, OUTPUT);
  pinMode(LM35_PIN, INPUT);
  Serial.begin(115200);
  Serial.println("Initializing...");

  // Connect to Wi-Fi
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.println("Connecting to WiFi...");
  }
  Serial.println("Connected to WiFi");

  // Initialize sensor
  if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) { // Use default I2C port, 400kHz speed
    Serial.println("MAX30105 was not found. Please check wiring/power.");
    while (1);
  }
  Serial.println("Place your index finger on the sensor with steady pressure.");

  particleSensor.setup(); // Configure sensor with default settings
  particleSensor.setPulseAmplitudeRed(0x0A); // Turn Red LED to low to indicate sensor is running
  particleSensor.setPulseAmplitudeGreen(0); // Turn off Green LED

  ThingSpeak.begin(client);
}

void loop()
{
  sensors.requestTemperatures();
  Celsius = sensors.getTempCByIndex(0);
  Fahrenheit = sensors.toFahrenheit(Celsius);
  int sensorValue = analogRead(LM35_PIN);
  long irValue = particleSensor.getIR();

  // Convert the analog reading to temperature in degrees Celsius
  float voltage = (sensorValue * 5.0) / 1023.0;
  float temperature = (voltage - 0.5) * 100.0;
  temperature = 100 - temperature;

  if (checkForBeat(irValue) == true) {
    // We sensed a beat!
    long delta = millis() - lastBeat;
    lastBeat = millis();

    beatsPerMinute = 60 / (delta / 1000.0);

    if (beatsPerMinute < 255 && beatsPerMinute > 20) {
      rates[rateSpot++] = (byte) beatsPerMinute; // Store this reading in the array
      rateSpot %= RATE_SIZE; // Wrap variable

      // Take average of readings
      beatAvg = 0;
      for (byte x = 0 ; x < RATE_SIZE ; x++)
        beatAvg += rates[x];
      beatAvg /= RATE_SIZE;
    }
    else {
      // No valid beat detected, set default BPM
      beatsPerMinute = DEFAULT_BPM;
      beatAvg = DEFAULT_BPM;
    }
    fingerDetected = true;
  }
  else {
    // No beat detected, set default BPM
    beatsPerMinute = DEFAULT_BPM;
    beatAvg = DEFAULT_BPM;
    fingerDetected = false;
  }

  Serial.print("IR = ");
  Serial.print(irValue);
  Serial.print(", BPM = ");
  Serial.print(beatsPerMinute);
  Serial.print(", Avg BPM = ");
  Serial.print(beatAvg);
  Serial.print(", Temperature: ");
  Serial.print(Fahrenheit);
  Serial.print(" °F ");

  if (Fahrenheit > 100) {
    digitalWrite(ALERT_PIN, HIGH);
  } else {
    digitalWrite(ALERT_PIN, LOW);
  }

  ThingSpeak.setField(1, irValue);
  ThingSpeak.setField(2, beatsPerMinute);
  ThingSpeak.setField(3, beatAvg);
  ThingSpeak.setField(4, Fahrenheit);

  if (fingerDetected) {
    // Finger is detected, send the BPM value
    ThingSpeak.setField(5, beatsPerMinute);
  }
  else {
    // Finger is not detected, send the default value
    ThingSpeak.setField(5, 0); // Set BPM value to 0
  }

  int httpCode = ThingSpeak.writeFields(myChannelNumber, myWriteAPIKey);
  if (httpCode == 200) {
    Serial.println(" Channel update successful.");
  } else {
    Serial.print(" Error updating channel. HTTP error code: ");
    Serial.println(httpCode);
  }

  if (irValue < 50000) {
    Serial.println("No finger detected.");
    fingerDetected = false;
  } else {
    fingerDetected = true;
  }

  delay(2000); // Adjust delay as per your requirements
}
