// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma settings: see PlasmaSettings.h.

#include "PlasmaSettings.h"
#include "GcodeState.h"    // pierce_height_mm
#include "Settings.h"      // z_home_enable
#include "FluidNCModel.h"  // send_linef()
#include "NVS.h"
#include <cmath>

TorchSpindle torch_spindle = TorchSpindle::Relay;
float        torch_delay_s = 0.25f;
float        cut_height_mm = 1.5f;
int          frame_speed_mm_min = 0;  // File
float        wco_mm[6]     = { 0, 0, 0, 0, 0, 0 };

// Parking pull-out distance: larger than any lift, so the lift always ends
// at the parking target (the pierce height)
static const float PULLOUT_ALL_MM = 1000.0f;

const char* torch_spindle_name() {
    return torch_spindle_name(torch_spindle);
}

const char* torch_spindle_name(TorchSpindle s) {
    switch (s) {
        case TorchSpindle::Relay: return "Relay";
        case TorchSpindle::OnOff: return "OnOff";
        case TorchSpindle::PWM: return "PWM";
        case TorchSpindle::PlasmaSpindle: return "PlasmaSpindle";
    }
    return "Relay";
}

const char* torch_spindle_label(TorchSpindle s) {
    switch (s) {
        case TorchSpindle::OnOff: return "On / Off";
        case TorchSpindle::PlasmaSpindle: return "Plasma Spindle";
        default: return torch_spindle_name(s);
    }
}

static nvs_handle_t plasma_nvs = 0;

// Saved copies (NVS), restored by use_saved_plasma_settings()
static float        saved_pierce_mm = 3.8f;
static float        saved_delay_s   = 0.25f;
static TorchSpindle saved_mode      = TorchSpindle::Relay;
static float        saved_cut_mm    = 0.0f;
static int          saved_frame_mm  = 0;

static bool open_plasma_nvs() {
    if (!plasma_nvs) {
        plasma_nvs = nvs_init("plasma");
    }
    return plasma_nvs != 0;
}

void load_plasma_settings() {
    saved_pierce_mm = pierce_height_mm;
    saved_delay_s   = torch_delay_s;
    saved_mode      = torch_spindle;
    saved_cut_mm    = cut_height_mm;
    saved_frame_mm  = frame_speed_mm_min;
    if (open_plasma_nvs()) {  // else NVS unavailable: keep the defaults
        int32_t v;
        if (nvs_get_i32(plasma_nvs, "pierceUm", &v) == ESP_OK) {
            saved_pierce_mm = v / 1000.0f;
        }
        if (nvs_get_i32(plasma_nvs, "delayMs", &v) == ESP_OK) {
            saved_delay_s = v / 1000.0f;
        }
        if (nvs_get_i32(plasma_nvs, "torchMode", &v) == ESP_OK && v >= 0 && v < NUM_TORCH_SPINDLES) {
            saved_mode = (TorchSpindle)v;
        }
        if (nvs_get_i32(plasma_nvs, "cutUm", &v) == ESP_OK && cut_height_ok(v / 1000.0f)) {
            saved_cut_mm = v / 1000.0f;
        }
        if (nvs_get_i32(plasma_nvs, "frameMm", &v) == ESP_OK && (v == 0 || v >= FRAME_SPEED_MIN_MM)) {
            saved_frame_mm = v > FRAME_SPEED_MAX_MM ? FRAME_SPEED_MAX_MM : v;  // saved under an older, higher limit
        }
    }
    use_saved_plasma_settings();
}

void use_saved_plasma_settings() {
    pierce_height_mm = saved_pierce_mm;
    torch_delay_s    = saved_delay_s;
    torch_spindle    = saved_mode;
    cut_height_mm    = saved_cut_mm;
    frame_speed_mm_min = saved_frame_mm;
}

void save_plasma_setting(PlasmaSetting s) {
    const char* key;
    int32_t     v;
    switch (s) {
        case PlasmaSetting::PierceHeight:
            saved_pierce_mm = pierce_height_mm;
            key             = "pierceUm";
            v               = (int32_t)lroundf(pierce_height_mm * 1000.0f);
            break;
        case PlasmaSetting::TorchDelay:
            saved_delay_s = torch_delay_s;
            key           = "delayMs";
            v             = (int32_t)lroundf(torch_delay_s * 1000.0f);
            break;
        case PlasmaSetting::TorchMode:
            saved_mode = torch_spindle;
            key        = "torchMode";
            v          = (int32_t)torch_spindle;
            break;
        case PlasmaSetting::FrameSpeed:
            saved_frame_mm = frame_speed_mm_min;
            key            = "frameMm";
            v              = frame_speed_mm_min;
            break;
        default:
            saved_cut_mm = cut_height_mm;
            key          = "cutUm";
            v            = (int32_t)lroundf(cut_height_mm * 1000.0f);
            break;
    }
    if (open_plasma_nvs()) {
        nvs_set_i32(plasma_nvs, key, v);  // NVS skips an unchanged value
        nvs_commit(plasma_nvs);
    }
}

int plasma_config_for_run() {
    int n = 1;
    // Parking: only with a powered Z
    send_linef("$/parking/enable=%s", z_home_enable ? "true" : "false");
    if (z_home_enable) {
        send_linef("$/parking/target_mpos_mm=%.3f", wco_mm[2] + pierce_height_mm);
        send_linef("$/parking/pullout_distance_mm=%.0f", PULLOUT_ALL_MM);
        n += 2;
    }
    // Torch delay: a fixed wait for the switched types; PlasmaSpindle waits
    // for its arc-OK input instead
    if (torch_spindle != TorchSpindle::PlasmaSpindle) {
        send_linef("$/%s/spinup_ms=%d", torch_spindle_name(), (int)(torch_delay_s * 1000.0f + 0.5f));
        ++n;
    }
    return n;
}
