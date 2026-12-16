#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>

const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* SERVER_URL =
    "https://agrosmartai-kf4x.onrender.com";
const char* ESP32_API_KEY = "";  // Optional: set ESP32_API_KEY in Render too

const int MOISTURE_PIN = 34;
const int RELAY_PIN = 26;
const int IR_PIN = 27;
const int BUTTON_PIN = 25;
const int BUZZER_PIN = 18;

const unsigned long SENSOR_INTERVAL_MS = 10000;
const unsigned long STATUS_INTERVAL_MS = 2000;
const unsigned long BUTTON_DEBOUNCE_MS = 50;

// Calibration values for a capacitive soil sensor.
const int ADC_DRY = 4095;
const int ADC_WET = 1400;

unsigned long lastSensorSendAt = 0;
unsigned long lastStatusReadAt = 0;
unsigned long lastButtonChangeAt = 0;
int lastButtonReading = HIGH;
int stableButtonState = HIGH;
String lastPumpState = "OFF";
String lastMode = "AUTOMATIC";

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

void addApiHeaders(HTTPClient& http) {
    http.addHeader("Content-Type", "application/json");
    if (ESP32_API_KEY[0] != '\0') {
        http.addHeader("X-ESP32-Key", ESP32_API_KEY);
    }
}

float readSoilMoisture() {
    const int sampleCount = 20;
    long total = 0;

    for (int i = 0; i < sampleCount; i++) {
        total += analogRead(MOISTURE_PIN);
        delay(10);
    }

    int adcValue = total / sampleCount;
    int moisture = map(adcValue, ADC_DRY, ADC_WET, 0, 100);
    return static_cast<float>(constrain(moisture, 0, 100));
}

bool sendSensorData(float moisture, bool theftDetected) {
    if (WiFi.status() != WL_CONNECTED) {
        connectToWiFi();
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;

    String url = String(SERVER_URL) + "/api/sensor";
    http.begin(client, url);
    addApiHeaders(http);

    char payload[220];
    snprintf(
        payload,
        sizeof(payload),
        "{\"soil_moisture\":%.1f,\"ir_theft\":%s,\"local_button\":\"%s\"}",
        moisture,
        theftDetected ? "true" : "false",
        stableButtonState == LOW ? "PRESSED" : "RELEASED"
    );

    int statusCode = http.POST(payload);
    Serial.printf(
        "Sent moisture %.1f%%, theft %s; response: %d\n",
        moisture,
        theftDetected ? "true" : "false",
        statusCode
    );
    http.end();

    return statusCode >= 200 && statusCode < 300;
}

void setRelay(bool pumpOn) {
    digitalWrite(RELAY_PIN, pumpOn ? LOW : HIGH);
}

void setBuzzer(bool alarmOn) {
    digitalWrite(BUZZER_PIN, alarmOn ? HIGH : LOW);
}

bool readServerStatus() {
    if (WiFi.status() != WL_CONNECTED) {
        connectToWiFi();
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;

    String url = String(SERVER_URL) + "/api/status";
    http.begin(client, url);

    int statusCode = http.GET();
    if (statusCode != 200) {
        http.end();
        return false;
    }

    String response = http.getString();
    http.end();

    int pumpIndex = response.indexOf("\"pump\":\"");
    int modeIndex = response.indexOf("\"mode\":\"");
    if (pumpIndex >= 0) {
        int valueStart = pumpIndex + 8;
        int valueEnd = response.indexOf('"', valueStart);
        lastPumpState = response.substring(valueStart, valueEnd);
    }
    if (modeIndex >= 0) {
        int valueStart = modeIndex + 8;
        int valueEnd = response.indexOf('"', valueStart);
        lastMode = response.substring(valueStart, valueEnd);
    }

    setRelay(lastPumpState == "ON");
    return true;
}

bool toggleManualPump() {
    if (WiFi.status() != WL_CONNECTED) {
        connectToWiFi();
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;

    String url = String(SERVER_URL) + "/api/manual-pump";
    http.begin(client, url);
    addApiHeaders(http);

    String nextPump = lastPumpState == "ON" ? "OFF" : "ON";
    String payload = "{\"pump\":\"" + nextPump + "\"}";
    int statusCode = http.POST(payload);

    if (statusCode == 200) {
        lastPumpState = nextPump;
        setRelay(lastPumpState == "ON");
        Serial.println("Local button toggled pump " + nextPump);
    } else {
        Serial.printf(
            "Pump toggle denied or failed. response: %d\n",
            statusCode
        );
    }

    http.end();
    return statusCode == 200;
}

void handleLocalButton() {
    int reading = digitalRead(BUTTON_PIN);

    if (reading != lastButtonReading) {
        lastButtonChangeAt = millis();
        lastButtonReading = reading;
    }

    if (
        millis() - lastButtonChangeAt > BUTTON_DEBOUNCE_MS
        && reading != stableButtonState
    ) {
        stableButtonState = reading;

        if (stableButtonState == LOW && lastMode == "MANUAL") {
            toggleManualPump();
        }
    }
}

void setup() {
    Serial.begin(115200);
    analogReadResolution(12);

    pinMode(MOISTURE_PIN, INPUT);
    pinMode(RELAY_PIN, OUTPUT);
    pinMode(IR_PIN, INPUT);
    pinMode(BUTTON_PIN, INPUT_PULLUP);
    pinMode(BUZZER_PIN, OUTPUT);

    setRelay(false);
    setBuzzer(false);
    connectToWiFi();
    readServerStatus();
}

void loop() {
    handleLocalButton();

    if (millis() - lastStatusReadAt >= STATUS_INTERVAL_MS) {
        lastStatusReadAt = millis();
        readServerStatus();
    }

    bool theftDetected = digitalRead(IR_PIN) == LOW;
    setBuzzer(theftDetected);

    if (millis() - lastSensorSendAt >= SENSOR_INTERVAL_MS) {
        lastSensorSendAt = millis();
        sendSensorData(readSoilMoisture(), theftDetected);
    }

    delay(20);
}
