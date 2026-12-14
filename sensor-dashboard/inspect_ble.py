
import asyncio
from bleak import BleakScanner, BleakClient

TARGETS = {
    "Nano-ESP32-Config",
    "ESP32-S3-02-Config",
}


async def main():
    print("Searching for ESP32 devices...\n")
    devices = await BleakScanner.discover(timeout=15)

    targets = [
        device for device in devices
        if device.name in TARGETS
    ]

    if not targets:
        print("No target devices found.")
        return

    for device in targets:
        print(f"\nConnecting to {device.name} ({device.address})")

        try:
            async with BleakClient(device) as client:
                print(f"Connected: {client.is_connected}")

                services = client.services

                for service in services:
                    print(f"\nService UUID: {service.uuid}")

                    for char in service.characteristics:
                        print(f"  Characteristic UUID: {char.uuid}")
                        print(f"  Properties: {', '.join(char.properties)}")

                        if "read" in char.properties:
                            try:
                                value = await client.read_gatt_char(char.uuid)
                                print(f"  Read value: {value!r}")
                            except Exception as exc:
                                print(f"  Read failed: {exc}")

        except Exception as exc:
            print(f"Connection failed: {exc}")


if __name__ == "__main__":
    asyncio.run(main())
