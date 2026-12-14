import json
import os

import paho.mqtt.client as mqtt
from dotenv import load_dotenv

load_dotenv()

# MQTT connection settings
MQTT_BROKER = os.getenv("MQTT_BROKER")
MQTT_PORT = int(os.getenv("MQTT_PORT", "1883"))
MQTT_USERNAME = os.getenv("MQTT_USERNAME")
MQTT_PASSWORD = os.getenv("MQTT_PASSWORD")

if not MQTT_BROKER or not MQTT_USERNAME or not MQTT_PASSWORD:
    raise RuntimeError(
        "MQTT_BROKER, MQTT_USERNAME, or MQTT_PASSWORD is missing from the .env file."
    )

# Subscribe to both ESP32 devices
MQTT_TOPICS = [
    ("device/nano-esp32-01/telemetry", 0),
    ("device/esp32-s3-02/telemetry", 0),
]


def on_connect(client, userdata, flags, reason_code, properties):
    if reason_code == 0:
        print("Connected to MQTT broker")

        for topic, qos in MQTT_TOPICS:
            client.subscribe(topic, qos)
            print(f"Subscribed to: {topic}")
    else:
        print(f"MQTT connection failed: {reason_code}")


def on_message(client, userdata, message):
    print("\n--- MQTT message received ---")

    try:
        payload = json.loads(message.payload.decode("utf-8"))

        device_id = payload.get("DeviceId", "Unknown")
        value = payload.get("Value", "Unknown")
        measured_at = payload.get("MeasuredAtUTC", "Unknown")
        unit = payload.get("Unit", "")

        print(f"Topic:       {message.topic}")
        print(f"Device ID:   {device_id}")
        print(f"Value:       {value} {unit}")
        print(f"Measured at: {measured_at}")

    except (json.JSONDecodeError, UnicodeDecodeError):
        print("Invalid JSON or text encoding:")
        print(message.payload.decode("utf-8", errors="replace"))


client = mqtt.Client(
    mqtt.CallbackAPIVersion.VERSION2,
    client_id="mqtt-consumer",
)

client.username_pw_set(MQTT_USERNAME, MQTT_PASSWORD)
client.on_connect = on_connect
client.on_message = on_message

print("Connecting to MQTT broker...")
print(f"Broker: {MQTT_BROKER}:{MQTT_PORT}")

client.connect(MQTT_BROKER, MQTT_PORT, 60)

print("Waiting for MQTT messages...")
client.loop_forever()
