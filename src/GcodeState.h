// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// G-code modal state, followed line by line through a file: where the tool
// is (work coordinates, mm) and the modes a line relies on. Used by the
// Backup screen to move the table back to the start of a chosen line and to
// restart the job there with the same modes.
//
// Only what a restart needs is followed: G0-G3, G17-G19, G20/G21, G54-G59,
// G90/G91, F, S, M3/M4/M5 (and M2/M30, which turn the torch off). A file
// that starts in G91 is followed from (0, 0, 0); G53 moves are ignored.

#pragma once
#include <string>
#include <cstdint>

struct GState {
    float   x = 0, y = 0, z = 0;  // tool position, work coordinates, mm
    float   feed  = 0;            // F, in the file's units per minute
    float   speed = 0;            // S
    uint8_t motion   = 0;         // 0..3: G0, G1, G2, G3
    uint8_t plane    = 17;        // 17, 18 or 19
    uint8_t wcs      = 0;         // 0..5: G54..G59
    uint8_t torch    = 5;         // 3 or 4 (M3 / M4, torch on) or 5 (off)
    bool    inches   = false;     // G20
    bool    absolute = true;      // G90
};

// The code of a line for sending: comments ("( )" and ";") and white space
// removed, upper case, a leading '/' (block delete) dropped. Empty for a
// blank or comment-only line, and for '$' / '%' lines, which are not G-code.
std::string gcode_clean(const std::string& raw);

// A G-code number at p: optional sign, digits, optional '.' and digits. *end
// is set past it (to p if there is none). Use this, not strtof(): with the
// spaces removed, "G0X1.5" would read as the hex float "0X1.5", losing the
// G0 and the X word.
float gcode_num(const char* p, const char** end);

// Follow one raw file line
void gstate_line(GState& s, const std::string& raw);
// The same for a line already passed through gcode_clean() (not cleaned again)
void gstate_line_clean(GState& s, const std::string& code);

// Pierce height, mm (work Z above the material surface), used by Backup and
// parking when the table has a powered Z (Z Axis Enabled on Plasma
// Setup). Set on Plasma Setup and saved (PlasmaSettings.h).
extern float pierce_height_mm;

// Program header: each time a file is opened to run (the scan before Run,
// RunCode.cpp) the saved plasma settings go back into use, then comments in
// its first 200 lines replace them for that job (case ignored; spaces, '='
// or ':' before the value):
//   "pierce height 0.14"   pierce_height_mm, in the file's units
//   "cut height 0.06"      cut_height_mm, in the file's units
//   "torch delay 0.3"      torch_delay_s, seconds ("300 ms": milliseconds);
//   "pierce delay 0.3"     the same
//   "torch mode PWM"       torch_spindle: Relay, OnOff, PWM, PlasmaSpindle
// File units: "(Units = inch)" or G20 there means inches, else mm.
// begin, then the first lines in order, then end (which applies them).
void header_begin();
void header_line(const std::string& raw);
void header_end();
// Saved settings, then the header read by the last header_end() again: at
// Run, when the file was read earlier (on opening its Preview)
void header_apply();
