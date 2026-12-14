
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
bool takeConfigChanged();

// New: publish sensor readings through BLE.
void updateSensorData(float temperature, float humidity);


} // namespace BleConfig