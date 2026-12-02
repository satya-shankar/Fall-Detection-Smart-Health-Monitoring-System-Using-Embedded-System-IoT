# Arduino Libraries and Build Setup

Install the following libraries through Arduino IDE Library Manager unless otherwise noted.

| Include / component | Library or package |
|---|---|
| `WiFi.h` | ESP32 Arduino core |
| `WiFiClientSecure.h` | ESP32 Arduino core |
| `HTTPClient.h` | ESP32 Arduino core |
| `BlynkSimpleEsp32.h` | Blynk library |
| `Wire.h` | Arduino core |
| `MAX30100_PulseOximeter.h` | MAX30100lib by OXullo Intersecans (as noted in the source sketch) |
| `DHT.h` | DHT sensor library |
| `TinyGPSPlus.h` | TinyGPSPlus |
| `Adafruit_GFX.h` | Adafruit GFX Library |
| `Adafruit_SSD1306.h` | Adafruit SSD1306 |

The sketch also uses standard C/C++ math and time functions. Select an ESP32 board supported by the installed ESP32 Arduino core.

Library versions are not pinned in the original sketch. If compilation fails, record the exact installed versions and board package version used for the working prototype.
