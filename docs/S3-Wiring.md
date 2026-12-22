# ESP32-S3 pendant wiring

Planned wiring for the port to the **Waveshare ESP32-S3-Touch-LCD-3.5B** (SKU 31137, 8 MB PSRAM, 320×480). There is no board yet, so check every pin against the real board before soldering.

<img src="images/s3Wiring.svg" alt="ESP32-S3 pendant wiring: encoder, buttons, rotary push, lockout switch and FluidNC UART to the Waveshare ESP32-S3-Touch-LCD-3.5B header">

## Pin map

| Function | S3 GPIO | CYD GPIO (capacitive) |
|---|---|---|
| Hand-wheel encoder A | 47 | 22 |
| Hand-wheel encoder B | 48 | 21 |
| Red (left) button | 39 | 4 |
| Blue (centre) button | 40 | 17 |
| Yellow (right) button | 41 | 16 |
| Rotary push button | 42 (internal pull-up) | 35 (needs an external pull-up) |
| Lockout switch | 21 | 34 |
| FluidNC UART, pendant TX → FluidNC RX | 17 (UART1) | 3 (UART0) |
| FluidNC UART, pendant RX ← FluidNC TX | 18 (UART1) | 1 (UART0) |
| Encoder supply (3.3 V encoder only) | 3V3 | 3V3 |
| Ground: encoder 0 V, button and switch commons, FluidNC GND | GND | GND |

- **Spare:** GPIO38 and GPIO43, kept for a camera Wi-Fi helper board (ESP32-C3 or C6) on a second UART at 2 to 4 Mbaud.
- **Don't use:** GPIO45 and GPIO46 are strapping pins; leave them unconnected.
- The FluidNC UART runs at 1,000,000 baud (`FNC_BAUD`) and is only needed in wired mode, not with ESP-NOW. On the S3, UART1 leaves the USB port free for flashing and debug output.

## Pins the board already uses

| Function | GPIO |
|---|---|
| LCD (AXS15231B, QSPI) | D0–D3 1, 2, 3, 4; CLK 5; CS 12; RST on the TCA9554 expander (EXIO1) |
| Backlight (PWM) | 6 |
| I²C: touch, TCA9554 (0x20), AXP2101, PCF85063 RTC, QMI8658 IMU, ES8311 codec | SCL 7, SDA 8 |
| SD card (1-bit SD_MMC) | CLK 11, CMD 10, D0 9; CS/D3 on EXIO3 |
| USB | 19, 20 |
| BOOT button (and IMU INT1) | 0 |
| Audio codec MCLK (R61 0 Ω on V2) | 44 |

## Before wiring

- The V2 schematic numbers the 2×16 female header columns the other way round from Waveshare's pinout picture. Follow the GPIO names on the silkscreen, not the header pin numbers.
- Buttons and switches are active-low: one side to the GPIO, the other to GND. The firmware uses `INPUT_PULLUP`.
- The GPIOs are 3.3 V only. A 5 V encoder needs open-collector outputs pulled up to 3.3 V, or a level shifter.
- The board is powered by USB-C or its battery (AXP2101 charger).
