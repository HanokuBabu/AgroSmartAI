#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <DHT.h>

const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";
const char* SERVER_URL =
    "https://agrosmartai-kf4x.onrender.com";
const char* ESP32_API_KEY = "";

const int SOIL_START_PIN = 34;
const int SOIL_END_PIN = 35;
const int IR_1_PIN = 27;
const int IR_2_PIN = 14;
const int RELAY_PIN = 26;
const int BUZZER_PIN = 18;
const int ULTRASONIC_TRIG_PIN = 5;
const int ULTRASONIC_ECHO_PIN = 4;
const int DHT_PIN = 19;
const int FLOAT_SWITCH_PIN = 25;
const int RAIN_PIN = 33;

const unsigned long SENSOR_INTERVAL_MS = 1000;
const unsigned long STATUS_INTERVAL_MS = 2000;
const char* FIRMWARE_VERSION = "2026-12-19-rain-ultrasonic";

const int ADC_DRY = 1400;
const int ADC_WET = 4095;
const int RAIN_ANALOG_ACTIVE_LIMIT = 2000;
const float TANK_HEIGHT_CM = 100.0;

DHT dht(DHT_PIN, DHT11);

unsigned long lastSensorSendAt = 0;
unsigned long lastStatusReadAt = 0;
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

float readMoisture(int pin) {
    const int sampleCount = 20;
    long total = 0;

    for (int i = 0; i < sampleCount; i++) {
        total += analogRead(pin);
        delay(5);
    }

    int adcValue = total / sampleCount;
    Serial.printf(
        "Soil ADC GPIO%d: %d\n",
        pin,
        adcValue
    );
    int moisture = map(adcValue, ADC_DRY, ADC_WET, 0, 100);
    return static_cast<float>(constrain(moisture, 0, 100));
}

float readPondLevel() {
    digitalWrite(ULTRASONIC_TRIG_PIN, LOW);
    delayMicroseconds(2);
    digitalWrite(ULTRASONIC_TRIG_PIN, HIGH);
    delayMicroseconds(10);
    digitalWrite(ULTRASONIC_TRIG_PIN, LOW);

    long duration = pulseIn(
        ULTRASONIC_ECHO_PIN,
        HIGH,
        30000
    );

    if (duration == 0) {
        Serial.println("Ultrasonic echo timeout");
        return -1.0;
    }

    float distanceCm = duration * 0.0343 / 2.0;
    float level = (
        (TANK_HEIGHT_CM - distanceCm)
        / TANK_HEIGHT_CM
    ) * 100.0;

    Serial.printf(
        "Ultrasonic: duration %ld us, distance %.1f cm, level %.1f%%\n",
        duration,
        distanceCm,
        level
    );

    return constrain(level, 0.0, 100.0);
}

bool sendSensorData(
    float startMoisture,
    float endMoisture,
    float pondLevel,
    float temperature,
    float humidity,
    bool ir1Detected,
    bool ir2Detected,
    int rainAnalog,
    bool rainDetected,
    bool floatSwitchDry
) {
    if (WiFi.status() != WL_CONNECTED) {
        connectToWiFi();
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;

    http.begin(
        client,
        String(SERVER_URL) + "/api/sensor"
    );
    addApiHeaders(http);

    char payload[420];
    snprintf(
        payload,
        sizeof(payload),
        "{\"soil_moisture_start\":%.1f,"
        "\"soil_moisture_end\":%.1f,"
        "\"pond_water_level\":%.1f,"
        "\"temperature\":%.1f,"
        "\"humidity\":%.1f,"
        "\"ir_theft_1\":%s,"
        "\"ir_theft_2\":%s,"
        "\"rain_analog\":%d,"
        "\"rain_detected\":%s,"
        "\"float_switch_dry\":%s}",
        startMoisture,
        endMoisture,
        pondLevel,
        temperature,
        humidity,
        ir1Detected ? "true" : "false",
        ir2Detected ? "true" : "false",
        rainAnalog,
        rainDetected ? "true" : "false",
        floatSwitchDry ? "true" : "false"
    );

    int statusCode = http.POST(payload);
    Serial.printf(
        "Sensor POST: %d, start %.1f%%, end %.1f%%, pond %.1f%%\n",
        statusCode,
        startMoisture,
        endMoisture,
        pondLevel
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

    http.begin(
        client,
        String(SERVER_URL) + "/api/status"
    );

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

void setup() {
    Serial.begin(115200);
    analogReadResolution(12);
    Serial.printf("AgroSmartAI firmware: %s\n", FIRMWARE_VERSION);

    pinMode(SOIL_START_PIN, INPUT);
    pinMode(SOIL_END_PIN, INPUT);
    pinMode(IR_1_PIN, INPUT_PULLUP);
    pinMode(IR_2_PIN, INPUT_PULLUP);
    pinMode(RELAY_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    pinMode(ULTRASONIC_TRIG_PIN, OUTPUT);
    pinMode(ULTRASONIC_ECHO_PIN, INPUT);
    pinMode(FLOAT_SWITCH_PIN, INPUT_PULLUP);
    pinMode(RAIN_PIN, INPUT);

    dht.begin();
    setRelay(false);
    setBuzzer(false);
    connectToWiFi();
    readServerStatus();
}

void loop() {
    if (millis() - lastStatusReadAt >= STATUS_INTERVAL_MS) {
        lastStatusReadAt = millis();
        readServerStatus();
    }

    bool ir1Detected = digitalRead(IR_1_PIN) == LOW;
    bool ir2Detected = digitalRead(IR_2_PIN) == LOW;
    int rainAnalog = analogRead(RAIN_PIN);
    bool rainDetected = rainAnalog < RAIN_ANALOG_ACTIVE_LIMIT;
    bool floatSwitchDry = digitalRead(FLOAT_SWITCH_PIN) == LOW;

    setBuzzer(ir1Detected || ir2Detected || floatSwitchDry);

    if (millis() - lastSensorSendAt >= SENSOR_INTERVAL_MS) {
        lastSensorSendAt = millis();

        float startMoisture = readMoisture(SOIL_START_PIN);
        float endMoisture = readMoisture(SOIL_END_PIN);
        float pondLevel = readPondLevel();
        Serial.printf("Rain analog: %d\n", rainAnalog);
        float temperature = dht.readTemperature();
        float humidity = dht.readHumidity();

        if (isnan(temperature)) {
            temperature = -999.0;
        }

        if (isnan(humidity)) {
            humidity = -999.0;
        }

        sendSensorData(
            startMoisture,
            endMoisture,
            pondLevel,
            temperature,
            humidity,
            ir1Detected,
            ir2Detected,
            rainAnalog,
            rainDetected,
            floatSwitchDry
        );
    }

    delay(20);
}
