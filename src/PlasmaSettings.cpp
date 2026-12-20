// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma settings: see PlasmaSettings.h.

#include "PlasmaSettings.h"
#include "GcodeState.h"    // pierce_height_mm
#include "Settings.h"      // z_home_enable
#include "FluidNCModel.h"  // send_linef()

TorchSpindle torch_spindle = TorchSpindle::Relay;
float        torch_delay_s = 0.25f;
float        cut_height_mm = 0.0f;
float        wco_mm[6]     = { 0, 0, 0, 0, 0, 0 };

// Parking pull-out distance: larger than any lift, so the lift always ends
// at the parking target (the pierce height)
static const float PULLOUT_ALL_MM = 1000.0f;

const char* torch_spindle_name() {
    switch (torch_spindle) {
        case TorchSpindle::Relay: return "Relay";
        case TorchSpindle::OnOff: return "OnOff";
        case TorchSpindle::PWM: return "PWM";
        case TorchSpindle::PlasmaSpindle: return "PlasmaSpindle";
    }
    return "Relay";
}

void plasma_config_for_run() {
    // Parking: only with a powered Z
    send_linef("$/parking/enable=%s", z_home_enable ? "true" : "false");
    if (z_home_enable) {
        send_linef("$/parking/target_mpos_mm=%.3f", wco_mm[2] + pierce_height_mm);
        send_linef("$/parking/pullout_distance_mm=%.0f", PULLOUT_ALL_MM);
    }
    // Torch delay: a fixed wait for the switched types; PlasmaSpindle waits
    // for its arc-OK input instead
    if (torch_spindle != TorchSpindle::PlasmaSpindle) {
        send_linef("$/%s/spinup_ms=%d", torch_spindle_name(), (int)(torch_delay_s * 1000.0f + 0.5f));
    }
}
