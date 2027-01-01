// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// The Waveshare ESP32-S3-Touch-LCD-3.5B (env:s3pendant). Hardware2432.cpp
// holds what the boards share (layouts, buttons) and calls these in place of
// the CYD's own set-up. Wiring: docs/S3-Wiring.md.

#pragma once

#include <LovyanGFX.hpp>

constexpr static const int S3_ENC_A      = 47;
constexpr static const int S3_ENC_B      = 48;
constexpr static const int S3_RED_BTN    = 39;  // left
constexpr static const int S3_BLUE_BTN   = 40;  // centre
constexpr static const int S3_YELLOW_BTN = 41;  // right
constexpr static const int S3_ROTARY_BTN = 42;
constexpr static const int S3_BOOT_BTN   = 0;

// The board's I2C bus, for the main loop only. A read gives -1 on failure
// again: after Wire.end()
constexpr static const int S3_I2C_SDA = 8;
constexpr static const int S3_I2C_SCL = 7;
void s3_i2c_begin(bool again = false);
bool s3_i2c_write(uint8_t addr, uint8_t reg, uint8_t value);
int  s3_i2c_read(uint8_t addr, uint8_t reg);
bool s3_i2c_read(uint8_t addr, uint8_t reg, uint8_t* data, int n);
// While the motion sensor measures, the normal I2C driver hangs for a second
// now and then: use SoftI2C.h for it meanwhile. Touch is off then, as reading
// both by turns loses touches, and in the end all of them.
void s3_i2c_soft(bool on);

// Start the I2C devices, display and touch, and give the display to dev.
// dev is then a 240x320 screen like the CYD's, shown enlarged 4/3.
bool s3_init_display(LGFX_Device& dev);

#ifdef DEV_SCREEN_SERIAL
void s3_dev_serial();  // from the main loop
#endif

// Display off (before power-off)
void s3_display_sleep();

// From the AXP2101 power chip. Level 0-100 or -1, millivolts or -1 (no battery)
int  s3_battery_level();
bool s3_usb_power();  // powered by USB, whether or not it is charging
bool s3_speaker_amp(bool on);
int  s3_battery_millivolts();
bool s3_battery_charging();
