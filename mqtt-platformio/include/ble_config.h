#pragma once

#include <Arduino.h>

namespace BleConfig {

struct Settings {
    String deviceId;
    String wifiSsid;
    String wifiPassword;

    String mqttHost;
    uint16_t mqttPort = 1883;
    String mqttTopic;
    String mqttUsername;
    String mqttPassword;
};

bool begin();
void update();

Settings getSettings();

// Publish current sensor readings over BLE.
void updateSensorData(float temperature, float humidity);

} // namespace BleConfig
