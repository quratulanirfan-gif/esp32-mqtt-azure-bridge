
#include "ble_config.h"
#include "secrets.h"

#include <NimBLEDevice.h>
#include <Preferences.h>
#include <ArduinoJson.h>

namespace BleConfig {
namespace {

constexpr char DEVICE_NAME[] = "ESP32-S3-02-Config";

constexpr char SERVICE_UUID[] =
    "7b8e0001-1234-5678-1234-56789abcdef0";

constexpr char CONFIG_UUID[] =
    "7b8e0002-1234-5678-1234-56789abcdef0";

constexpr char SENSOR_UUID[] =
    "7b8e0003-1234-5678-1234-56789abcdef0";

NimBLEServer* server = nullptr;
NimBLECharacteristic* configCharacteristic = nullptr;
NimBLECharacteristic* sensorCharacteristic = nullptr;

Preferences preferences;
Settings settings;

volatile bool configChanged = false;

float latestTemperature = NAN;
float latestHumidity = NAN;

void loadSettings() {
    if (!preferences.begin("ble-config", true)) {
        Serial.println("Could not open BLE settings.");
        return;
    }

    settings.deviceId = preferences.getString("deviceId", settings.deviceId);
    settings.wifiSsid = preferences.getString("wifiSsid", settings.wifiSsid);
    settings.wifiPassword = preferences.getString("wifiPass", settings.wifiPassword);
    settings.mqttHost = preferences.getString("mqttHost", settings.mqttHost);
    settings.mqttPort = preferences.getUShort("mqttPort", settings.mqttPort);
    settings.mqttTopic = preferences.getString("mqttTopic", settings.mqttTopic);
    settings.mqttUsername = preferences.getString("mqttUser", settings.mqttUsername);
    settings.mqttPassword = preferences.getString("mqttPass", settings.mqttPassword);

    preferences.end();
    Serial.println("BLE settings loaded.");
}

bool saveSettings() {
    if (!preferences.begin("ble-config", false)) {
        Serial.println("Could not open BLE settings for writing.");
        return false;
    }

    bool ok = true;
    ok &= preferences.putString("deviceId", settings.deviceId) > 0;
    ok &= preferences.putString("wifiSsid", settings.wifiSsid) > 0;
    ok &= preferences.putString("wifiPass", settings.wifiPassword) > 0;
    ok &= preferences.putString("mqttHost", settings.mqttHost) > 0;
    ok &= preferences.putUShort("mqttPort", settings.mqttPort) > 0;
    ok &= preferences.putString("mqttTopic", settings.mqttTopic) > 0;
    ok &= preferences.putString("mqttUser", settings.mqttUsername) > 0;
    ok &= preferences.putString("mqttPass", settings.mqttPassword) > 0;

    preferences.end();
    return ok;
}

std::string createSettingsJson() {
    JsonDocument document;

    document["deviceId"] = settings.deviceId;
    document["wifiSsid"] = settings.wifiSsid;
    document["wifiPasswordConfigured"] = !settings.wifiPassword.isEmpty();
    document["mqttHost"] = settings.mqttHost;
    document["mqttPort"] = settings.mqttPort;
    document["mqttTopic"] = settings.mqttTopic;
    document["mqttUsername"] = settings.mqttUsername;
    document["mqttPasswordConfigured"] = !settings.mqttPassword.isEmpty();

    std::string output;
    serializeJson(document, output);
    return output;
}

std::string createSensorJson() {
    JsonDocument document;

    document["deviceId"] = settings.deviceId;
    if (!isnan(latestTemperature)) {
        document["temperature"] = latestTemperature;
    } else {
        document["temperature"] = nullptr;
    }

    if (!isnan(latestHumidity)) {
        document["humidity"] = latestHumidity;
    } else {
        document["humidity"] = nullptr;
    }

    document["temperatureUnit"] = "°C";
    document["humidityUnit"] = "%";

    std::string output;
    serializeJson(document, output);
    return output;
}

class ConfigCallbacks : public NimBLECharacteristicCallbacks {
public:
    void onRead(
        NimBLECharacteristic* characteristic,
        NimBLEConnInfo& connInfo) override {
        characteristic->setValue(createSettingsJson());
    }

