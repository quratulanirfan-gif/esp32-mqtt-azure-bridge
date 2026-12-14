#include <Arduino.h>
#include "secrets.h"
#include "ble_config.h"

#include <WiFi.h>
#include <DHT.h>
#include <ESP32MQTTClient.h>
#include <esp_idf_version.h>
#include <math.h>
#include <atomic>
#include <time.h>

// =========================
// SENSOR
// =========================

namespace Sensor {

constexpr uint8_t DHT_PIN = D2;
constexpr uint8_t DHT_TYPE = DHT11;

DHT dht(DHT_PIN, DHT_TYPE);

float getTemperature() {
    return dht.readTemperature();
}

float getHumidity() {
    return dht.readHumidity();
}

void initSensor() {
    Serial.println("Starting DHT11...");
    dht.begin();
    delay(1000);
    Serial.println("DHT11 initialized.");
}

} // namespace Sensor


// =========================
// WI-FI
// =========================

void initWifi() {
    BleConfig::Settings settings = BleConfig::getSettings();

    Serial.println();
    Serial.println("Starting Wi-Fi...");
    Serial.print("Connecting to: ");
    Serial.println(settings.wifiSsid);

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    WiFi.begin(
        settings.wifiSsid.c_str(),
        settings.wifiPassword.c_str()
    );

    unsigned long startTime = millis();

    while (WiFi.status() != WL_CONNECTED &&
           millis() - startTime < 15000) {
        delay(500);
        Serial.print(".");
    }

    Serial.println();

    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("Wi-Fi connected!");

        Serial.print("ESP32 IP address: ");
        Serial.println(WiFi.localIP());

        Serial.print("Signal strength RSSI: ");
        Serial.println(WiFi.RSSI());

        configTime(0, 0, "pool.ntp.org", "time.google.com");
        Serial.println("UTC time synchronization requested.");
    } else {
        Serial.println("Wi-Fi connection FAILED!");
        Serial.print("Wi-Fi status: ");
        Serial.println(WiFi.status());
    }
}


// =========================
// MQTT
// =========================

namespace Mqtt {

std::atomic<bool> sending{true};

constexpr unsigned long PUBLISH_INTERVAL = 5000;
unsigned long lastPublishTime = 0;

ESP32MQTTClient mqttClient;

bool getUtcTimestamp(char* buffer, size_t size) {
    time_t now;
    time(&now);

    if (now < 1760000000) {
        return false;
    }

    struct tm utcTime;
    gmtime_r(&now, &utcTime);

    return strftime(
        buffer,
        size,
        "%Y-%m-%dT%H:%M:%SZ",
        &utcTime
    ) > 0;
}

void initMqtt() {
    BleConfig::Settings settings = BleConfig::getSettings();

    Serial.println();
    Serial.println("Starting MQTT...");
    Serial.print("Broker: ");
    Serial.println(settings.mqttHost);
    Serial.print("Port: ");
    Serial.println(settings.mqttPort);

    mqttClient.setURL(
        settings.mqttHost.c_str(),
        settings.mqttPort,
        settings.mqttUsername.c_str(),
        settings.mqttPassword.c_str()
    );

    mqttClient.setMqttClientName(
        settings.mqttUsername.c_str()
    );

    mqttClient.loopStart();

    Serial.println("MQTT client started.");
}

void publishMqttMessage() {
    if (!sending.load() || !mqttClient.isConnected()) {
        return;
    }

    unsigned long currentTime = millis();

    if (currentTime - lastPublishTime < PUBLISH_INTERVAL) {
        return;
    }

    lastPublishTime = currentTime;

    BleConfig::Settings settings = BleConfig::getSettings();

    float temperature = Sensor::getTemperature();
    float humidity = Sensor::getHumidity();

    if (isnan(temperature) || isnan(humidity)) {
        Serial.println("ERROR: Failed to read DHT11.");
        return;
    }

    // Update sensor values exposed through BLE.
    BleConfig::updateSensorData(temperature, humidity);

    char payload[256];

    // Publish temperature.
    String temperatureId = settings.deviceId + "-temperature";

    snprintf(
        payload,
        sizeof(payload),
        "{\"deviceId\":\"%s\",\"value\":%.1f,\"unit\":\"°C\"}",
        temperatureId.c_str(),
        temperature
    );

    mqttClient.publish(
        settings.mqttTopic.c_str(),
        payload,
        0,
        false
    );

    Serial.print("Published temperature: ");
    Serial.println(payload);

    // Publish humidity.
    String humidityId = settings.deviceId + "-humidity";

    snprintf(
        payload,
        sizeof(payload),
        "{\"deviceId\":\"%s\",\"value\":%.1f,\"unit\":\"%%\"}",
        humidityId.c_str(),
        humidity
    );

    mqttClient.publish(
        settings.mqttTopic.c_str(),
        payload,
        0,
        false
    );

    Serial.print("Published humidity: ");
    Serial.println(payload);
}

} // namespace Mqtt


// =========================
// MQTT CALLBACK
// =========================

void onMqttConnect(esp_mqtt_client_handle_t client) {
    Serial.println();
    Serial.println("MQTT CONNECTED!");
}

#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 0, 0)

esp_err_t handleMQTT(esp_mqtt_event_handle_t event) {
    Mqtt::mqttClient.onEventCallback(event);
    return ESP_OK;
}

#else

void handleMQTT(
    void *handlerArgs,
    esp_event_base_t base,
    int32_t eventId,
    void *eventData
) {
    auto event = static_cast<esp_mqtt_event_handle_t>(eventData);
    Mqtt::mqttClient.onEventCallback(event);
}

#endif


// =========================
// SETUP
// =========================

void setup() {
    Serial.begin(115200);
    delay(2000);

    Serial.println();
    Serial.println("==============================");
    Serial.println("Arduino Nano ESP32 MQTT + BLE");
    Serial.println("==============================");

    Sensor::initSensor();

    // Start BLE configuration and sensor service.
    if (!BleConfig::begin()) {
        Serial.println("ERROR: BLE initialization failed.");
    } else {
        Serial.println("BLE service initialized.");
    }

    initWifi();
    Mqtt::initMqtt();

    Serial.println();
    Serial.println("Setup finished.");
}


// =========================
// LOOP
// =========================

void loop() {
    static unsigned long lastWifiCheck = 0;
    unsigned long now = millis();

    // Check Wi-Fi connection.
    if (now - lastWifiCheck >= 5000) {
        lastWifiCheck = now;

        if (WiFi.status() != WL_CONNECTED) {
            Serial.println("Wi-Fi disconnected. Reconnecting...");
            WiFi.reconnect();
        }
    }

    // Maintain BLE configuration service.
    BleConfig::update();

    // Publish MQTT data and update BLE sensor values.
    Mqtt::publishMqttMessage();

    delay(10);
}
