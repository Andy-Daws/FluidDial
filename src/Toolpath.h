// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// The job's toolpath, drawn on the Simulate and Run screens in place of the
// code lines, as the Framing preview: the cutting moves to scale (rapids
// left out), and a green dot at the torch's work position.
//
// It is built line by line as the file is read: by the scan before Run
// (RunCode.cpp), or by Simulate itself when there is no card copy. Points
// are kept as 0.25 mm steps (int16, +/- 8 m), at most TOOLPATH_MAX of them
// (about 6 KB); past that, every other point is dropped and later points
// kept further apart, so a long file shows coarser.

#pragma once
#include <string>
#include "GcodeState.h"

static const int TOOLPATH_MAX = 1500;

void toolpath_begin(const std::string& path);  // a new file (drops the last)
void toolpath_add(const std::string& raw);     // its next raw line, in order
// Or, from a reader that follows the G-code state itself (RunCode.cpp): the
// line as gcode_clean() gave it and the state before and after it (cleaned
// and parsed once, for both)
void toolpath_step(const GState& before, const GState& after, const std::string& code);
void toolpath_clear();                         // drop it (memory back)
bool toolpath_matches(const std::string& path);  // held, for this file
bool toolpath_any();                           // has cutting moves

// Draw it in the box x, y, w, h (a grey round rect), the cuts in colour;
// with dot, a green dot at the torch's work position (kept in the box)
void drawToolpath(int x, int y, int w, int h, int colour, bool dot);
