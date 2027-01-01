# ESP32-S3 pendant wiring

Wiring for the pendant firmware (`pio run -e s3pendant`) on the **Waveshare ESP32-S3-Touch-LCD-3.5B** (SKU 31137, 8 MB PSRAM, 320×480). The display, touch and I²C pins are confirmed on a real board. The buttons, encoder and FluidNC UART are not wired up yet, so check those pins before soldering.

<img src="images/s3Wiring.svg" alt="ESP32-S3 pendant wiring: PEC11R hand-wheel encoder and its push switch, the three P9 buttons and FluidNC UART to the Waveshare ESP32-S3-Touch-LCD-3.5B header">

## Pin map

| Function | S3 GPIO | CYD GPIO (capacitive) |
|---|---|---|
| Hand-wheel encoder (PEC11R) A, through the carrier's filter | 47 | 22 |
| Hand-wheel encoder (PEC11R) B, through the carrier's filter | 48 | 21 |
| Red (left) button | 39 | 4 |
| Blue (centre) button | 40 | 17 |
| Yellow (right) button | 41 | 16 |
| Rotary push button (the PEC11R's push switch) | 42 (internal pull-up) | 35 (needs an external pull-up) |
| FluidNC UART, pendant TX → FluidNC RX | 17 (UART1) | 3 (UART0) |
| FluidNC UART, pendant RX ← FluidNC TX | 18 (UART1) | 1 (UART0) |
| Ground: encoder common (C), push switch, buttons, FluidNC GND | GND | GND |

- **Don't use:** GPIO45 and GPIO46 are strapping pins; leave them unconnected.
- The FluidNC UART runs at 1,000,000 baud (`FNC_BAUD`) and is only needed in wired mode, not with ESP-NOW. On the S3, UART1 leaves the USB port free for flashing and debug output.

## Parts list

| Part | Part number | Description | Wired to |
|---|---|---|---|
| Rotary encoder with push switch | Bourns PEC11R-4225F-S0024 | 12 mm mechanical incremental encoder, 2-bit Gray code, with push switch and an M7 threaded bushing. 24 detents, 24 pulses per revolution. 25 mm flatted shaft, 6 mm diameter. | A and B through the filter (R1–R4, C1–C2) to GPIO47 and GPIO48, common → GND. Switch → GPIO42 and GND. |
| Red (left) button | OTTO Controls P9-211121 | P9 sealed pushbutton, momentary. Raised dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, red button. | GPIO39 and GND |
| Blue (centre) button | OTTO Controls P9-111126 | P9 sealed pushbutton, momentary. Flush dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, blue button. | GPIO40 and GND |
| Yellow (right) button | OTTO Controls P9-111124 | P9 sealed pushbutton, momentary. Flush dome, threaded case, standard finish. Solder terminals. N.O., standard snap action. Black case, yellow button. | GPIO41 and GND |
| Encoder knob | Not chosen yet | About 32 mm diameter and 13 mm high, 6 mm bore, with a set screw. | Encoder shaft |
| Antenna lead | Any RP-SMA panel socket to U.FL (IPEX1, MHF1) lead, 10 cm | Goes through the top end wall of the case, beside the GX16 socket. IPEX4 and MHF4 plugs do not fit. | The board's u.FL socket (move the 0 Ω antenna resistor to u.FL) |
| Antenna | Any 2.4 GHz antenna, RP-SMA | Must be RP-SMA, the same as the lead: SMA and RP-SMA screw together but do not connect. | Antenna lead |
| Battery | HXJNLDC 606090 (Amazon listing: "DC 3.7V 4200mah 606090 Rechargeable Lithium Polymer Battery") | One-cell (1S) lithium polymer, 3.7 V nominal, 4.2 V full, 4200 mAh. About 6 × 60 × 90 mm, with a 2-wire lead. About 17 h on ESP-NOW at full brightness (estimate, not measured), so a day's work and an overnight charge. | J6 on the carrier (JST PH 2.0): red → +, black → −. The + goes on to the display's BAT pin through the 2×16 header. |
| Carrier to display header (J5) | Amphenol FCI 67997-132HLF | 2×16 male pin header, 2.54 mm pitch, through-hole, vertical. 5.84 mm mating pins, 2.54 mm body, 3.05 mm tails. On the front of the carrier PCB, plugs into the display's 2×16 socket. | The display's 2×16 header (pad 1 = 5V, pad 2 = BAT) |
| Button headers (J1–J3) | JST B2B-PH-K-S(LF)(SN) (×3) | PH 2.0 mm 2-pin header, top entry, through-hole (the same part as J6). On the back of the carrier, one under each button: pin 1 the button, pin 2 GND. | Red, blue and yellow P9 buttons |
| Button cable housings | JST PHR-2 (×3) | PH 2.0 mm 2-circuit crimp housing, mates with B2B-PH-K-S. | Button leads |
| FluidNC UART header (J4) | JST B3B-PH-K-S(LF)(SN) | PH 2.0 mm 3-pin header, top entry, through-hole. On the back of the carrier, in line with J6 between the H4 post and the USB cutout. Marked with FluidNC's names: 1 TX (pendant RX, GPIO18), 2 RX (pendant TX, GPIO17), 3 GND. There is no 5 V pin. | FluidNC controller, wired mode |
| J4 cable housing | JST PHR-3 | PH 2.0 mm 3-circuit crimp housing, mates with B3B-PH-K-S. | J4 cable |
| FluidNC socket and plug (wired mode only) | GX16, 3-pin | Panel socket with nut in the top end wall of the case, and a matching cable plug: TX, RX and GND. | J4 and the FluidNC cable |
| PH crimp contacts | JST SPH-002T-P0.5S (9 for J1–J4, plus spares) | PH female crimp contact, 24–30 AWG, tin. | Button and J4 leads |
| Encoder filter resistors (R1–R4) | 10 kΩ 1% thick film, 0805 SMD (×4), LCSC C17414 | On the front (top) of the carrier, in a row between the encoder and J5. R1/R2 pull A/B up to 3.3 V, R3/R4 are the series resistors. Fitted by the board maker (BOM and CPL in `Pendant_Carrier/Assembly`). | Encoder A and B |
| Encoder filter capacitors (C1–C2) | 10 nF (0.01 µF) 50 V X7R, 0805 SMD (×2), LCSC C1710 | On the front (top) of the carrier, from each filtered line to GND. Fitted by the board maker. | GPIO47 and GPIO48 |
| Battery header (J6) | JST B2B-PH-K-S(LF)(SN) | PH 2.0 mm 2-pin header, top entry, through-hole, 2 A. On the back of the carrier; + (pad 2) and − (square pad 1) marked on the silkscreen. | Battery lead |
| Battery plug (only if the cell has bare leads) | JST PHR-2 housing + 2 × SPH-002T-P0.5S contacts | PH 2.0 mm 2-pin housing and 24–30 AWG crimp contacts. | Battery lead |
| USB-C panel extension | Generic Type-C 3.1 female to male panel mount FPC cable, 0.1 m, IP67, threaded, with cover (Amazon listing: "Type C 3.1 Female to Male Panel Mount 0.1m FPC Cable IP67 Threaded USB C 3.1 Panel Mount Connector with Cover") | Waterproof (IP67) threaded panel-mount USB-C female socket with a dust cover, on a thin FPC ribbon to a male plug. USB 3.1, so it carries USB 2.0 data for flashing and charging. The ribbon folds to fit the space behind the display. | The display's USB-C socket |

- **Encoder:** its contacts are passive, so it needs no supply. The carrier has a filter on A and B, taken from TT's EN11 datasheet: a 10 kΩ pull-up, a 10 kΩ series resistor and 10 nF to GND on each. The pull-ups go to 3.3 V, not the datasheet's 5 V, because the S3's GPIOs are 3.3 V only. The firmware's internal pull-ups on A and B are left on, and the push switch uses only its internal pull-up.
- **Battery:** check the plug is JST PH 2.0 (2.0 mm pitch) to fit J6, and that the cell has a protection board. Seen from the plug's keyed back, the cell's red wire is on the left, which puts it on J6 pad 2 (+). Check the polarity with a meter before plugging it in: red should read about +3.7 V on J6's + pin. It sits behind the carrier, centred between the top and middle posts (93.94 mm gap, 65 mm inside the case; the 91 mm cell leaves about 1.5 mm each side), on a 3 mm closed-cell foam pad (40 × 50 mm) stuck to the back of the carrier. The leads leave the cell at the corner nearest J6 and are wrapped round the corner and along the edge. J6 sits below that space, between the left-hand middle post and the USB cutout.
- **Connectors:** J1–J4 and J6 are all JST PH (2.0 mm pitch), so one housing family (PHR-2, PHR-3) and one contact (SPH-002T-P0.5S) cover every cable. The contacts take 24–30 AWG wire: order spares, and use a PH-rated crimp tool. The 67997-132HLF's 3D model on the carrier is TE 1-103542-5, edited to the 67997 sizes.
- **USB-C cable:** the ribbon's male plug is straight, not right-angle. Check that the plug and the ribbon's first fold fit through the 12 × 17.8 mm cutout in the carrier below the display's socket, and fold the ribbon gently rather than creasing it. At 0.1 m, check the ribbon reaches from the display's socket to where the panel socket sits in the case wall. The panel socket needs a round hole and nut seat in the case wall, sized from the cable's drawing.
- **Knob fit:** the encoder's shaft is 6 mm with a flat, so choose a 6 mm bore and tighten the set screw onto the flat. A 1/4" (6.35 mm) bore sits slightly off-centre.
- **Antenna:** the board has an on-board antenna and a u.FL socket, chosen by a 0 Ω resistor. Move it to the u.FL position to use the external antenna, and never let the board transmit with the resistor on u.FL and no antenna fitted. Plug the lead into the u.FL socket before mounting the display on the carrier, because the socket is hard to reach afterwards. Press it straight down until it clicks (u.FL is rated for only a few dozen matings), then lay the spare lead in a loose loop without sharp bends.
- **Case:** 3D printed, about 200 × 75 × 42 mm.
- **Button holes:** each P9 goes through a 12.83 mm hole in the 5 mm case top with one flat 11.68 mm (0.460") across, in line with the carrier's button cutouts, held by its lockwasher and hex nut.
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
| Audio codec (ES8311, speaker) | MCLK 44 (R61 0 Ω on V2), BCLK 13, LRCK 15, data out 16, microphone 14; amplifier on EXIO7 |

## Power off and on

Hold the red button for 5 s to power off (deep sleep). To power on, **shake the pendant**, or hold the red button for about 2 s. The motion sensor (QMI8658) signals movement on GPIO0, and the firmware starts only if it finds a real shake; otherwise it goes back to sleep with the screen dark. GPIO39 cannot wake the S3 from deep sleep, so the red button is checked once a second. After a shake, the pendant powers off again if nobody uses it and no machine answers for 30 s. The code is in `src/s3/SleepS3.cpp`.

Two settings are on the **Settings** screen (main menu > Settings > More):

- **Sleep Timer**: the pendant powers off when it has not been used for this long: 1 to 60 minutes (default 10), or Never. The screen dims 10 s before; any touch, button or turn of the wheel keeps it on. It counts while the machine is at rest (Idle or Alarm) or not connected, never during a job or other motion.
- **Shake to Wake**: how hard to shake it, from 1 (light) to 10 (hard), default 5. Press **Try it** and shake the pendant within 6 s: it says whether that would have woken it (touch is off meanwhile). At the lightest settings, picking it up or driving with it may wake it too.

## Low battery alarm

On battery power, the pendant beeps twice every 5 minutes from about 20% left, with a "Battery low" strip on the screen, and four times a minute from about 10%, with a red "Charge now" strip. A touch stops the beeps and the strip until the next time. Plugging in USB ends it. The level is estimated from the battery voltage (20% = 3.73 V, 10% = 3.69 V). The code is in `src/BatteryAlarm.cpp` (`STAGES`), shared with the CYD pendant.

## Before wiring

- The V2 schematic numbers the 2×16 female header columns the other way round from Waveshare's pinout picture. Follow the GPIO names on the silkscreen, not the header pin numbers.
- Buttons and switches are active-low: one side to the GPIO, the other to GND. The firmware uses `INPUT_PULLUP`.
- The PEC11R's contacts are passive, so it needs no supply wire: the carrier's filter pulls A and B up to 3.3 V, and the push switch uses the firmware's pull-up. The GPIOs are 3.3 V only, so don't connect any of them to 5 V.
- The board is powered by USB-C or its battery (AXP2101 charger). J4 carries no 5 V, so FluidNC does not power the pendant. The carrier's rev A files before 28 December 2026 had a 4-pin J4 with 5 V on pin 1: don't use a cable made for that one.

