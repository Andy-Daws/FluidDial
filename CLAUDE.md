# CLAUDE.md

FluidDial pendant firmware for a FluidNC-controlled plasma table. Built with PlatformIO (Arduino framework).

## Target board

The main target is the **ESP32-2432S028 "Cheap Yellow Display" (CYD)**: a classic ESP32 (`board = esp32dev`) with a 320x240 SPI TFT, and either resistive (XPT2046) or capacitive (CST816S) touch. A hand-wheel pulse encoder and three physical buttons (red / blue / yellow: left / centre / right) are wired to the CYD's spare GPIOs.

- The display controller is detected at runtime: the firmware reads register `0xDA` over SPI. A result of 0 means ILI9341, otherwise ST7789.
- In `cyddial` builds the touch type is detected on first boot and saved to NVS (`hardware/display`). To force detection again, hold **BOOT (GPIO0)** during the first second after reset.
- This fork builds for the CYD and, on the `s3-35b` branch, the ESP32-S3 board (`s3pendant`, below). The upstream M5Dial, PiBot, USB-debug and SDL-simulator builds and their code were removed in Version_3.

Board-specific code is in `src/Hardware2432.cpp` / `src/Hardware2432.hpp`.

## Build / flash

The default environment is `cyddial` (one image that handles both resistive and capacitive CYDs, with buttons and ESP-NOW enabled).

```sh
pio run                                  # build cyddial
pio run -e cyddial -t upload             # flash firmware
pio run -e cyddial -t uploadfs           # flash LittleFS image from data/
pio run -e cyddial -t build_merged       # merged image -> .pio/build/cyddial/merged-flash.bin
pio device monitor                       # serial monitor, 115200 baud (with esp32_exception_decoder)
```

- `build_merged` is defined in `build_merged.py`. Build the firmware first with `pio run`. The target then builds the filesystem itself and merges bootloader, partitions, firmware (0x10000) and LittleFS (`custom_filesystem_start` 0x350000).
- Flash layout is `partitions_cyd.csv`: two 1.625 MB OTA app slots (0x10000, 0x1B0000), 640 KB LittleFS at 0x350000, NVS at 0x9000.
- Upload speed is set to 748800. Per-developer overrides (upload port, extra flags) go in `platformio.local.ini`, which is gitignored and loaded through `extra_configs`.
- Do **not** enable `upload_flags = --no-stub`: ROM-loader uploads can erase the NVS next to the app.
- Images: the firmware draws the icons and buttons from `data/*.raw`, not the PNGs. Decoding a PNG needs one ~43 KB block of heap, which starves the ESP-NOW radio. After adding or changing a PNG in `data/`, run `python tools/png2raw.py` (standard library only; the PlatformIO penv Python works), then `uploadfs`. A missing `.raw` falls back to decoding the PNG. `fluid_dial.png` (start-up logo) stays a PNG.
- `git-version.py` injects version info at build time and generates `src/version.*` (gitignored).

### Environment

`cyddial` is the pendant (the default): CYD with resistive and capacitive touch (detected at runtime), `CYD_BUTTONS`, `CYD_BATTERY_ADC`, `USE_ESPNOW`, `USE_LOVYANGFX`.

`thcdisplay` is a separate firmware for an optional display on the THC controller board: a resistive ESP32-2432S028R wired by P1 (UART0, 115200, `src/ThcWire.h`), with only the THC running screen and THC Setup. Its code is in `src/thcdisplay/`; it shares `THC.cpp` and `THCSetupScene.cpp` (`#ifdef THC_DISPLAY`), so build both environments after changing those. `ThcWire.h` and `ThcLinkProtocol.h` must stay identical to the THC firmware's copies.

`s3pendant` is the same pendant firmware on the Waveshare ESP32-S3-Touch-LCD-3.5B (320x480 AXS15231B over QSPI, 16 MB flash, 8 MB PSRAM). Board code is in `src/s3/` (`S3_PENDANT`); layouts and buttons are still shared through `Hardware2432.cpp`. Scenes draw on a 240x320 picture in PSRAM, which a task on core 0 enlarges 4/3 and sends as whole frames. Wiring is in `docs/S3-Wiring.md`, flash layout in `partitions_s3.csv`. With `-DDEV_SCREEN_SERIAL` the board sends screen pictures and takes test taps over USB (`s3_dev_serial()`). Build environments one at a time, or with separate `PLATFORMIO_BUILD_DIR`s.

Transports to FluidNC (`src/Transport.h`): wired UART (the default) or ESP-NOW, chosen on the first-boot screen or with Settings > Switch Mode. The Wi-Fi/WebSocket link, its access-point setup page and the Wi-Fi OTA update were removed (unreliable; as in dJOS1475/FluidDial-CYD v2.2.0). Firmware is updated over USB or with the web installer. The OTA partition layout is unchanged.

Useful dev flag (commented out in `platformio.ini`): `-DDEV_SKIP_TO_SCENE=<sceneInstance>`. Others still in the code: `-DDEV_SKIP_TO_ESPNOW_PAIRING`, `-DDEV_SIMULATED_CONNECT`, `-DDEV_ALARM_TEST` (pretends a low battery).

## CYD pin assignments

### Fixed for all CYD variants

| Function | GPIO |
|---|---|
| TFT SPI MOSI / MISO / SCLK | 13 / 12 / 14 (HSPI) |
| TFT DC | 2 |
| TFT CS | 15 |
| Board-select / BOOT button | 0 (read at startup) |
| Battery ADC (`CYD_BATTERY_ADC`) | 39 (multiplier 1534/1000, 11 dB attenuation) |
| Speaker (SPEAK connector, `Beeper.cpp`, low battery alarm) | 26 (DAC 2) |

### Per variant (set in `init_resistive_cyd()` / `init_capacitive_cyd()`)

| Function | Resistive CYD | Capacitive CYD |
|---|---|---|
| Touch | XPT2046 soft-SPI: SCLK 25, MOSI 32, MISO 39, CS 33 | CST816S I2C0: SDA 33, SCL 32, RST 25 |
| Backlight (PWM ch 7) | 21 | 27 |
| Encoder A / B | 22 / 27 | 22 / 21 |
| Red (left) button, `red_button_pin` | 4 | 4 |
| Blue (centre) button, `centre_button_pin` | 17 | 17 |
| Yellow (right) button, `yellow_button_pin` | 16 | 16 |
| Rotary push button, `rotary_button_pin` | — | 35 (input only, needs an external pull-up) |

The rotary push button opens the highlighted icon on the main menu. On screens with on-screen buttons it drives the hand-wheel button mode in `Scene.cpp`: the first push rings a button, the wheel moves the ring, and the second push presses that button.

Buttons are active-low with `INPUT_PULLUP`. GPIOs 4/16/17 are the on-board RGB LED pins (R/G/B), so the LED can't be used when buttons are wired.

### FluidNC UART (`Hardware2432.hpp`)

Pendant RX (FNC TX) on GPIO 1, pendant TX (FNC RX) on GPIO 3, UART0, so the USB serial port is taken and there is no debug output. The baud rate is `FNC_BAUD`, default 1000000 (`SystemArduino.cpp`). The UART is only initialised when the pendant is in UART connection mode. Otherwise it connects over ESP-NOW (see `docs/ESP-NOW.md`).
