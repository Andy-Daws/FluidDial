// Pendant-wide settings, saved in NVS (namespace "settings") so they
// survive a restart. Call load_global_settings() once at startup.

#pragma once

// Z home enable: whether the Z axis is homed. Default off.
// Saved as NVS key "zHomeEnable" (1 = on, 0 = off).
// Set on Plasma Setup > Z Axis. When off, the Homing scene shows only X and
// Y and its Home button sends "$HXY"; when on, it shows X, Y and Z and sends
// "$H".
extern bool z_home_enable;

// Z jog enable: whether the Jog scene shows (and so can jog) Z. Default on.
// Saved as NVS key "zJogEnable". Set on Plasma Setup > Z Jog. Always off
// while Z Axis is disabled: disabling Z Axis turns it off (and saves that),
// and Z Jog is greyed on Plasma Setup until Z Axis is enabled again.
extern bool z_jog_enable;

// THC enable: whether a torch height controller (SmartTHC-ESP32) is fitted.
// Default off. Saved as NVS key "thcEnable". Set on Plasma Setup > THC.
// When off, the THC icon on the main menu is greyed out and does nothing.
// Always off while Z Axis is disabled, like Z Jog: the THC works by moving Z.
// When on, Preview's Run asks first if the file has no probing (G38.x).
extern bool thc_enable;

// Pendant units: inInches (FluidNCModel.h). Saved as NVS key "unitsInches"
// (1 = inches, 0 = mm), default mm. Toggled by the orange "mm/in" button on
// the Status screen, independent of FluidNC's G20/G21.
void set_pendant_inches(bool inches);  // sets inInches and saves it

#ifdef S3_PENDANT
// Sleep timer: minutes without use until the pendant powers off; 0 = never.
// Saved as NVS key "sleepMinutes". Set on Settings > Sleep Timer.
extern int sleep_minutes;
void       set_sleep_minutes(int minutes);  // sets and saves it

// Shake to wake: how hard to shake, 1 (light) to SHAKE_EFFORT_MAX (hard).
// Saved as NVS key "shakeEffort". Set on Settings > Shake to Wake.
constexpr int SHAKE_EFFORT_MAX = 10;
extern int    shake_effort;
void          set_shake_effort(int effort);  // sets and saves it
#endif

void load_global_settings();
void set_z_home_enable(bool enable);  // sets the flag and saves it (off also turns Z Jog and THC off)
void set_z_jog_enable(bool enable);   // sets the flag and saves it
void set_thc_enable(bool enable);     // sets the flag and saves it
