#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <time.h>

#include "secrets.h"

const char* SERVER_URL =
    "https://agrosmartai-kf4x.onrender.com";
const char* DEVICE_ID = "irrigation_001";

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

const unsigned long SENSOR_INTERVAL_MS = 20000;
const unsigned long STATUS_INTERVAL_MS = 2000;
const unsigned long WIFI_RETRY_MS = 10000;
const unsigned long WIFI_WATCHDOG_MS = 30000;
const unsigned long NTP_RETRY_MS = 30000;

const int ADC_DRY = 4095;
const int ADC_WET = 1400;
const float TANK_HEIGHT_CM = 100.0;
const int RAIN_ANALOG_ACTIVE_LIMIT = 2000;

enum OperatingMode {
    MODE_STANDARD,
    MODE_AQUACULTURE
};

struct SensorReadings {
    float startMoisture;
    float endMoisture;
    float pondLevel;
    float temperature;
    float humidity;
    int rainAnalog;
    bool ir1Detected;
    bool ir2Detected;
    bool rainDetected;
    bool floatSwitchDry;
};

DHT dht(DHT_PIN, DHT11);

OperatingMode operatingMode = MODE_STANDARD;
bool manualPumpOverride = false;
bool manualPumpOn = false;
bool relayOn = false;
bool serverAvailable = false;
bool serialModeOverride = false;
bool serverPumpOn = false;
String serverPumpPurpose = "FIELD";

unsigned long lastSensorSendAt = 0;
unsigned long lastStatusReadAt = 0;
unsigned long lastWifiAttemptAt = 0;
unsigned long lastWifiSuccessAt = 0;
unsigned long lastNtpAttemptAt = 0;
unsigned long pumpStartedAt = 0;
unsigned long pumpRuntimeSec = 0;

String sendQueue[5];
int sendQueueHead = 0;
int sendQueueCount = 0;

SensorReadings readings = {
    -1.0, -1.0, -1.0, -999.0, -999.0,
    4095, false, false, false, false
};

void playStartupBuzzer() {
    for (int i = 0; i < 3; i++) {
        digitalWrite(BUZZER_PIN, HIGH);
        delay(80);
        digitalWrite(BUZZER_PIN, LOW);
        delay(80);
    }
}

void setRelay(bool pumpOn) {
    if (relayOn != pumpOn) {
        relayOn = pumpOn;
        pumpStartedAt = millis();
        pumpRuntimeSec = 0;
    }

    digitalWrite(RELAY_PIN, pumpOn ? LOW : HIGH);
}

void setBuzzer(bool alarmOn) {
    digitalWrite(BUZZER_PIN, alarmOn ? HIGH : LOW);
}

void ensureWiFi() {
    if (WiFi.status() == WL_CONNECTED) {
        lastWifiSuccessAt = millis();
        return;
    }

    if (
        millis() - lastWifiAttemptAt < WIFI_RETRY_MS
        && WiFi.status() != WL_DISCONNECTED
    ) {
        return;
    }

    lastWifiAttemptAt = millis();
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.println("Connecting to Wi-Fi...");
}

void syncNtp() {
    if (
        millis() - lastNtpAttemptAt < NTP_RETRY_MS
        || WiFi.status() != WL_CONNECTED
    ) {
        return;
    }

    lastNtpAttemptAt = millis();
    configTime(0, 0, "pool.ntp.org", "time.nist.gov");
    Serial.println("NTP sync requested.");
}

uint64_t getEpochMs() {
    time_t now = time(nullptr);
    return now > 0
        ? static_cast<uint64_t>(now) * 1000ULL
        : 0ULL;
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
        return -1.0;
    }

    float distanceCm = duration * 0.0343 / 2.0;
    float level = (
        (TANK_HEIGHT_CM - distanceCm)
        / TANK_HEIGHT_CM
    ) * 100.0;

    return constrain(level, 0.0, 100.0);
}

SensorReadings readSensors() {
    SensorReadings result;
    result.startMoisture = readMoisture(SOIL_START_PIN);
    result.endMoisture = readMoisture(SOIL_END_PIN);
    result.pondLevel = readPondLevel();
    result.temperature = dht.readTemperature();
    result.humidity = dht.readHumidity();
    result.rainAnalog = analogRead(RAIN_PIN);
    result.ir1Detected = digitalRead(IR_1_PIN) == LOW;
    result.ir2Detected = digitalRead(IR_2_PIN) == LOW;
    result.rainDetected =
        result.rainAnalog < RAIN_ANALOG_ACTIVE_LIMIT;
    result.floatSwitchDry =
        digitalRead(FLOAT_SWITCH_PIN) == LOW;

    if (isnan(result.temperature)) {
        result.temperature = -999.0;
    }

    if (isnan(result.humidity)) {
        result.humidity = -999.0;
    }

    return result;
}

