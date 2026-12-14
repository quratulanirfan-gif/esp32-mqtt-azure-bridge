#include "ble_config.h"
#include "secrets.h"

#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <Preferences.h>
#include <math.h>

namespace BleConfig {

namespace {

constexpr char DEVICE_NAME[] = "Nano-ESP32-Config";

constexpr char SERVICE_UUID[] =
    "7b8e0001-1234-5678-1234-56789abcdef0";

constexpr char CONFIG_UUID[] =
    "7b8e0002-1234-5678-1234-56789abcdef0";

constexpr char SENSOR_UUID[] =
    "7b8e0003-1234-5678-1234-56789abcdef0";

BLEServer* server = nullptr;
BLECharacteristic* configCharacteristic = nullptr;
BLECharacteristic* sensorCharacteristic = nullptr;

Settings settings;
Preferences preferences;

bool saveSettings() {
    if (!preferences.begin("ble-config", false)) {
        Serial.println("ERROR: Could not open settings storage.");
        return false;
    }

    preferences.putString("deviceId", settings.deviceId);
    preferences.putString("wifiSsid", settings.wifiSsid);
    preferences.putString("wifiPassword", settings.wifiPassword);
    preferences.putString("mqttHost", settings.mqttHost);
    preferences.putUShort("mqttPort", settings.mqttPort);
    preferences.putString("mqttTopic", settings.mqttTopic);
    preferences.putString("mqttUsername", settings.mqttUsername);
    preferences.putString("mqttPassword", settings.mqttPassword);

    preferences.end();
    return true;
}

bool loadSettings() {
    if (!preferences.begin("ble-config", true)) {
        return false;
    }

    if (!preferences.isKey("deviceId")) {
        preferences.end();
        return false;
    }

    settings.deviceId = preferences.getString(
        "deviceId", settings.deviceId);
    settings.wifiSsid = preferences.getString(
        "wifiSsid", settings.wifiSsid);
    settings.wifiPassword = preferences.getString(
        "wifiPassword", settings.wifiPassword);
    settings.mqttHost = preferences.getString(
        "mqttHost", settings.mqttHost);
    settings.mqttPort = preferences.getUShort(
        "mqttPort", settings.mqttPort);
    settings.mqttTopic = preferences.getString(
        "mqttTopic", settings.mqttTopic);
    settings.mqttUsername = preferences.getString(
        "mqttUsername", settings.mqttUsername);
    settings.mqttPassword = preferences.getString(
        "mqttPassword", settings.mqttPassword);

    preferences.end();
    return true;
}

bool updateString(
    JsonObjectConst json,
    const char* key,
    String& destination
) {
    if (!json[key].is<const char*>()) {
        return false;
    }

    const char* value = json[key].as<const char*>();

    if (value == nullptr) {
        return false;
    }

    String newValue = value;

    if (newValue == destination) {
        return false;
    }

    destination = newValue;
    return true;
}

class ConfigCallbacks : public BLECharacteristicCallbacks {
    void onWrite(BLECharacteristic* characteristic) override {
        std::string rawValue = characteristic->getValue();
        String value(rawValue.c_str());

        JsonDocument document;

        if (deserializeJson(document, value)) {
            Serial.println("BLE configuration rejected: invalid JSON.");
            return;
        }

        JsonObjectConst json = document.as<JsonObjectConst>();
        bool changed = false;

        changed |= updateString(json, "deviceId", settings.deviceId);
        changed |= updateString(json, "wifiSsid", settings.wifiSsid);
        changed |= updateString(json, "mqttHost", settings.mqttHost);
        changed |= updateString(json, "mqttTopic", settings.mqttTopic);
        changed |= updateString(json, "mqttUsername", settings.mqttUsername);

        if (json["mqttPort"].is<uint16_t>()) {
            uint16_t port = json["mqttPort"].as<uint16_t>();

            if (port > 0 && port != settings.mqttPort) {
                settings.mqttPort = port;
                changed = true;
            }
        }

        if (json["wifiPassword"].is<const char*>()) {
            const char* password =
                json["wifiPassword"].as<const char*>();

            if (password != nullptr && password[0] != '\0') {
                String newPassword = password;

                if (newPassword != settings.wifiPassword) {
                    settings.wifiPassword = newPassword;
                    changed = true;
                }
            }
        }

        if (json["mqttPassword"].is<const char*>()) {
            const char* password =
                json["mqttPassword"].as<const char*>();

            if (password != nullptr && password[0] != '\0') {
                String newPassword = password;

                if (newPassword != settings.mqttPassword) {
                    settings.mqttPassword = newPassword;
                    changed = true;
                }
            }
        }

        if (changed) {
            Serial.println(
                saveSettings()
                    ? "BLE configuration saved successfully."
                    : "ERROR: Failed to save BLE configuration."
            );
        } else {
            Serial.println("BLE configuration contained no changes.");
        }
    }
};

class ServerCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer* connectedServer) override {
        Serial.println("BLE client connected.");
    }

