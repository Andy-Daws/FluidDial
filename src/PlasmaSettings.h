// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma settings, and how pausing a cut is handled.
//
// Pierce height (pierce_height_mm, GcodeState.h), torch delay, torch mode and
// cut height. The variables hold the values in use. Saved copies live in NVS
// (namespace "plasma") and survive a restart:
//   start-up         load_plasma_settings(): saved values into use
//   Plasma Setup     a setting's screen changes the value in use; leaving the
//                    screen saves it (save_plasma_setting())
//   program loaded   use_saved_plasma_settings() first, then each setting the
//                    program's header gives replaces the value in use for
//                    that job (GcodeState.cpp); the saved values are kept
//   a cut stops      the cut height measured during it is saved
//
// Pause: the physical yellow button sends FluidNC the safety-door command
// (0x84) instead of a plain feed hold. FluidNC then runs its parking
// sequence (Parking.cpp):
//   pause:  motion stops; Z lifts to the pierce height; the torch goes off
//   resume: (yellow again: cycle start) Z back to the pierce height, the
//           torch relit, the torch delay, Z down to the height it was
//           cutting at, and the job carries on (still from FluidNC's SD card)
// FluidNC moves nothing while a job is held, so the parking sequence is the
// only way Z can move during a pause. Its settings are written from the
// pendant's variables before each job (plasma_config_for_run()):
//   $/parking/enable              Z Axis Enabled (a powered Z; parking also
//                                 needs Z homing in FluidNC's config)
//   $/parking/target_mpos_mm      the pierce height, as a machine position
//   $/parking/pullout_distance_mm large, so the lift always goes to the
//                                 target: the torch is relit there, before
//                                 the slow move down to the cut height
// Without parking (no powered Z) the torch still goes off and is relit,
// after the delay, on resume.
//
// Note: FluidNC lifts Z by the pull-out move before it turns the torch off,
// so the torch is still on during the lift (at pullout_rate_mm_per_min).

#pragma once
#include <cstdint>

// The FluidNC spindle type that drives the torch: the name of its section
// in config.yaml, which says where the torch delay is written.
//   Relay, OnOff, PWM: $/<name>/spinup_ms (a fixed wait after the torch is
//                      switched on, before motion goes on)
//   PlasmaSpindle:     no fixed wait; FluidNC waits for the arc-OK input
//                      instead (its arc_wait_ms is the longest wait)
enum class TorchSpindle : uint8_t { Relay, OnOff, PWM, PlasmaSpindle };
constexpr int       NUM_TORCH_SPINDLES = 4;
extern TorchSpindle torch_spindle;
const char*         torch_spindle_name();                // its config.yaml section name
const char*         torch_spindle_name(TorchSpindle s);  // any type's name
const char*         torch_spindle_label(TorchSpindle s); // shown on screen: "On / Off", "Plasma Spindle"

// Torch light delay, seconds: after the torch is lit (resume from a pause,
// restart from Backup) before the cut goes on. Default 0.25 s.
extern float torch_delay_s;

// Z height (work coordinates, mm) the torch was cutting at: the Z of the
// last status report while a job was moving with the torch on and Z Axis
// enabled, if in range (FluidNCModel.cpp). Default 1.5 mm. A restart from
// Backup lowers Z to it after the torch delay.
extern float cut_height_mm;
// Cut height range (as on its Plasma Setup screen). A measured or saved
// value outside it is not used.
constexpr float CUT_HEIGHT_MIN_MM = 0.01f;
constexpr float CUT_HEIGHT_MAX_MM = 5.0f;
inline bool     cut_height_ok(float mm) { return mm >= CUT_HEIGHT_MIN_MM && mm <= CUT_HEIGHT_MAX_MM; }

// Framing speed, mm/min: the feed the frame is traced at (Framing). 0 =
// "File": the file's highest cutting feed (1000 mm/min if it gives none).
// Set on Plasma Setup; a program's header does not change it.
extern int frame_speed_mm_min;
constexpr int FRAME_SPEED_MIN_MM = 250;    // mm/min (10 in/min in inches)
constexpr int FRAME_SPEED_MAX_MM = 2540;   // mm/min (100 in/min), the top step in mm and inches

// NVS keys (whole numbers, so no rounding drift):
//   pierceUm   pierce_height_mm in micrometres
//   delayMs    torch_delay_s in milliseconds
//   torchMode  torch_spindle (0 Relay, 1 OnOff, 2 PWM, 3 PlasmaSpindle)
//   cutUm      cut_height_mm in micrometres
//   frameMm    frame_speed_mm_min (0 = File)
enum class PlasmaSetting : uint8_t { PierceHeight, TorchDelay, TorchMode, CutHeight, FrameSpeed };
void load_plasma_settings();                // once at start-up; missing keys keep the defaults
void save_plasma_setting(PlasmaSetting s);  // the value in use becomes the saved one
void use_saved_plasma_settings();           // the saved values back into use

// Write the parking and torch-delay settings to FluidNC. Call when Idle,
// just before a job is started.
int plasma_config_for_run();  // the number of lines sent (each answered ok / error)

// FluidNC's work offset (WCO), mm, from the status reports: machine
// position = work position + WCO
extern float wco_mm[6];
