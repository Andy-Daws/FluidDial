// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#pragma once

#include "Config.h"
#include "Encoder.h"

// minimum refresh rate in milliseconds - moved here for access in all builds
constexpr static const int UPDATE_RATE_MS = 30;

#include <Arduino.h>
#include <LittleFS.h>
extern Stream&             debugPort;
void init_fnc_uart(int uart_num, int tx_pin, int rx_pin);

#include "LovyanGFX.h"
#include "Touch_Class.hpp"

#define WHITE TFT_WHITE
#define BLACK TFT_BLACK
#define RED TFT_RED
#define YELLOW TFT_YELLOW
#define BLUE TFT_BLUE
#define LIGHTGREY TFT_LIGHTGREY
#define DARKGREY TFT_DARKGREY
#define GREEN TFT_GREEN
#define NAVY TFT_NAVY
#define CYAN TFT_CYAN
#define ORANGE TFT_ORANGE
#define BROWN TFT_BROWN
#define MAROON TFT_MAROON


// Colour of the left (purple) button: its on-screen circle and image
// (data/purple_button.png) and its legend text. Bright purple, RGB565 of
// (170, 60, 255); was RED. RED is still used for alarms and warnings.
// Blue on-screen button (the centre button on the Homing scene): circle fill
// and legend colour, RGB565 of (0, 120, 255). Image: data/blue_button.png.
#define BUTTON_BLUE 0x03DF

// Ring round the selected main-menu icon: dark orange, RGB565 of (210, 90, 0)
// (ORANGE, 255,165,0, was too close to the Jog and Plasma icons)
#define HILITE_ORANGE 0xD2C0

#ifndef PURPLE
#    define PURPLE 0xA9FF
#endif

// Colour of the Jog scene's pink on-screen button (data/pink_button.png)
// and its legend text. Hot pink, RGB565 of (255, 102, 178).
#ifndef PINK
#    define PINK 0xFB36
#endif

int  battery_level();    // Returns 0-100, or -1 if no battery
bool battery_charging(); // Returns true while charging via USB
int adc_millivolts(int pin);
int battery_adc_millivolts();
int battery_millivolts();

extern LGFX_Device&     display;
extern LGFX_Sprite      canvas;
extern m5::Touch_Class& touch;

// Low-memory tracking: call after a step; if the heap's lowest free figure
// fell during it, tag is remembered as where (shown on Settings > More)
void        mem_mark(const char* tag);
const char* mem_low_tag();

// Draw <name>.raw (pngname is the .png name; tools/png2raw.py makes the
// .raw) at x, y: its top-left, or its centre when centre is true. With
// transparent, black pixels are not drawn. False if there is no .raw file.
bool drawRawFile(LovyanGFX* dst, const char* pngname, int x, int y, bool centre, bool transparent);

// A new sprite holding the image (for copies kept in RAM, such as the menu
// icons): 16-colour when its .raw file is, else at the canvas depth. w, h
// size it only when there is no .raw file. Push it with transparent colour
// 0 (black). nullptr when it would leave less than 24 KB of heap free (draw
// from the file instead, and try again next time); delete it when done.
LGFX_Sprite* loadImageSprite(const char* pngname, int w, int h);

void drawPngFile(const char* filename, int x, int y);
void drawPngFile(LGFX_Sprite* sprite, const char* filename, int x, int y);

void init_system();

void ackBeep();

void dbg_write(uint8_t c);
void dbg_print(const char* s);
void dbg_println(const char* s);
void dbg_print(const std::string& s);
void dbg_println(const std::string& s);
void dbg_printf(const char* format, ...);

void update_events();
void delay_ms(uint32_t ms);

void resetFlowControl();

// Re-initialize the FluidNC UART driver. Hardware-specific; called from the
// link-recovery ladder in fnc_is_connected() when the link has gone silent
// long enough that draining + re-probing didn't help.
void reinit_fnc_uart();

extern bool round_display;

void system_background();

bool screen_encoder(int x, int y, int& delta);
bool screen_button_touched(bool pressed, int x, int y, int& button);
bool switch_button_touched(bool& pressed, int& button);

void deep_sleep(int us);

inline int display_short_side() {
    return (display.width() < display.height()) ? display.width() : display.height();
}

void base_display();
void set_layout(int n);
void next_layout(int delta);
extern int32_t layout_num;
extern int num_layouts;
void redrawButtons();
// Forget what is drawn, so that the next update_button_states() draws them all
void invalidateButtons();
// Redraw the on-screen buttons only if a button's look (Scene::buttonLook())
// differs from what is on screen.
void update_button_states();
// Hand-wheel button mode (Scene.cpp): the on-screen button ringed for the
// next hand-wheel push (0 purple, 1 orange, 2 green), or -1 when the mode is off.
int button_focus();
int scene_focus();  // scene target ringed by the hand wheel, -1 = none (Scene.h focusTargets())
// Draw the machine-state box in the on-screen button strip, for screens that
// hide the buttons (the home screen). Returns false when the current scene
// shows its buttons; the caller then draws the status in the sprite instead.
bool drawStatusInButtonStrip();
