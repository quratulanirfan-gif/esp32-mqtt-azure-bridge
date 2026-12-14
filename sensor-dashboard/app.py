
import asyncio
import json
import threading
import tkinter as tk
from tkinter import ttk
from datetime import datetime

from bleak import BleakClient, BleakScanner


# ---------- BLE UUIDs ----------
SERVICE_UUID = "7b8e0001-1234-5678-1234-56789abcdef0"
SENSOR_UUID = "7b8e0003-1234-5678-1234-56789abcdef0"

TARGET_NAMES = {
    "Nano-ESP32-Config",
    "ESP32-S3-02-Config",
}

REFRESH_MS = 3000


class SensorDashboard:
    def __init__(self, root):
        self.root = root
        self.root.title("ESP32 Sensor Dashboard")
        self.root.geometry("900x650")
        self.root.minsize(650, 450)

        self.devices = {}
        self.busy = False
        self.sensor_reading = False

        self.device_var = tk.StringVar()
        self.status_var = tk.StringVar(value="Ready")
        self.sensor_status_var = tk.StringVar(
            value="Press Scan BLE to find an ESP32."
        )
        self.last_updated_var = tk.StringVar(
            value="No sensor data received yet"
        )

        self.sensor_vars = {
            "esp32-01-temperature": tk.StringVar(value="--"),
            "esp32-01-humidity": tk.StringVar(value="--"),
            "esp32-s3-02-temperature": tk.StringVar(value="--"),
            "esp32-s3-02-humidity": tk.StringVar(value="--"),
        }

        self.build_ui()
        self.root.after(1000, self.refresh_dashboard)

    # ---------- UI ----------
    def build_ui(self):
        # Scrollable main window
        container = ttk.Frame(self.root)
        container.pack(fill="both", expand=True)

        self.canvas = tk.Canvas(
            container,
            highlightthickness=0
        )

        scrollbar = ttk.Scrollbar(
            container,
            orient="vertical",
            command=self.canvas.yview
        )

        self.canvas.configure(yscrollcommand=scrollbar.set)

        scrollbar.pack(side="right", fill="y")
        self.canvas.pack(side="left", fill="both", expand=True)

        main = ttk.Frame(self.canvas, padding=14)

        self.canvas_window = self.canvas.create_window(
            (0, 0),
            window=main,
            anchor="nw"
        )

        def update_scroll_region(_event=None):
            self.canvas.configure(
                scrollregion=self.canvas.bbox("all")
            )

        def resize_content(event):
            self.canvas.itemconfigure(
                self.canvas_window,
                width=event.width
            )

        main.bind("<Configure>", update_scroll_region)
        self.canvas.bind("<Configure>", resize_content)

        def mousewheel(event):
            self.canvas.yview_scroll(
                int(-1 * (event.delta / 120)),
                "units"
            )

        self.canvas.bind_all("<MouseWheel>", mousewheel)

        # Dashboard heading
        ttk.Label(
            main,
            text="ESP32 Sensor Dashboard",
            font=("Segoe UI", 18, "bold"),
        ).pack(anchor="w")

        # ---------- Live sensor data ----------
        dashboard = ttk.LabelFrame(
            main,
            text="Live sensor data (BLE)",
            padding=10
        )
        dashboard.pack(fill="x", pady=10)

        ttk.Label(
            dashboard,
            textvariable=self.sensor_status_var,
            wraplength=800,
        ).grid(
            row=0,
            column=0,
            columnspan=2,
            sticky="w",
            pady=(0, 8)
        )

        cards = [
            ("ESP32-01 | Temperature", "esp32-01-temperature", "°C"),
            ("ESP32-01 | Humidity", "esp32-01-humidity", "%"),
            ("ESP32-S3-02 | Temperature", "esp32-s3-02-temperature", "°C"),
            ("ESP32-S3-02 | Humidity", "esp32-s3-02-humidity", "%"),
        ]

        for index, (label, key, unit) in enumerate(cards):
            row, col = divmod(index, 2)

            card = ttk.LabelFrame(
                dashboard,
                text=label,
                padding=16
            )
            card.grid(
                row=row + 1,
                column=col,
                sticky="nsew",
                padx=5,
                pady=5
            )

            ttk.Label(
                card,
                textvariable=self.sensor_vars[key],
                font=("Segoe UI", 24, "bold"),
            ).pack(anchor="center", pady=(5, 0))

            ttk.Label(
                card,
                text=unit,
                font=("Segoe UI", 11),
            ).pack(anchor="center")

        dashboard.columnconfigure(0, weight=1)
        dashboard.columnconfigure(1, weight=1)

        ttk.Label(
            dashboard,
            textvariable=self.last_updated_var,
        ).grid(
            row=3,
            column=0,
            columnspan=2,
            sticky="w",
            pady=(8, 0)
        )

        # ---------- BLE device selection ----------
        device_frame = ttk.LabelFrame(
            main,
            text="BLE device",
            padding=10
        )
        device_frame.pack(fill="x", pady=8)

        self.device_combo = ttk.Combobox(
            device_frame,
            textvariable=self.device_var,
            state="readonly"
        )
        self.device_combo.pack(
            side="left",
            fill="x",
            expand=True,
            padx=(0, 8)
        )

        self.device_combo.bind(
            "<<ComboboxSelected>>",
            self.on_device_selected
        )

        self.scan_button = ttk.Button(
            device_frame,
            text="Scan BLE",
            command=self.scan_devices
        )
        self.scan_button.pack(side="left")

        # ---------- BLE status ----------
        status_frame = ttk.LabelFrame(
            main,
            text="Connection status",
            padding=10
        )
        status_frame.pack(fill="x", pady=8)

        ttk.Label(
            status_frame,
            textvariable=self.status_var,
            wraplength=800
        ).pack(anchor="w")

    # ---------- Periodic BLE sensor reads ----------
    def refresh_dashboard(self):
        selected = self.device_var.get()

        if (
            not self.busy
            and not self.sensor_reading
            and selected in self.devices
        ):
            self.sensor_reading = True
            address = self.devices[selected]

            threading.Thread(
                target=self.sensor_worker,
                args=(address, selected),
                daemon=True
            ).start()

        self.root.after(
            REFRESH_MS,
            self.refresh_dashboard
        )

    def sensor_worker(self, address, device_name):
        try:
            result = asyncio.run(
                self._read_sensor(address)
            )

            self.root.after(
                0,
                lambda data=result, name=device_name:
                    self.update_sensor_values(data, name)
            )

        except Exception as exc:
            message = str(exc)

            self.root.after(
                0,
                lambda msg=message, name=device_name:
                    self.sensor_read_error(msg, name)
            )

        finally:
            self.sensor_reading = False

    async def _read_sensor(self, address):
        async with BleakClient(address, timeout=15) as client:
            if not client.is_connected:
                raise RuntimeError(
                    "Could not connect to ESP32 over BLE."
                )

            raw = await client.read_gatt_char(SENSOR_UUID)

            return json.loads(
                raw.decode("utf-8")
            )

    def update_sensor_values(self, data, device_name):
        temperature = data.get("temperature")
        humidity = data.get("humidity")

        if device_name == "ESP32-S3-02-Config":
            temp_key = "esp32-s3-02-temperature"
            humidity_key = "esp32-s3-02-humidity"
            display_name = "ESP32-S3-02"
        else:
            temp_key = "esp32-01-temperature"
            humidity_key = "esp32-01-humidity"
            display_name = "ESP32-01"

        if temperature is not None:
            self.sensor_vars[temp_key].set(
                f"{float(temperature):.2f}"
            )

        if humidity is not None:
            self.sensor_vars[humidity_key].set(
                f"{float(humidity):.2f}"
            )

        self.sensor_status_var.set(
            f"BLE connected: {display_name} | "
            "Live sensor data received."
        )

        self.status_var.set("Connected via BLE")

        self.last_updated_var.set(
            "Last BLE update: "
            + datetime.now().astimezone().strftime(
                "%Y-%m-%d %H:%M:%S %Z"
            )
        )

    def sensor_read_error(self, message, device_name):
        self.sensor_status_var.set(
            f"BLE sensor read failed for {device_name}: {message}"
        )
        self.status_var.set("BLE sensor read failed")

    def on_device_selected(self, _event=None):
        self.sensor_status_var.set(
            "Device selected. Reading sensor data over BLE..."
        )
        self.status_var.set("Connecting via BLE...")

    # ---------- BLE scanning ----------
    def scan_devices(self):
        if self.busy:
            return

        self.busy = True
        self.scan_button.configure(state="disabled")
        self.status_var.set("Scanning for BLE devices...")

        threading.Thread(
            target=self.scan_worker,
            daemon=True
        ).start()

    def scan_worker(self):
        try:
            devices = asyncio.run(self._scan_devices())

            self.root.after(
                0,
                lambda result=devices: self.show_devices(result)
            )

        except Exception as exc:
            message = str(exc)
            self.root.after(
                0,
                lambda msg=message: self.scan_error(msg)
            )

    async def _scan_devices(self):
        found = await BleakScanner.discover(timeout=10)
        result = {}

        for device in found:
            if device.name in TARGET_NAMES:
                result[device.name] = device.address

        return result

    def show_devices(self, devices):
        self.busy = False
        self.scan_button.configure(state="normal")

        self.devices = devices
        names = sorted(devices.keys())
        self.device_combo["values"] = names

        if names:
            current = self.device_var.get()

            self.device_var.set(
                current if current in names else names[0]
            )

            self.status_var.set(
                f"Found {len(names)} ESP32 device(s)."
            )

            self.sensor_status_var.set(
                "BLE device found. Sensor readings will start automatically."
            )

        else:
            self.device_var.set("")

            self.status_var.set(
                "No target devices found. Check power and BLE."
            )

            self.sensor_status_var.set(
                "No BLE device found. Press Scan BLE and try again."
            )

    def scan_error(self, message):
        self.busy = False
        self.scan_button.configure(state="normal")
        self.status_var.set("BLE scan failed: " + message)


def main():
    root = tk.Tk()
    SensorDashboard(root)
    root.mainloop()


if __name__ == "__main__":
    main()
