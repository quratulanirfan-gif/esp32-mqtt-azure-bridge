# Individual Project: Wireless Telemetry with ESP32, MQTT, and Azure IoT Hub

## Purpose

This project collects temperature and humidity data from two ESP32 devices, sends the telemetry to a local MQTT broker running on a Raspberry Pi, and forwards it to Azure IoT Hub. Local and cloud-based consumers can display incoming telemetry.

## Architecture

```text
DHT11 + Arduino Nano ESP32 ── Wi-Fi / MQTT ──┐
                                              ├── Mosquitto on Raspberry Pi
DHT11 + ESP32-S3 ─────────── Wi-Fi / MQTT ────┘             │
                                                           ├── Local MQTT consumer
                                                           │
                                                           └── Gateway application
                                                                  │
                                                                  ▼
                                                             Azure IoT Hub
                                                                  │
                                                                  ▼
                                                           Azure consumer
```

The project also includes Bluetooth LE configuration for one ESP32 at a time. The Python dashboard can read sensor data directly over BLE to check the devices.

## Project Components

- `mqtt-platformio/` – PlatformIO project for the Arduino Nano ESP32.
- `azure-esp32-s3/` – PlatformIO project for the ESP32-S3.
- `sensor-dashboard/app.py` – Python desktop dashboard for BLE sensor data.
- `sensor-dashboard/scan_ble.py` – scans for the two ESP32 devices over BLE.
- `sensor-dashboard/inspect_ble.py` – diagnostic tool for BLE services and characteristics.
- Raspberry Pi – runs the Mosquitto broker and is intended to run the gateway and consumer applications for the assignment.

## ESP32 Devices and Telemetry

Both devices use a DHT11 sensor to measure temperature and humidity. They connect to Wi-Fi and publish telemetry over MQTT to the Raspberry Pi.

Each physical device should have a unique `deviceId`, and MQTT topics should distinguish messages from each device. Telemetry is sent as JSON with at least `deviceId`, `value`, and `unit`.

Example temperature message:

```json
{
  "deviceId": "sensor-01-temperature",
  "value": 22.9,
  "unit": "°C"
}
```

Example humidity message:

```json
{
  "deviceId": "sensor-01-humidity",
  "value": 46.0,
  "unit": "%"
}
```

These are example values only. Check the local firmware configuration for the actual device IDs and topic names.

## Local MQTT on the Raspberry Pi

Mosquitto is used as the local MQTT broker on the Raspberry Pi. The broker address may change when the network or mobile hotspot changes, so use the Raspberry Pi's current IP address.

Example command for displaying device messages in a terminal:

```bash
mosquitto_sub -h <RASPBERRY_PI_IP> -p 1883 -u <MQTT_USERNAME> -P '<MQTT_PASSWORD>' -t 'device/#' -v
```

Replace the placeholders with local settings. Make sure the topic filter matches the topics used by the firmware.

## Gateway and Azure IoT Hub

The gateway application is intended to run on the Raspberry Pi and:

1. subscribes to telemetry from both ESP32 devices over local MQTT,
2. forwards incoming messages to Azure IoT Hub,
3. preserves the original `deviceId`, measurement value, and unit, and
4. connects to Azure using the gateway's own registered device identity.

The Azure consumer reads telemetry from Azure IoT Hub and displays incoming messages in real time. Configure the gateway and Azure consumer locally according to the current project code and course materials. Test the Azure functionality end to end before submitting the assignment.

> Note: The course update from October 2026 changed the recommended Azure IoT SDK and shifted the focus toward an edge/gateway solution. Check that the SDK and connection method used match the course materials for your submission.

## BLE and Python Dashboard

Both ESP32 devices advertise over BLE and use the same UUIDs for the shared service. Their device names are different.

| Component | UUID |
|---|---|
| BLE service | `7b8e0001-1234-5678-1234-56789abcdef0` |
| Configuration characteristic | `7b8e0002-1234-5678-1234-56789abcdef0` |
| Sensor characteristic | `7b8e0003-1234-5678-1234-56789abcdef0` |

BLE device names:

- Arduino Nano ESP32: `Nano-ESP32-Config`
- ESP32-S3: `ESP32-S3-02-Config`

The sensor characteristic returns JSON with the fields `deviceId`, `temperature`, `humidity`, `temperatureUnit`, and `humidityUnit`.

### Start the Dashboard on Windows

Open PowerShell in `sensor-dashboard/` and run:

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
python -m pip install bleak
python .\app.py
```

If the virtual environment already exists and `bleak` is installed, activate the environment and run `app.py`.

Use **Scan BLE** in the dashboard to find the devices. Then select a device to read its sensor data over BLE.

### Connect over BLE and Check Sensor Data

1. Start both ESP32 devices and make sure their BLE firmware is running.
2. Start the dashboard with `python .\app.py`.
3. Click **Scan BLE** to search for devices.
4. Select `Nano-ESP32-Config` or `ESP32-S3-02-Config` from the list and connect.
5. Check that the connection status shows BLE is connected and that temperature, humidity, and the timestamp of the latest BLE update are displayed.

Example dashboard during testing:

![ESP32 Sensor Dashboard showing a BLE connection and sensor data](images/ble-dashboard.png)

The screenshot shows the dashboard's BLE status and temperature/humidity cards for both devices. Sensor values vary with the current measurements. Any screenshot captured for submission should reflect an actual run of the current version.

### BLE Diagnostics

Scan for both devices:

```powershell
python .\scan_ble.py
```

Inspect BLE services and readable characteristics:

```powershell
python .\inspect_ble.py
```

These scripts are troubleshooting helpers and are not required to start the main dashboard.

## Configuration and Security

- Do not put Wi-Fi passwords, MQTT passwords, Azure keys, connection strings, or private certificate keys in GitHub.
- Keep local secrets in local configuration files that are ignored by Git. Publish example values only.
- For the MQTT consumer, copy `.env.example` to `.env` and set the broker address and MQTT credentials locally.
- For each PlatformIO project, copy `include/secrets.example.h` to `include/secrets.h` and set the broker address and device credentials locally.
- Handle Azure connection credentials on the gateway and in the Azure consumer, not on the ESP32 devices.
- Do not commit `sensor-dashboard/.venv/` or Python cache files.

## Testing Status

The following has been tested during development:

- Both ESP32 devices were discovered by BLE scanning.
- The Python dashboard displayed temperature and humidity from both the Nano ESP32 and ESP32-S3 over BLE.
- The Nano ESP32 published temperature and humidity messages over MQTT.
- Mosquitto on the Raspberry Pi and local MQTT message reception were tested.

Before submitting the finished solution, verify:

- both ESP32 devices publish as required, using the correct topic and ID structure,
- the gateway forwards telemetry from both devices to Azure IoT Hub and preserves the fields,
- the Azure consumer displays messages from Azure in real time, and
- the complete workflow for reading, changing, saving, and using settings over BLE works. The current sensor dashboard focuses on reading sensor data over BLE; check that the configuration interface also covers all required functionality.

## Explaining the Solution

Be prepared to explain how the ESP32 devices read sensor data and publish MQTT telemetry, how Mosquitto receives messages, how the gateway forwards telemetry to Azure IoT Hub, how the local and Azure-based consumers read data, and how BLE configuration reads, changes, and saves settings.
