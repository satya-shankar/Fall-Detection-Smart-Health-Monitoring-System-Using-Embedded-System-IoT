# Hardware connection diagram

The diagram in this folder is a **firmware-derived signal connection diagram**, not a photograph or independently verified record of the assembled prototype. It transcribes the GPIO assignments and I2C/UART configuration in `Firmware/Health_Monitor.ino`.

- [View ESP32 connection diagram (SVG)](ESP32_Connection_Diagram.svg)
- [GPIO mapping](../docs/PIN_CONFIGURATION.md)

**Important:** Verify the wiring against the actual breakout-board labels, datasheets, and assembled prototype before powering the circuit. Module supply voltages and some power connections are intentionally not specified because board variants differ. Use a common ground. The NTC divider orientation must match the calculation in the firmware.

This is an academic prototype diagram, not a certified medical-device schematic.
