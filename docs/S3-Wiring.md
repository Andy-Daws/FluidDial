# ESP32-S3 pendant wiring

Planned wiring for the port to the **Waveshare ESP32-S3-Touch-LCD-3.5B** (SKU 31137, 8 MB PSRAM, 320×480). There is no board yet, so check every pin against the real board before soldering.

<img src="images/s3Wiring.svg" alt="ESP32-S3 pendant wiring: EN11 hand-wheel encoder and its push switch, the three P9 buttons and FluidNC UART to the Waveshare ESP32-S3-Touch-LCD-3.5B header">

## Pin map

| Function | S3 GPIO | CYD GPIO (capacitive) |
|---|---|---|
| Hand-wheel encoder (EN11) A, through the carrier's filter | 47 | 22 |
| Hand-wheel encoder (EN11) B, through the carrier's filter | 48 | 21 |
| Red (left) button | 39 | 4 |
| Blue (centre) button | 40 | 17 |
| Yellow (right) button | 41 | 16 |
| Rotary push button (the EN11's push switch) | 42 (internal pull-up) | 35 (needs an external pull-up) |
| FluidNC UART, pendant TX → FluidNC RX | 17 (UART1) | 3 (UART0) |
| FluidNC UART, pendant RX ← FluidNC TX | 18 (UART1) | 1 (UART0) |
| Ground: encoder common (C), push switch, buttons, FluidNC GND | GND | GND |

- **Don't use:** GPIO45 and GPIO46 are strapping pins; leave them unconnected.
- The FluidNC UART runs at 1,000,000 baud (`FNC_BAUD`) and is only needed in wired mode, not with ESP-NOW. On the S3, UART1 leaves the USB port free for flashing and debug output.

## Parts list

| Part | Part number | Description | Wired to |
|---|---|---|---|
| Rotary encoder with push switch | TT Electronics (BI Technologies) EN11-HSM1BF20 | 11 mm mechanical incremental encoder, 2-bit Gray code. Top adjust, with push switch, threaded bushing (hex nut and washer included). 20 detents, 20 pulses per revolution. 7 mm bushing, 20 mm flatted shaft. Rated 5 V DC / 10 mA; IP65. | A and B through the filter (R1–R4, C1–C2) to GPIO47 and GPIO48, common → GND. Switch → GPIO42 and GND. |
| Red (left) button | OTTO Controls P9-211121 | P9 sealed pushbutton, momentary. Raised dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, red button. | GPIO39 and GND |
| Blue (centre) button | OTTO Controls P9-111126 | P9 sealed pushbutton, momentary. Flush dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, blue button. | GPIO40 and GND |
| Yellow (right) button | OTTO Controls P9-111124 | P9 sealed pushbutton, momentary. Flush dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, yellow button. | GPIO41 and GND |
| Encoder knob | Eagle Plastic Devices 450-7032 (Mouser number) | Black aluminium knob, 0.87" (about 22 mm) diameter, ribbed grip, 1/4" (6.35 mm) bore. | Encoder shaft |
| Antenna (inside the case) | lvifloae 2.4 GHz / 5 GHz Wi-Fi antenna, IPEX1 (U.FL), built-in adhesive backing (pack of 5) | Dual-band flexible patch antenna, about 45–50 × 21 mm (printed U4-WIFI-L-A0-HB), on a 9 cm lead with an IPEX1 (U.FL) plug. Stuck along the inside of the case's top edge. The S3 uses the 2.4 GHz band; spares can go on the THC. | The board's u.FL socket (move the 0 Ω antenna resistor to u.FL) |
| Battery | HXJNLDC 606090 (Amazon listing: "DC 3.7V 4200mah 606090 Rechargeable Lithium Polymer Battery") | One-cell (1S) lithium polymer, 3.7 V nominal, 4.2 V full, 4200 mAh. About 6 × 60 × 90 mm, with a 2-wire lead. About 17 h on ESP-NOW at full brightness (estimate, not measured), so a day's work and an overnight charge. | J6 on the carrier (JST PH 2.0): red → +, black → −. The + goes on to the display's BAT pin through the 2×16 header. |
| Carrier to display header (J5) | Amphenol FCI 67997-132HLF | 2×16 male pin header, 2.54 mm pitch, through-hole, vertical. 5.84 mm mating pins, 2.54 mm body, 3.05 mm tails. On the front of the carrier PCB, plugs into the display's 2×16 socket. | The display's 2×16 header (pad 1 = 5V, pad 2 = BAT) |
| Button headers (J1–J3) | JST B2B-PH-K-S(LF)(SN) (×3) | PH 2.0 mm 2-pin header, top entry, through-hole (the same part as J6). On the back of the carrier, one under each button: pin 1 the button, pin 2 GND. | Red, blue and yellow P9 buttons |
| Button cable housings | JST PHR-2 (×3) | PH 2.0 mm 2-circuit crimp housing, mates with B2B-PH-K-S. | Button leads |
| FluidNC UART header (J4) | JST B4B-PH-K-S(LF)(SN) | PH 2.0 mm 4-pin header, top entry, through-hole. On the back of the carrier, in line with J6 between the H4 post and the USB cutout. Same pin order as the CYD's P1: 1 FluidNC 5 V (to the display's 5V pin), 2 pendant RX ← FluidNC TX (GPIO18), 3 pendant TX → FluidNC RX (GPIO17), 4 GND. | FluidNC controller, wired mode |
| J4 cable housing | JST PHR-4 | PH 2.0 mm 4-circuit crimp housing, mates with B4B-PH-K-S. | J4 cable |
| PH crimp contacts | JST SPH-002T-P0.5S (10 for J1–J4, plus spares) | PH female crimp contact, 24–30 AWG, tin. | Button and J4 leads |
| Encoder filter resistors (R1–R4) | 10 kΩ, 1/4 W axial, through-hole (×4), DIN0207 size (6.3 mm × 2.5 mm body), 0.55 mm leads | Mounted flat on the front (top) of the carrier, leads bent to 9.0 mm spacing (0.8 mm holes). R1/R2 pull A/B up to 3.3 V, R3/R4 are the series resistors. | Encoder A and B |
| Encoder filter capacitors (C1–C2) | 10 nF (0.01 µF) ceramic disc, through-hole (×2) | 2.5 mm lead pitch, 3 mm disc at most, 50 V or more. On the front (top) of the carrier, from each filtered line to GND. | GPIO47 and GPIO48 |
| Battery header (J6) | JST B2B-PH-K-S(LF)(SN) | PH 2.0 mm 2-pin header, top entry, through-hole, 2 A. On the back of the carrier; + (pad 2) and − (square pad 1) marked on the silkscreen. | Battery lead |
| Battery plug (only if the cell has bare leads) | JST PHR-2 housing + 2 × SPH-002T-P0.5S contacts | PH 2.0 mm 2-pin housing and 24–30 AWG crimp contacts. | Battery lead |
| USB-C panel extension | Generic Type-C 3.1 female to male panel mount FPC cable, 0.1 m, IP67, threaded, with cover (Amazon listing: "Type C 3.1 Female to Male Panel Mount 0.1m FPC Cable IP67 Threaded USB C 3.1 Panel Mount Connector with Cover") | Waterproof (IP67) threaded panel-mount USB-C female socket with a dust cover, on a thin FPC ribbon to a male plug. USB 3.1, so it carries USB 2.0 data for flashing and charging. The ribbon folds to fit the space behind the display. | The display's USB-C socket |

