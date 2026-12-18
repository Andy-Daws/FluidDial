// Pendant-wide settings, saved in NVS (namespace "settings") so they
// survive a restart. Call load_global_settings() once at startup.

#pragma once

// Z home enable: whether the Z axis is homed. Default off.
// Saved as NVS key "zHomeEnable" (1 = on, 0 = off).
// Toggled and shown by the label on the Homing scene. When off, the Homing
// scene shows only X and Y and its Home button sends "$HXY"; when on, it
// shows X, Y and Z and sends "$H".
extern bool z_home_enable;

// Pendant units: inInches (FluidNCModel.h). Saved as NVS key "unitsInches"
// (1 = inches, 0 = mm), default mm. Toggled by the orange "mm/in" button on
// the Status screen, independent of FluidNC's G20/G21.
void set_pendant_inches(bool inches);  // sets inInches and saves it

void load_global_settings();
void set_z_home_enable(bool enable);  // sets the flag and saves it
