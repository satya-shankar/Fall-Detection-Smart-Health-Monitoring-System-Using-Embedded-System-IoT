# ESP32-Based Fall Detection & Smart Health Monitoring System

An ESP32-based embedded and IoT prototype for monitoring selected health and environmental parameters, detecting a possible fall event, and sending status information to the Blynk application.

## Project overview

The firmware in this repository is written for the ESP32 using the Arduino framework. As provided in the current sketch, it integrates:

- MAX30100 pulse oximeter for heart-rate and SpO2 readings
- MPU6050/MPU6500-compatible accelerometer register access for fall-event logic
- AD8232 ECG module
- DHT11 for ambient temperature and humidity
- NTC 10K thermistor divider for an estimated skin/body-temperature channel
- NEO-6M GPS receiver for location data
- 0.96-inch SSD1306 OLED display (I2C, address 0x3C)
- Buzzer for local fall alert
- Blynk for remote dashboard updates and event notifications
- CircuitDigest GeoLinker HTTP upload (enabled in the supplied sketch)

> **Important:** This is an academic prototype, not a certified medical device. Sensor readings and fall alerts are for demonstration/monitoring only and must not be used as a substitute for clinical measurements or emergency services. The NTC channel estimates temperature from the probe and requires calibration.

## Repository contents

| Path | Description |
|---|---|
| `Firmware/Health_Monitor.ino` | Arduino firmware for ESP32 |
| `docs/PIN_CONFIGURATION.md` | GPIO and interface mapping extracted from the sketch |
| `docs/LIBRARIES.md` | Arduino libraries and setup notes |
| `hardware/` | Hardware documentation; add the verified circuit diagram here |
| `FDSHMS CODE FILE` | Original code file retained from the initial repository |

## Hardware connections

See [GPIO and interface mapping](docs/PIN_CONFIGURATION.md). A firmware-derived signal connection diagram is available at [hardware/ESP32_Connection_Diagram.svg](hardware/ESP32_Connection_Diagram.svg). It is explicitly labeled as firmware-derived, not as a verified photograph or as-built schematic. Confirm it against the actual prototype before use.

## Software requirements

- Arduino IDE with ESP32 board support
- Blynk account and an ESP32 Blynk template
- Required Arduino libraries listed in [docs/LIBRARIES.md](docs/LIBRARIES.md)

## Firmware setup

1. Open `Firmware/Health_Monitor.ino` in Arduino IDE.
2. Install the required libraries.
3. Replace the placeholder Blynk template ID, template name, authentication token, Wi-Fi SSID/password, and GeoLinker API key with your own credentials.
4. Confirm the GPIO wiring against your actual hardware before powering the circuit.
5. Select the correct ESP32 board and COM port, then compile and upload.
6. Configure the Blynk datastreams and event code to match the virtual-pin table below.

### Blynk virtual-pin map

| Virtual pin | Parameter | Firmware update |
|---|---|---|
| V0 | Heart rate (BPM) | Every 2 s when a finger is detected |
| V1 | SpO2 (%) | Every 2 s when a finger is detected |
| V2 | Ambient temperature (°C) | Every 2 s |
| V3 | Humidity (%) | Every 2 s |
| V4 | Fall status | Every 2 s |
| V5 | GPS latitude | Every 2 s when location is valid |
| V6 | GPS longitude | Every 2 s when location is valid |
| V7 | ECG ADC value | Every 200 ms when electrodes are connected |
| V8 | NTC temperature (°C) | Every 2 s when the NTC reading is valid |
| V9 | ECG lead status | On status change |

The firmware also calls the Blynk event code `fever_alert` when the NTC temperature reaches the configured threshold. Configure that event in the Blynk Console if this feature is required.

## Security

- Do not commit real Wi-Fi passwords, Blynk authentication tokens, or GeoLinker API keys.
- Keep the placeholders in the public example and enter private credentials locally before uploading.
- If a real credential was ever committed, revoke/rotate it; deleting it from the latest file alone does not remove it from Git history.

## Known limitations and verification

- The firmware is documented from the source sketch; it has not been independently compiled or hardware-tested as part of this repository update.
- GPS location requires a valid satellite fix and usually performs poorly indoors.
- The NTC temperature channel requires a correctly wired voltage divider and calibration against a reference thermometer.
- Fall detection uses threshold-based acceleration logic; false positives and missed events are possible.
- The current sketch uses `WiFiClientSecure::setInsecure()`, which disables TLS certificate verification. This is not recommended for production deployments.
- The sketch's GeoLinker upload function is enabled. Remove or disable it if the project no longer uses GeoLinker.

## Author

Satya Shankar Yadav

## Thesis reference

Scan the project QR code to open this public repository and access the firmware and project documentation.