String buildPayload(const SensorReadings& sensorData) {
    JsonDocument doc;
    doc["device_id"] = DEVICE_ID;
    doc["timestamp"] = getEpochMs();
    doc["mode"] = operatingMode == MODE_AQUACULTURE
        ? "AQUACULTURE"
        : "STANDARD";

    JsonObject sensors = doc["sensors"].to<JsonObject>();
    sensors["soil_moisture_1_pct"] = sensorData.startMoisture;
    sensors["soil_moisture_2_pct"] = sensorData.endMoisture;
    sensors["temperature_c"] = sensorData.temperature;
    sensors["humidity_pct"] = sensorData.humidity;
    sensors["pond_level_pct"] = sensorData.pondLevel;
    sensors["ir_sensor_1"] = sensorData.ir1Detected;
    sensors["ir_sensor_2"] = sensorData.ir2Detected;
    sensors["float_switch_dry"] = sensorData.floatSwitchDry;
    sensors["rain_detected"] = sensorData.rainDetected;
    sensors["rain_analog"] = sensorData.rainAnalog;

    JsonObject pump = doc["pump"].to<JsonObject>();
    pump["running"] = relayOn;
    pump["runtime_sec"] = pumpRuntimeSec;

    JsonObject alerts = doc["alerts"].to<JsonObject>();
    alerts["theft"] =
        sensorData.ir1Detected || sensorData.ir2Detected;
    alerts["dry_well"] = sensorData.floatSwitchDry;
    alerts["rain_delay"] = sensorData.rainDetected;

    String payload;
    serializeJson(doc, payload);
    return payload;
}

void queuePayload(const String& payload) {
    if (sendQueueCount >= 5) {
        sendQueueHead = (sendQueueHead + 1) % 5;
        sendQueueCount--;
    }

    int tail = (sendQueueHead + sendQueueCount) % 5;
    sendQueue[tail] = payload;
    sendQueueCount++;
}

bool postPayload(const String& payload) {
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }

    WiFiClientSecure client;
    client.setInsecure();
    HTTPClient http;

    http.begin(
        client,
        String(SERVER_URL) + "/api/irrigation/data"
    );
    http.setTimeout(5000);
    addApiHeaders(http);

    int statusCode = http.POST(payload);
    http.end();

    Serial.printf(
        "Irrigation POST response: %d\n",
        statusCode
    );

    return statusCode >= 200 && statusCode < 300;
}

void drainSendQueue() {
    while (sendQueueCount > 0) {
        String payload = sendQueue[sendQueueHead];

        if (!postPayload(payload)) {
            return;
        }

        sendQueueHead = (sendQueueHead + 1) % 5;
        sendQueueCount--;
    }
}

void sendSensorData(const SensorReadings& sensorData) {
    String payload = buildPayload(sensorData);

    if (!postPayload(payload)) {
        queuePayload(payload);
        Serial.println("Sensor payload queued.");
        return;
    }

    drainSendQueue();
}

bool readServerStatus() {
    if (WiFi.status() != WL_CONNECTED) {
        serverAvailable = false;
        return false;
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
        serverAvailable = false;
        return false;
    }

    JsonDocument doc;
    DeserializationError error =
        deserializeJson(doc, http.getString());
    http.end();

    if (error) {
        serverAvailable = false;
        return false;
    }

    serverAvailable = true;
    serverPumpOn = doc["pump"] == "ON";
    serverPumpPurpose =
        doc["pump_purpose"] | "FIELD";

    if (!serialModeOverride) {
        if (serverPumpPurpose == "POND") {
            operatingMode = MODE_AQUACULTURE;
        } else {
            operatingMode = MODE_STANDARD;
        }
    }

    return true;
}

void applyLocalPumpLogic() {
    if (readings.floatSwitchDry) {
        setRelay(false);
        return;
    }

    if (readings.rainDetected) {
        setRelay(false);
        return;
    }

    if (operatingMode == MODE_AQUACULTURE) {
        if (readings.pondLevel < 0.0) {
            setRelay(false);
            return;
        }

        if (readings.pondLevel <= 25.0) {
            setRelay(true);
        } else if (readings.pondLevel >= 75.0) {
            setRelay(false);
        }
        return;
    }

    if (readings.endMoisture >= 75.0) {
        setRelay(false);
        return;
    }

    if (
        readings.startMoisture <= 25.0
        || readings.endMoisture <= 25.0
    ) {
        setRelay(true);
    }
}