- **Encoder:** its contacts are passive, so it needs no supply. The carrier has TT's recommended filter on A and B: a 10 kΩ pull-up, a 10 kΩ series resistor and 10 nF to GND on each. The pull-ups go to 3.3 V, not the datasheet's 5 V, because the S3's GPIOs are 3.3 V only. The firmware's internal pull-ups on A and B are left on, and the push switch uses only its internal pull-up.
- **Battery:** check the plug is JST PH 2.0 (2.0 mm pitch) to fit J6, and that the cell has a protection board. Seen from the plug's keyed back, the cell's red wire is on the left, which puts it on J6 pad 2 (+). Check the polarity with a meter before plugging it in: red should read about +3.7 V on J6's + pin. It sits behind the carrier between the top and middle posts (93.94 mm gap, 65 mm inside the case), so it needs a space of at least 3.5 mm behind the carrier for J5's pin tails (3 mm). J6 sits below that space, between the left-hand middle post and the USB cutout.
- **Connectors:** J1–J4 and J6 are all JST PH (2.0 mm pitch), so one housing family (PHR-2, PHR-4) and one contact (SPH-002T-P0.5S) cover every cable. The contacts take 24–30 AWG wire: order spares, and use a PH-rated crimp tool. The 67997-132HLF's 3D model on the carrier is TE 1-103542-5, edited to the 67997 sizes.
- **USB-C cable:** the ribbon's male plug is straight, not right-angle. Check that the plug and the ribbon's first fold fit inside the 20 mm no-go area below the display's socket, and fold the ribbon gently rather than creasing it. At 0.1 m, check the ribbon reaches from the display's socket to where the panel socket sits in the case wall. The panel socket needs a round hole and nut seat in the case wall, sized from the cable's drawing.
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
- The EN11's contacts are passive, so it needs no supply wire: the carrier's filter pulls A and B up to 3.3 V, and the push switch uses the firmware's pull-up. The GPIOs are 3.3 V only, so don't connect any of them to 5 V.
- The board is powered by USB-C or its battery (AXP2101 charger). In wired mode, FluidNC's 5 V on J4 pin 1 also feeds the display's 5V pin, as on the CYD. Check on the real board whether that pin is isolated from USB VBUS before plugging in USB and the J4 cable at the same time.

