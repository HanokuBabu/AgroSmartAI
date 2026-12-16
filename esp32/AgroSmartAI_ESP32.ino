#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* SERVER_URL =
    "https://agrosmartai-kf4x.onrender.com/api/sensor";
const char* ESP32_API_KEY = "";  // Optional; set the same value in Render

const int SOIL_SENSOR_PIN = 34;
const unsigned long SEND_INTERVAL_MS = 10000;

// Calibration values for a typical capacitive soil sensor.
// Measure and replace these values after testing in dry and wet soil.
const int ADC_DRY = 4095;
const int ADC_WET = 1400;

unsigned long lastSendAt = 0;

void connectToWiFi() {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    Serial.print("Connecting to Wi-Fi");
    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println();
    Serial.print("Wi-Fi connected. IP address: ");
    Serial.println(WiFi.localIP());
}

float readSoilMoisture() {
    const int sampleCount = 20;
    long total = 0;

    for (int i = 0; i < sampleCount; i++) {
        total += analogRead(SOIL_SENSOR_PIN);
        delay(10);
    }

    int adcValue = total / sampleCount;
    int moisture =
        map(adcValue, ADC_DRY, ADC_WET, 0, 100);

    moisture = constrain(moisture, 0, 100);
    return static_cast<float>(moisture);
}

bool sendMoisture(float moisture) {
    if (WiFi.status() != WL_CONNECTED) {
        connectToWiFi();
    }

    WiFiClientSecure client;
    client.setInsecure();

    HTTPClient http;
    http.begin(client, SERVER_URL);
    http.addHeader("Content-Type", "application/json");

    if (ESP32_API_KEY[0] != '\0') {
        http.addHeader("X-ESP32-Key", ESP32_API_KEY);
    }

    char payload[160];
    snprintf(
        payload,
        sizeof(payload),
        "{\"soil_moisture\":%.1f}",
        moisture
    );

    int statusCode = http.POST(payload);
    String response = http.getString();
    http.end();

    Serial.printf(
        "Sent moisture %.1f%%; server response: %d %s\n",
        moisture,
        statusCode,
        response.c_str()
    );

    return statusCode >= 200 && statusCode < 300;
}

void setup() {
    Serial.begin(115200);
    analogReadResolution(12);
    pinMode(SOIL_SENSOR_PIN, INPUT);
    connectToWiFi();
}

void loop() {
    if (millis() - lastSendAt >= SEND_INTERVAL_MS) {
        lastSendAt = millis();
        sendMoisture(readSoilMoisture());
    }

    delay(100);
}
