# GPIO and Interface Configuration

This table is transcribed from the current `Firmware/Health_Monitor.ino` sketch. Verify every connection against the actual prototype before wiring or powering the board.

| Module / signal | ESP32 connection | Notes |
|---|---:|---|
| I2C SDA | GPIO 21 | Shared I2C bus |
| I2C SCL | GPIO 22 | Shared I2C bus |
| OLED SSD1306 | I2C 0x3C | 128 x 64 display |
| MPU6050/MPU6500 | I2C address 0x68 | Firmware accesses registers directly |
| MAX30100 | I2C bus | Uses the MAX30100 pulse-oximeter library |
| DHT11 DATA | GPIO 4 | Ambient temperature and humidity |
| NTC 10K divider midpoint | GPIO 34 | ADC1 input |
| Buzzer control | GPIO 25 | Digital output |
| AD8232 OUTPUT | GPIO 35 | ECG analog input |
| AD8232 LO+ | GPIO 33 | Lead-off digital input |
| AD8232 LO- | GPIO 32 | Lead-off digital input |
| GPS TX → ESP32 RX2 | GPIO 16 | UART2 receive |
| GPS RX ← ESP32 TX2 | GPIO 17 | UART2 transmit |

## Important wiring notes

- The sketch initializes I2C with `Wire.begin(21, 22)`.
- The sketch uses UART2 at 9600 baud for the GPS receiver.
- The NTC measurement assumes a 10 kΩ fixed resistor, a nominal 10 kΩ NTC at 25 °C, and Beta = 3950. Confirm the divider orientation and thermistor datasheet; the calculation depends on the actual circuit.
- Confirm the supply-voltage requirements and logic-level compatibility of each module from its datasheet. Do not assume every breakout board accepts 5 V.
- The firmware does not define module power pins. Connect power and ground according to the exact module documentation and the prototype's verified wiring.
- MAX30100, OLED, and MPU sensor modules share I2C in the sketch; verify that their I2C addresses do not conflict.

**Circuit diagram status:** The physical circuit diagram has not yet been added. Add the verified diagram as `hardware/Circuit_Diagram.png` when it is available.
