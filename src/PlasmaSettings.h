// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma settings, and how pausing a cut is handled.
//
// Not saved yet: a plasma setup screen will set them. The pierce height is
// pierce_height_mm (GcodeState.h), also taken from a file's header.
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
//   $/parking/enable              Z Home Enabled (a powered Z; parking also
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
extern TorchSpindle torch_spindle;
const char*         torch_spindle_name();  // its config.yaml section name

// Torch light delay, seconds: after the torch is lit (resume from a pause,
// restart from Backup) before the cut goes on. Default 0.25 s.
extern float torch_delay_s;

// Z height (work coordinates, mm) the torch was cutting at: the Z of the
// last status report while a job was moving. A restart from Backup lowers
// Z to it after the torch delay.
extern float cut_height_mm;

// Write the parking and torch-delay settings to FluidNC. Call when Idle,
// just before a job is started.
void plasma_config_for_run();

// FluidNC's work offset (WCO), mm, from the status reports: machine
// position = work position + WCO
extern float wco_mm[6];
