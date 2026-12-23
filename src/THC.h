// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// THC: the torch height controller (SmartTHC-ESP32: an ESP32-S3-DevKitC-1U
// with an external antenna on its u.FL socket, no display, in its own box
// outside the controller enclosure, on FluidNC's ESP-NOW channel). The pendant shows its running values (the THC
// screen, THCScene.cpp) and edits its settings (THC Setup,
// THCSetupScene.cpp).
//
// The ESP-NOW link to the THC is not written yet: thc_status stays empty
// (the THC screen shows "--" and "No link") until thc_status_received() is
// called with a report. The settings are saved in the pendant's NVS
// (namespace "thc"), to be sent to the THC once the link exists; the THC
// keeps its own saved copy so it also works without the pendant.

#pragma once

#include <cstdint>
#include <string>

// What the THC is doing (from its state machine and inhibit reasons)
enum class ThcState : uint8_t {
    Idle,       // no cut: FluidNC owns Z
    WaitArc,    // torch on, waiting for arc OK
    WaitRelay,  // handing Z over to the THC
    Active,     // correcting the height
    SpeedLow,   // below the speed threshold (corners): height held
    AntiDive,   // voltage dropped (a hole, the edge): height held
    SpikeHold,  // voltage spike: height held
    Off,        // THC switched off (enable input or the G-code)
    Fault,      // ADC invalid, watchdog, signal lost
};

struct ThcStatus {
    uint32_t rx_ms        = 0;  // millis() of the last report, 0 = none yet
    ThcState state        = ThcState::Idle;
    float    arc_v        = 0;  // measured arc voltage (corrected)
    float    target_v     = 0;  // set voltage in use
    float    z_mm         = 0;  // THC's Z correction from the cut height
    float    speed_mm_min = 0;  // measured X/Y speed
    float    thresh_mm_min = 0; // below this the height is held
    bool     arc_ok       = false;
};

extern ThcStatus thc_status;

static const uint32_t THC_LINK_TIMEOUT_MS = 1000;  // no report this long: link lost

bool        thc_linked();  // a report within THC_LINK_TIMEOUT_MS
const char* thc_state_text(ThcState s);
void        thc_status_received(const ThcStatus& s);  // for the ESP-NOW receiver

// The THC's saved settings (SmartTHC's seven), in list order
enum ThcParam { SetVoltage, VoltCorrection, CutSpeed, SpeedThreshold, PidKp, PidKi, PidKd, NUM_THC_PARAMS };

extern float thc_params[NUM_THC_PARAMS];  // in use; cut speed in mm/min, threshold as 0..1

const char* thc_param_name(int p);
std::string thc_param_text(int p, float v);         // in the pendant's units
float       thc_param_step(int p, float v, int delta);  // delta knob clicks, wrapping round
std::string thc_param_step_hint(int p);              // "1V a click"
std::string thc_param_range_hint(int p);             // "50V to 200V"

void load_thc_settings();        // once at start-up; missing keys keep the defaults
void save_thc_param(int p);      // thc_params[p] to NVS
