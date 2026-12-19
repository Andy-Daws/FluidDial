// Z (torch height) safety limits, shared by every pendant move of Z.
//
// - Jogging: Z always moves by the Precise step per hand-wheel click, never
//   by the Dynamic (wheel-speed) jog, and that step is capped at 0.1"
//   (2.54 mm; in mm the 10 mm Precise choice becomes 2.54 mm on Z), in
//   Dynamic and Precise mode, alone or with X / Y. See MultiJogScene.h.
// - Pause Home: the Z move is a G1 at Z_SAFE_FEED_MM_PER_MIN instead of a
//   G0 rapid. See PauseHome.cpp.
//
// FluidNC's own homing ($H) speed is set in its config, not here.

#pragma once

#include "e4math.h"
#include "GrblParserC.h"  // Z_AXIS (2)

// Largest Z step per hand-wheel click: 0.1" (2.54 mm), as e4 (x10000)
static const e4_t Z_MAX_STEP_INCH_E4 = 1000;   // 0.1 in
static const e4_t Z_MAX_STEP_MM_E4   = 25400;  // 2.54 mm

// Feed for the Pause Home Z move, mm/min (about 39 in/min)
static const int Z_SAFE_FEED_MM_PER_MIN = 1000;

// A Z step in the given units (e4), capped at 0.1"
inline e4_t z_safe_step(e4_t step, bool inches) {
    e4_t max_step = inches ? Z_MAX_STEP_INCH_E4 : Z_MAX_STEP_MM_E4;
    return step > max_step ? max_step : step;
}

// The Pause Home Z feed in the given units (e4)
inline e4_t z_safe_feed(bool inches) {
    e4_t mm = e4_from_int(Z_SAFE_FEED_MM_PER_MIN);
    return inches ? e4_mm_to_inch(mm) : mm;
}