void applyPumpControl() {
    if (manualPumpOverride) {
        setRelay(manualPumpOn);
        return;
    }

    if (serverAvailable) {
        setRelay(serverPumpOn);
        return;
    }

    applyLocalPumpLogic();
}

void printStatus() {
    Serial.println("\n--- Irrigation Status ---");
    Serial.printf(
        "Mode: %s\n",
        operatingMode == MODE_AQUACULTURE
            ? "AQUACULTURE"
            : "STANDARD"
    );
    Serial.printf(
        "Pump: %s, runtime: %lu sec\n",
        relayOn ? "ON" : "OFF",
        pumpRuntimeSec
    );
    Serial.printf(
        "Soil: start %.1f%%, end %.1f%%\n",
        readings.startMoisture,
        readings.endMoisture
    );
    Serial.printf(
        "Pond: %.1f%%, rain ADC: %d\n",
        readings.pondLevel,
        readings.rainAnalog
    );
    Serial.printf(
        "DHT: %.1f C, %.1f%%\n",
        readings.temperature,
        readings.humidity
    );
    Serial.printf(
        "Theft: %s, dry well: %s, server: %s\n",
        readings.ir1Detected || readings.ir2Detected
            ? "DETECTED"
            : "CLEAR",
        readings.floatSwitchDry ? "DRY" : "OK",
        serverAvailable ? "CONNECTED" : "OFFLINE"
    );
}

void handleSerialCommands() {
    if (!Serial.available()) {
        return;
    }

    String command = Serial.readStringUntil('\n');
    command.trim();
    command.toUpperCase();

    if (command == "MODE STANDARD") {
        operatingMode = MODE_STANDARD;
        serialModeOverride = true;
        manualPumpOverride = false;
        Serial.println("STANDARD mode selected.");
    } else if (command == "MODE AQUACULTURE") {
        operatingMode = MODE_AQUACULTURE;
        serialModeOverride = true;
        manualPumpOverride = false;
        Serial.println("AQUACULTURE mode selected.");
    } else if (command == "PUMP ON") {
        manualPumpOverride = true;
        manualPumpOn = true;
        setRelay(true);
        Serial.println("Manual pump ON.");
    } else if (command == "PUMP OFF") {
        manualPumpOverride = true;
        manualPumpOn = false;
        setRelay(false);
        Serial.println("Manual pump OFF.");
    } else if (command == "PUMP AUTO") {
        manualPumpOverride = false;
        serialModeOverride = false;
        Serial.println("Automatic pump control restored.");
    } else if (command == "STATUS") {
        printStatus();
    } else {
        Serial.println(
            "Commands: MODE STANDARD, MODE AQUACULTURE, "
            "PUMP ON, PUMP OFF, PUMP AUTO, STATUS"
        );
    }
}

void setup() {
    Serial.begin(115200);
    analogReadResolution(12);

    pinMode(SOIL_START_PIN, INPUT);
    pinMode(SOIL_END_PIN, INPUT);
    pinMode(IR_1_PIN, INPUT);
    pinMode(IR_2_PIN, INPUT);
    pinMode(RELAY_PIN, OUTPUT);
    pinMode(BUZZER_PIN, OUTPUT);
    pinMode(ULTRASONIC_TRIG_PIN, OUTPUT);
    pinMode(ULTRASONIC_ECHO_PIN, INPUT);
    pinMode(FLOAT_SWITCH_PIN, INPUT_PULLUP);
    pinMode(RAIN_PIN, INPUT);

    dht.begin();
    setRelay(false);
    setBuzzer(false);
    playStartupBuzzer();

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    ensureWiFi();
}

void loop() {
    ensureWiFi();
    syncNtp();
    handleSerialCommands();

    readings = readSensors();

    bool theftDetected =
        readings.ir1Detected || readings.ir2Detected;
    setBuzzer(theftDetected || readings.floatSwitchDry);

    if (relayOn) {
        pumpRuntimeSec =
            (millis() - pumpStartedAt) / 1000UL;
    }

    if (millis() - lastStatusReadAt >= STATUS_INTERVAL_MS) {
        lastStatusReadAt = millis();
        readServerStatus();
    }

    applyPumpControl();

    if (millis() - lastSensorSendAt >= SENSOR_INTERVAL_MS) {
        lastSensorSendAt = millis();
        sendSensorData(readings);
    }

    if (
        WiFi.status() != WL_CONNECTED
        && millis() - lastWifiSuccessAt >= WIFI_WATCHDOG_MS
    ) {
        WiFi.disconnect();
        lastWifiAttemptAt = 0;
        ensureWiFi();
    }

    delay(20);
}
