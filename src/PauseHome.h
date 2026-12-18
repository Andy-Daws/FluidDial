// "Pause Home" position: X, Y and Z saved by the Pause Home button on the
// Homing scene, and returned to with the physical blue button (Scene.cpp).
// Held in RAM only: all three are 0 at every startup.

#pragma once

#include "FluidNCModel.h"  // pos_t, myAxes[]

// Work position (as shown on the DRO, in the machine's units at the time of
// saving: mm or inches), fixed point x10000 (pos_t / e4_t: 12.5 mm is stored
// as 125000).
extern pos_t pause_home_x;
extern pos_t pause_home_y;
extern pos_t pause_home_z;
extern bool  pause_home_saved;  // false until Pause Home is first pressed
extern bool  home_pressed;      // false until the green Home button sends a home command

// Copy the current X, Y and Z work position into the Pause Home variables
void save_pause_home();

// Back to the saved position, in work coordinates: X / Y with a G0 rapid,
// Z with a G1 at the safe Z feed (ZSafe.h, Z_SAFE_FEED_MM_PER_MIN). Z moves first
// if the saved Z is higher than the current Z, otherwise last, so the torch
// is never lowered before the X/Y move. Allowed once Pause Home has been
// pressed or the green Home button (Homing scene) has been pressed; until
// then it does nothing. After Home alone (nothing saved) it goes to work
// X 0, Y 0 only and leaves Z where it is.
void goto_pause_home();