    void onWrite(
        NimBLECharacteristic* characteristic,
        NimBLEConnInfo& connInfo) override {

        std::string value = characteristic->getValue();
        JsonDocument document;

        if (deserializeJson(document, value)) {
            Serial.println("BLE write rejected: invalid JSON.");
            return;
        }

        Settings previous = settings;

        if (document["deviceId"].is<const char*>()) {
            String v = document["deviceId"].as<String>();
            if (!v.isEmpty()) settings.deviceId = v;
        }

        if (document["wifiSsid"].is<const char*>()) {
            String v = document["wifiSsid"].as<String>();
            if (!v.isEmpty()) settings.wifiSsid = v;
        }

        if (document["wifiPassword"].is<const char*>()) {
            String v = document["wifiPassword"].as<String>();
            if (!v.isEmpty()) settings.wifiPassword = v;
        }

        if (document["mqttHost"].is<const char*>()) {
            String v = document["mqttHost"].as<String>();
            if (!v.isEmpty()) settings.mqttHost = v;
        }

        if (document["mqttPort"].is<unsigned int>()) {
            unsigned int port = document["mqttPort"].as<unsigned int>();
            if (port >= 1 && port <= 65535) {
                settings.mqttPort = static_cast<uint16_t>(port);
            }
        }

        if (document["mqttTopic"].is<const char*>()) {
            String v = document["mqttTopic"].as<String>();
            if (!v.isEmpty()) settings.mqttTopic = v;
        }

        if (document["mqttUsername"].is<const char*>()) {
            settings.mqttUsername = document["mqttUsername"].as<String>();
        }

        if (document["mqttPassword"].is<const char*>()) {
            String v = document["mqttPassword"].as<String>();
            if (!v.isEmpty()) settings.mqttPassword = v;
        }

        if (settings.deviceId.isEmpty() ||
            settings.wifiSsid.isEmpty() ||
            settings.mqttHost.isEmpty() ||
            settings.mqttTopic.isEmpty()) {
            settings = previous;
            Serial.println("BLE configuration rejected: required field missing.");
            return;
        }

        if (!saveSettings()) {
            settings = previous;
            Serial.println("Failed to save BLE settings.");
            return;
        }

        configChanged = true;
        Serial.println("BLE settings saved successfully.");
    }
};

class ServerCallbacks : public NimBLEServerCallbacks {
public:
    void onConnect(
        NimBLEServer* connectedServer,
        NimBLEConnInfo& connInfo) override {
        Serial.println("BLE client connected.");
    }

    void onDisconnect(
        NimBLEServer* disconnectedServer,
        NimBLEConnInfo& connInfo,
        int reason) override {
        Serial.println("BLE client disconnected.");
        NimBLEDevice::startAdvertising();
    }
};

ConfigCallbacks configCallbacks;
ServerCallbacks serverCallbacks;

} // namespace

bool begin() {
    settings.deviceId = "qurat-esp32-s3-02";
    settings.wifiSsid = WIFI_SSID;
    settings.wifiPassword = WIFI_PASSWORD;
    settings.mqttHost = MQTT_BROKER;
    settings.mqttPort = 1883;
    settings.mqttTopic = "device/esp32-s3-02/telemetry";
    settings.mqttUsername = "esp32-s3-02";
    settings.mqttPassword = MQTT_PASSWORD;

    loadSettings();

    NimBLEDevice::init(DEVICE_NAME);

    server = NimBLEDevice::createServer();
    server->setCallbacks(&serverCallbacks);

    NimBLEService* service = server->createService(SERVICE_UUID);

    configCharacteristic = service->createCharacteristic(
        CONFIG_UUID,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE
    );
    configCharacteristic->setValue(createSettingsJson());
    configCharacteristic->setCallbacks(&configCallbacks);

    sensorCharacteristic = service->createCharacteristic(
        SENSOR_UUID,
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::NOTIFY
    );
    sensorCharacteristic->setValue(createSensorJson());

    service->start();

    NimBLEAdvertising* advertising = NimBLEDevice::getAdvertising();
    advertising->setName(DEVICE_NAME);
    advertising->addServiceUUID(SERVICE_UUID);
    advertising->start();

    Serial.println("BLE configuration and sensor services started.");
    Serial.println("Waiting for BLE client...");
    return true;
}

void update() {
    // Configuration writes are applied by main.cpp.
}

Settings getSettings() {
    return settings;
}

bool takeConfigChanged() {
    if (!configChanged) return false;
    configChanged = false;
    return true;
}

void updateSensorData(float temperature, float humidity) {
    latestTemperature = temperature;
    latestHumidity = humidity;

    if (sensorCharacteristic != nullptr) {
        sensorCharacteristic->setValue(createSensorJson());
        sensorCharacteristic->notify();
    }
}

} // namespace BleConfig
