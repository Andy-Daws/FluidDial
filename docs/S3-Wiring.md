# ESP32-S3 pendant wiring

Planned wiring for the port to the **Waveshare ESP32-S3-Touch-LCD-3.5B** (SKU 31137, 8 MB PSRAM, 320×480). There is no board yet, so check every pin against the real board before soldering.

<img src="images/s3Wiring.svg" alt="ESP32-S3 pendant wiring: EN11 hand-wheel encoder and its push switch, the three P9 buttons, lockout switch, FluidNC UART and the XIAO ESP32-C5 camera helper to the Waveshare ESP32-S3-Touch-LCD-3.5B header">

## Pin map

| Function | S3 GPIO | CYD GPIO (capacitive) |
|---|---|---|
| Hand-wheel encoder (EN11) A | 47 | 22 |
| Hand-wheel encoder (EN11) B | 48 | 21 |
| Red (left) button | 39 | 4 |
| Blue (centre) button | 40 | 17 |
| Yellow (right) button | 41 | 16 |
| Rotary push button (the EN11's push switch) | 42 (internal pull-up) | 35 (needs an external pull-up) |
| Lockout switch | 21 | 34 |
| FluidNC UART, pendant TX → FluidNC RX | 17 (UART1) | 3 (UART0) |
| FluidNC UART, pendant RX ← FluidNC TX | 18 (UART1) | 1 (UART0) |
| Ground: encoder common (C), push switch, buttons, lockout switch, FluidNC GND | GND | GND |
| Camera helper, pendant RX ← XIAO D6 TX (GPIO11) | 38 | — |
| Camera helper, pendant TX → XIAO D7 RX (GPIO12) | 43 | — |

- **Camera helper (optional, not fitted yet):** GPIO38 and GPIO43 go to a Seeed Studio XIAO ESP32-C5 on a second UART at 2 to 4 Mbaud. See [Camera Wi-Fi helper](#camera-wi-fi-helper-xiao-esp32-c5).
- **Don't use:** GPIO45 and GPIO46 are strapping pins; leave them unconnected.
- The FluidNC UART runs at 1,000,000 baud (`FNC_BAUD`) and is only needed in wired mode, not with ESP-NOW. On the S3, UART1 leaves the USB port free for flashing and debug output.

## Parts list

| Part | Part number | Description | Wired to |
|---|---|---|---|
| Rotary encoder with push switch | TT Electronics (BI Technologies) EN11-HSM1BF20 | 11 mm mechanical incremental encoder, 2-bit Gray code. Top adjust, with push switch, threaded bushing (hex nut and washer included). 20 detents, 20 pulses per revolution. 7 mm bushing, 20 mm flatted shaft. Rated 5 V DC / 10 mA; IP65. | A → GPIO47, B → GPIO48, common → GND. Switch → GPIO42 and GND. |
| Red (left) button | OTTO Controls P9-211121 | P9 sealed pushbutton, momentary. Raised dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, red button. | GPIO39 and GND |
| Blue (centre) button | OTTO Controls P9-111126 | P9 sealed pushbutton, momentary. Flush dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, blue button. | GPIO40 and GND |
| Yellow (right) button | OTTO Controls P9-111124 | P9 sealed pushbutton, momentary. Flush dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, yellow button. | GPIO41 and GND |
| Encoder knob | Eagle Plastic Devices 450-7032 (Mouser number) | Black aluminium knob, 0.87" (about 22 mm) diameter, ribbed grip, 1/4" (6.35 mm) bore. | Encoder shaft |
| Antenna (inside the case) | lvifloae 2.4 GHz / 5 GHz Wi-Fi antenna, IPEX1 (U.FL), built-in adhesive backing (pack of 5) | Dual-band flexible patch antenna, about 45–50 × 21 mm (printed U4-WIFI-L-A0-HB), on a 9 cm lead with an IPEX1 (U.FL) plug. Stuck along the inside of the case's top edge. The S3 uses the 2.4 GHz band; spares can go on the XIAO ESP32-C5 camera helper and the THC. | The board's u.FL socket (move the 0 Ω antenna resistor to u.FL) |

- **Encoder:** its contacts are passive, so it needs no supply. The firmware sets the A and B pins to `INPUT_PULLUP`, and the switch pin uses an internal pull-up. TT's datasheet shows a recommended filter circuit for the outputs; add it if the count jumps.
- **Knob fit:** the knob's bore is 1/4" (6.35 mm). EN11 shafts are normally 6 mm, so check the shaft size on TT's drawing. On a 6 mm flatted shaft the knob will sit slightly off-centre: tighten its set screw onto the flat, add a thin sleeve, or choose a 6 mm bore knob. Check whether a set screw comes with it.
- **Antenna:** the board has an on-board antenna and a u.FL socket, chosen by a 0 Ω resistor: move it to the u.FL position to use the external antenna, and never let the board transmit with the resistor on u.FL and no antenna plugged in. Stick the patch along the inside of the case's top edge (its 50 mm length along the edge), on clean bare plastic, at least about 10 mm from the top of the LCD, the board, the battery and any metal, and clear of the encoder and any metal screw inserts. Don't fold or tightly bend it, and run the lead down one side to the socket, not over the patch. Tape it in place and test the link from the far end of the table before sticking it down. Check the lead reaches the socket without a sharp bend, and press the plug straight down until it clicks (u.FL is rated for only a few dozen matings). If there are still dropouts, the next step is a folding RP-SMA dipole on the top edge.
- **Buttons:** the P9 is sealed to IP64 as ordered. A `W` on the end of the part number (for example P9-111126W) is the watertight IP68S / IP69K version with a panel gasket.
- **P9 part numbers**, digit by digit: button and case style (1 flush dome, 2 raised dome, both threaded case), terminals (1 solder), circuit (1 N.O.), action (1 standard snap action), case colour (2 black), button colour (1 red, 4 yellow, 6 blue).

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
- The EN11's contacts are passive, so it needs no supply wire: the firmware's pull-ups on A, B and the push switch do the rest. The GPIOs are 3.3 V only, so don't connect any of them to 5 V.
- The board is powered by USB-C or its battery (AXP2101 charger).
- GPIO43 is the S3's boot-log TX pin, so it is only ever an output: the pendant's TX to the helper.

## Camera Wi-Fi helper: XIAO ESP32-C5

An optional second board inside the pendant. It joins the camera's Wi-Fi on 5 GHz, reads the camera's MJPEG stream and passes the JPEG frames to the S3 over the UART above; the S3 decodes and draws them. The S3's own radio stays on ESP-NOW at 2.4 GHz, so the two links don't share a band. Specs are from Seeed's wiki.

| | XIAO ESP32-C5 |
|---|---|
| Chip | ESP32-C5, single-core 32-bit RISC-V at 240 MHz |
| Memory | 8 MB flash, 8 MB PSRAM, 384 KB SRAM |
| Radio | Dual-band Wi-Fi 6, 2.4 GHz and 5 GHz (802.11 a/b/g/n/ac/ax), Bluetooth 5 LE |
| Antenna | u.FL socket only (U.FL-R-SMT1), no antenna on the board |
| Size, USB | 21 × 17.8 mm, USB-C, reset and boot buttons |
| Battery | LiPo charging (SGM40567); battery ADC on GPIO6, enabled by GPIO26 |
| Interfaces | 1 × I²C, 1 × SPI, 2 × UART, 11 GPIO, 5 ADC |
| Software | Arduino-ESP32 core 3.3.5 or later (board `XIAO_ESP32C5`): its own firmware, separate from FluidDial |

| XIAO pad | GPIO | Use |
|---|---|---|
| D6 | 11 | UART TX → pendant GPIO38 |
| D7 | 12 | UART RX ← pendant GPIO43 |
| 5V | VBUS | Power in, from the pendant's 5 V rail |
| GND | | Common ground |
| D0–D5, D8–D10 | 1, 0, 25, 7, 23, 24, 8, 9, 10 | Free (D4/D5 = I²C, D8–D10 = SPI) |
| Back pads | MTMS 2, MTDI 3, MTCK 4, MTDO 5 | JTAG |
| On the board | 28 boot button, 27 user LED, 6 battery ADC, 26 ADC enable | Not on the edge pads |

- Plug in its antenna before powering it: it has no antenna of its own. Place the antenna away from the S3's antenna and at right angles to it.
- Power it from a 5 V rail, not the S3 board's 3V3 pin: Wi-Fi peaks draw several hundred mA. Check which header pin of the 3.5B carries 5 V when the board arrives.
- The C5 prints its boot log on D6, so the pendant firmware must skip bytes until it sees a frame header.
