# CLAUDE.md

FluidDial pendant firmware for a FluidNC-controlled plasma table. Built with PlatformIO (Arduino framework).

## Target board

The main target is the **ESP32-2432S028 "Cheap Yellow Display" (CYD)**: a classic ESP32 (`board = esp32dev`) with a 320x240 SPI TFT, and either resistive (XPT2046) or capacitive (CST816S) touch. A hand-wheel pulse encoder and three physical buttons (red / blue / yellow: left / centre / right) are wired to the CYD's spare GPIOs.

- The display controller is detected at runtime: the firmware reads register `0xDA` over SPI. A result of 0 means ILI9341, otherwise ST7789.
- In `cyddial` builds the touch type is detected on first boot and saved to NVS (`hardware/display`). To force detection again, hold **BOOT (GPIO0)** during the first second after reset.
- Other hardware supported by the same code: the M5Stack **M5Dial** (`env:m5dial`, ESP32-S3 StampS3, see `src/HardwareM5Dial.*`) and the **PiBot Pendant V4** (`env:pibot`, a capacitive CYD variant).

Board-specific code is in `src/Hardware2432.cpp` / `src/Hardware2432.hpp` (CYD) and `src/HardwareM5Dial.cpp` / `.hpp`. `platformio.ini` picks which ones get compiled through `build_src_filter`.

## Build / flash

The default environment is `cyddial` (one image that handles both resistive and capacitive CYDs, with buttons and ESP-NOW enabled).

```sh
pio run                                  # build cyddial
pio run -e cyddial -t upload             # flash firmware
pio run -e cyddial -t uploadfs           # flash LittleFS image from data/
pio run -e cyddial -t build_merged       # merged image -> .pio/build/cyddial/merged-flash.bin
pio device monitor                       # serial monitor, 115200 baud (with esp32_exception_decoder)
```

- `build_merged` is defined in `build_merged.py`. Build the firmware first with `pio run`. The target then builds the filesystem itself and merges bootloader, partitions, firmware (0x10000) and LittleFS (`custom_filesystem_start`: 0x290000 on CYD, 0x670000 on M5Dial).
- Upload speed is set to 748800. Per-developer overrides (upload port, Wi-Fi credentials, extra flags) go in `platformio.local.ini`, which is gitignored and loaded through `extra_configs`.
- Do **not** enable `upload_flags = --no-stub`: ROM-loader uploads can erase the NVS next to the app.
- `git-version.py` injects version info at build time and generates `src/version.*` (gitignored).

### Environments

| Env | Purpose |
|---|---|
| `cyddial` (default) | CYD with resistive and capacitive touch (detected at runtime), `CYD_BUTTONS`, `USE_ESPNOW` |
| `cyd_resistive` | Resistive only, `DEBUG_TO_USB` (FluidNC UART moves to GPIO35/21) |
| `cyd_nodebug` | Capacitive only, no buttons |
| `cyd_buttons` | Capacitive with physical buttons |
| `pibot` | PiBot Pendant V4 (`PIBOT_PENDANT`, `FNC_BAUD=1000000`) |
| `m5dial` | M5Stack Dial (ESP32-S3) |
| `windows`, `macos`, `macos_cyd` | Native SDL2 simulator for UI work without hardware |

Useful dev flags (commented out in `platformio.ini`): `-DDEV_SKIP_TO_SCENE=<sceneInstance>`, `-DDEV_SKIP_TO_ESPNOW_PAIRING`, `-DDEV_SIMULATED_CONNECT`.

## CYD pin assignments

### Fixed for all CYD variants

| Function | GPIO |
|---|---|
| TFT SPI MOSI / MISO / SCLK | 13 / 12 / 14 (HSPI) |
| TFT DC | 2 |
| TFT CS | 15 |
| Board-select / BOOT button | 0 (read at startup) |
| Lockout switch input (photoresistor pad) | 34 (disabled on PiBot, which uses 34 for a band switch) |
| Battery ADC (`CYD_BATTERY_ADC`) | 39 (multiplier 1534/1000, 11 dB attenuation) |

### Per variant (set in `init_resistive_cyd()` / `init_capacitive_cyd()`)

| Function | Resistive CYD | Capacitive CYD + `CYD_BUTTONS` | Capacitive CYD, no buttons | PiBot V4 |
|---|---|---|---|---|
| Touch | XPT2046 soft-SPI: SCLK 25, MOSI 32, MISO 39, CS 33 | CST816S I2C0: SDA 33, SCL 32, RST 25 | same as left | FT5x06 I2C1: SDA 32, SCL 25 |
| Backlight (PWM ch 7) | 21 | 27 | 27 | 27 |
| Encoder A / B | 22 / 27 | 22 / 21 | 22 / 17 | 22 / 27 |
| Red (left) button, `red_button_pin` | 4 (if `CYD_BUTTONS`) | 4 | — | 4 |
| Blue (centre) button, `centre_button_pin` | 17 (if `CYD_BUTTONS`) | 17 | — | 16 |
| Yellow (right) button, `yellow_button_pin` | 16 (if `CYD_BUTTONS`) | 16 | — | 17 |

Buttons are active-low with `INPUT_PULLUP`. GPIOs 4/16/17 are the on-board RGB LED pins (R/G/B), so the LED can't be used when buttons are wired.

### FluidNC UART (`Hardware2432.hpp`)

| Build | Pendant RX (FNC TX) | Pendant TX (FNC RX) | UART |
|---|---|---|---|
| Default / PiBot | GPIO 1 | GPIO 3 | UART0 (the USB serial port is taken, so there is no debug output) |
| `DEBUG_TO_USB` | GPIO 35 | GPIO 21 | UART1 (USB stays free for debug output, backlight brightness control is lost) |

The baud rate is `FNC_BAUD`, default 1000000 (`SystemArduino.cpp`). With `USE_WIFI`, the UART is only initialised when the pendant is in UART connection mode. Otherwise it connects over Wi-Fi/WebSocket or ESP-NOW (see `docs/ESP-NOW.md`).

## M5Dial pins (reference)

Encoder A/B on 40/41, dial button on 42. FluidNC UART1: by default on Port A (RX 15, TX 13, red/green buttons on 1/2). With `UART_ON_PORT_B`: RX 1, TX 2, red/green buttons on 13/15.
