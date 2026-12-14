
import asyncio
from bleak import BleakScanner

TARGETS = {
    "Nano-ESP32-Config",
    "ESP32-S3-02-Config",
}


async def main():
    print("Searching for your ESP32 devices for 20 seconds...\n")

    devices = await BleakScanner.discover(timeout=20)

    found = set()

    for device in devices:
        if device.name in TARGETS:
            print(f"Found: {device.name}")
            print(f"Address: {device.address}")
            print("-" * 40)
            found.add(device.name)

    missing = TARGETS - found

    if missing:
        print("Devices not found:")
        for name in sorted(missing):
            print(f"- {name}")

    print("\nScan complete.")


if __name__ == "__main__":
    asyncio.run(main())
