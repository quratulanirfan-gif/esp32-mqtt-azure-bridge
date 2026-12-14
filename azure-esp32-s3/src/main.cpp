
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <DHT.h>
#include <math.h>
#include <cstring>

#include "ble_config.h"

// ---------- DHT11 ----------
#define DHTPIN 4
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);

// ---------- Network clients ----------
WiFiClient wifiClient;
PubSubClient client(wifiClient);

// ---------- Timers ----------
unsigned long lastPublish = 0;
const unsigned long PUBLISH_INTERVAL = 10000;

// ---------- Current configuration ----------
BleConfig::Settings currentSettings;

// ---------- Wi-Fi ----------
bool connectWiFi() {
    if (currentSettings.wifiSsid.isEmpty()) {
        Serial.println("Wi-Fi SSID is empty.");
        return false;
    }

    Serial.print("Connecting to configured Wi-Fi: ");
    Serial.println(currentSettings.wifiSsid);

    WiFi.mode(WIFI_STA);

    WiFi.begin(
        currentSettings.wifiSsid.c_str(),
        currentSettings.wifiPassword.c_str()
    );

    const unsigned long startTime = millis();

    while (WiFi.status() != WL_CONNECTED &&
           millis() - startTime < 20000) {
        delay(250);
        Serial.print(".");
    }

    Serial.println();

    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("Wi-Fi connection failed or timed out.");
        return false;
    }

    Serial.println("Wi-Fi connected.");
    Serial.print("ESP32 IP address: ");
    Serial.println(WiFi.localIP());

    return true;
}

// ---------- MQTT configuration ----------
void configureMQTT() {
    client.setServer(
        currentSettings.mqttHost.c_str(),
        currentSettings.mqttPort
    );
}

// ---------- MQTT connection ----------
bool connectMQTT() {
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }

    if (currentSettings.mqttHost.isEmpty()) {
        Serial.println("MQTT host is empty.");
        return false;
    }

    Serial.print("Connecting to MQTT broker: ");
    Serial.println(currentSettings.mqttHost);

    String clientId = currentSettings.deviceId + "-";
    clientId += String(
        static_cast<uint32_t>(ESP.getEfuseMac()),
        HEX
    );

    bool connected;

    if (currentSettings.mqttUsername.isEmpty()) {
        connected = client.connect(clientId.c_str());
    } else {
        connected = client.connect(
            clientId.c_str(),
            currentSettings.mqttUsername.c_str(),
            currentSettings.mqttPassword.c_str()
        );
    }

    if (connected) {
        Serial.println("MQTT connected.");
        return true;
    }

    Serial.print("MQTT connection failed. State: ");
    Serial.println(client.state());

    return false;
}

// ---------- Apply new BLE configuration ----------
void applyConfiguration() {
    currentSettings = BleConfig::getSettings();

    client.disconnect();
    WiFi.disconnect();

    configureMQTT();

    if (!connectWiFi()) {
        Serial.println(
            "Configuration saved, but Wi-Fi is not connected. "
            "The device will retry."
        );
        return;
    }

    connectMQTT();
}

// ---------- Publish telemetry to MQTT ----------
bool publishMeasurement(float value, const char* unit) {
    if (!client.connected()) {
        return false;
    }

    String sensorId = currentSettings.deviceId;

    if (strcmp(unit, "°C") == 0) {
        sensorId += "-temperature";
    } else if (strcmp(unit, "%") == 0) {
        sensorId += "-humidity";
    }

    JsonDocument document;

    document["deviceId"] = sensorId;
    document["value"] = value;
    document["unit"] = unit;

    String payload;
    serializeJson(document, payload);

    bool success = client.publish(
        currentSettings.mqttTopic.c_str(),
        payload.c_str()
    );

    if (success) {
        Serial.print("Published to ");
        Serial.print(currentSettings.mqttTopic);
        Serial.print(": ");
        Serial.println(payload);
    } else {
        Serial.println("Failed to publish telemetry.");
    }

    return success;
}

// ---------- Setup ----------
void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println();
    Serial.println("==============================");
    Serial.println("ESP32-S3 DHT11 MQTT + BLE");
    Serial.println("==============================");

    dht.begin();
    Serial.println("DHT11 initialized.");

    Serial.println("Starting BLE configuration and sensor service...");

    if (!BleConfig::begin()) {
        Serial.println("BLE initialization failed.");
    } else {
        Serial.println("BLE service started.");
    }

    currentSettings = BleConfig::getSettings();

    configureMQTT();

    if (connectWiFi()) {
        connectMQTT();
    }

    Serial.println("Setup finished.");
}

// ---------- Main loop ----------
void loop() {
    BleConfig::update();

    // Apply configuration received from the BLE app.
    if (BleConfig::takeConfigChanged()) {
        Serial.println("New BLE configuration received.");
        applyConfiguration();
        lastPublish = millis();
    }

    // Retry Wi-Fi periodically.
    static unsigned long lastWiFiRetry = 0;

    if (WiFi.status() != WL_CONNECTED &&
        millis() - lastWiFiRetry >= 5000) {
        lastWiFiRetry = millis();

        if (connectWiFi()) {
            configureMQTT();
            connectMQTT();
        }
    }

    // Retry MQTT periodically.
    static unsigned long lastMQTTRetry = 0;

    if (WiFi.status() == WL_CONNECTED &&
        !client.connected() &&
        millis() - lastMQTTRetry >= 3000) {
        lastMQTTRetry = millis();
        connectMQTT();
    }

    client.loop();

    // Read and publish sensor measurements every 10 seconds.
    unsigned long now = millis();

    if (now - lastPublish >= PUBLISH_INTERVAL) {
        lastPublish = now;

        float humidity = dht.readHumidity();
        float temperature = dht.readTemperature();

        if (isnan(humidity) || isnan(temperature)) {
            Serial.println("Failed to read from DHT11 sensor.");
            return;
        }

        Serial.print("Temperature: ");
        Serial.print(temperature);
        Serial.println(" °C");

        Serial.print("Humidity: ");
        Serial.print(humidity);
        Serial.println(" %");

        // Make current sensor readings available over BLE.
        BleConfig::updateSensorData(temperature, humidity);

        // Continue publishing the same readings to MQTT.
        publishMeasurement(temperature, "°C");
        publishMeasurement(humidity, "%");
    }
}