    void onDisconnect(BLEServer* disconnectedServer) override {
        Serial.println("BLE client disconnected.");
        if (disconnectedServer != nullptr) {
            BLEDevice::startAdvertising();
            Serial.println("BLE advertising restarted.");
        }
    }
};

ConfigCallbacks configCallbacks;
ServerCallbacks serverCallbacks;

} // namespace

bool begin() {
    settings.deviceId = "nano-esp32-01";
    settings.wifiSsid = WIFI_SSID;
    settings.wifiPassword = WIFI_PASSWORD;
    settings.mqttHost = MQTT_BROKER;
    settings.mqttPort = 1883;
    settings.mqttTopic = "device/nano-esp32-01/telemetry";
    settings.mqttUsername = "nano-esp32-01";
    settings.mqttPassword = MQTT_PASSWORD;

    if (loadSettings()) {
        Serial.println("Saved BLE configuration loaded.");
    } else {
        Serial.println("Using default BLE configuration.");
    }

    Serial.println("Starting BLE service...");

    BLEDevice::init(DEVICE_NAME);

    server = BLEDevice::createServer();
    server->setCallbacks(&serverCallbacks);

    BLEService* service = server->createService(SERVICE_UUID);

    configCharacteristic = service->createCharacteristic(
        CONFIG_UUID,
        BLECharacteristic::PROPERTY_READ |
        BLECharacteristic::PROPERTY_WRITE
    );

    configCharacteristic->setCallbacks(&configCallbacks);

    // Sensor characteristic for the Python dashboard.
    sensorCharacteristic = service->createCharacteristic(
        SENSOR_UUID,
        BLECharacteristic::PROPERTY_READ
    );

    JsonDocument initialDocument;
    initialDocument["deviceId"] = settings.deviceId;
    initialDocument["temperature"] = nullptr;
    initialDocument["humidity"] = nullptr;
    initialDocument["temperatureUnit"] = "°C";
    initialDocument["humidityUnit"] = "%";

    String initialJson;
    serializeJson(initialDocument, initialJson);
    sensorCharacteristic->setValue(initialJson.c_str());

    // Keep the existing settings-read behavior.
    JsonDocument configDocument;
    configDocument["deviceId"] = settings.deviceId;
    configDocument["wifiSsid"] = settings.wifiSsid;
    configDocument["wifiPasswordConfigured"] =
        !settings.wifiPassword.isEmpty();
    configDocument["mqttHost"] = settings.mqttHost;
    configDocument["mqttPort"] = settings.mqttPort;
    configDocument["mqttTopic"] = settings.mqttTopic;
    configDocument["mqttUsername"] = settings.mqttUsername;
    configDocument["mqttPasswordConfigured"] =
        !settings.mqttPassword.isEmpty();

    String configJson;
    serializeJson(configDocument, configJson);
    configCharacteristic->setValue(configJson.c_str());

    service->start();

    BLEAdvertising* advertising = BLEDevice::getAdvertising();
    advertising->addServiceUUID(SERVICE_UUID);
    advertising->setScanResponse(true);

    BLEDevice::startAdvertising();

    Serial.println("BLE service started.");
    Serial.print("BLE device name: ");
    Serial.println(DEVICE_NAME);

    return true;
}

void update() {
    // No additional periodic BLE processing is required.
}

void updateSensorData(float temperature, float humidity) {
    if (sensorCharacteristic == nullptr) {
        return;
    }

    JsonDocument document;

    document["deviceId"] = settings.deviceId;

    if (isnan(temperature)) {
        document["temperature"] = nullptr;
    } else {
        document["temperature"] = temperature;
    }

    if (isnan(humidity)) {
        document["humidity"] = nullptr;
    } else {
        document["humidity"] = humidity;
    }

    document["temperatureUnit"] = "°C";
    document["humidityUnit"] = "%";

    String json;
    serializeJson(document, json);

    sensorCharacteristic->setValue(json.c_str());
}

Settings getSettings() {
    return settings;
}

} // namespace BleConfig
