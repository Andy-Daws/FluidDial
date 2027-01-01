// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// THC status and settings: see THC.h. Ranges, steps and defaults are
// SmartTHC's (Config.h, main.cpp handleParameterAdjustment()).

#include "THC.h"
#include "FluidNCModel.h"  // inInches
#include "NVS.h"
#include "ThcLink.h"
#include <Arduino.h>  // millis()
#include <cmath>
#include <cstdio>

ThcStatus thc_status;
int       thc_editing_param = -1;
uint32_t  thc_params_changes = 0;

bool thc_linked() {
    uint32_t rx = thc_status.rx_ms;  // read before millis(): a report may arrive in between
    return rx != 0 && millis() - rx < THC_LINK_TIMEOUT_MS;
}

void thc_status_received(const ThcStatus& s) {
    thc_status       = s;
    uint32_t now     = millis();
    thc_status.rx_ms = now ? now : 1;  // 0 means never; not later than now, or thc_linked() is false until then
}

const char* thc_state_text(ThcState s) {
    switch (s) {
        case ThcState::Idle: return "Idle";
        case ThcState::WaitArc: return "Wait Arc";
        case ThcState::WaitRelay: return "Wait Relay";
        case ThcState::Active: return "Active";
        case ThcState::SpeedLow: return "Slow: Hold";
        case ThcState::AntiDive: return "Anti-Dive";
        case ThcState::SpikeHold: return "Spike Hold";
        case ThcState::Off: return "Off";
        case ThcState::Fault: return "Fault";
    }
    return "?";
}

namespace {
    struct ParamDef {
        const char* name;
        const char* key;  // NVS, value x 1000
        float       min, max, step, def;
    };
    // Cut speed in mm/min here; in inches it steps 5 in/min, 5 to 390 in/min
    const ParamDef PARAMS[NUM_THC_PARAMS] = {
        { "Set Voltage", "setV", 50, 200, 1, 110 },
        { "V Correction", "vCorr", 0.5f, 2.0f, 0.01f, 1.0f },
        { "Cut Speed", "cutSpd", 100, 10000, 100, 1300 },
        { "Speed Thresh", "spdThr", 0, 1, 0.1f, 0.8f },
        { "PID Kp", "kp", 0, 1500, 1, 30 },
        { "PID Ki", "ki", 0, 50, 0.5f, 7.5f },
        { "PID Kd", "kd", 0, 100, 0.5f, 2 },
    };
    constexpr float IN_SPEED_MIN = 5, IN_SPEED_MAX = 390, IN_SPEED_STEP = 5;  // in/min

    nvs_handle_t thc_nvs = 0;

    // v + delta steps, wrapped into min..max (all in the same units)
    float wrap_step(float v, int delta, float min, float max, float step) {
        int count = (int)lroundf((max - min) / step) + 1;
        int n     = (int)lroundf((v - min) / step) + delta;
        n         = ((n % count) + count) % count;
        return min + n * step;
    }

    // A figure without trailing zeros: 0.5, 7.5, 30
    std::string num(float v, int decimals) {
        char buf[24];
        snprintf(buf, sizeof(buf), "%.*f", decimals, v);
        return buf;
    }
}

float thc_params[NUM_THC_PARAMS] = { 110, 1.0f, 1300, 0.8f, 30, 7.5f, 2 };

const char* thc_param_name(int p) {
    return p >= 0 && p < NUM_THC_PARAMS ? PARAMS[p].name : "";
}

std::string thc_param_text(int p, float v) {
    switch (p) {
        case SetVoltage: return num(v, 0) + "V";
        case VoltCorrection: return num(v, 2);
        case CutSpeed:
            return inInches ? num(lroundf(v / 25.4f), 0) + "in/min" : num(v, 0) + "mm/min";
        case SpeedThreshold: return num(v * 100.0f, 0) + "%";
        case PidKp: return num(v, 0);
        default: return num(v, 1);  // Ki, Kd
    }
}

float thc_param_step(int p, float v, int delta) {
    const ParamDef& d = PARAMS[p];
    if (p == CutSpeed && inInches) {
        return wrap_step(v / 25.4f, delta, IN_SPEED_MIN, IN_SPEED_MAX, IN_SPEED_STEP) * 25.4f;
    }
    return wrap_step(v, delta, d.min, d.max, d.step);
}

std::string thc_param_step_hint(int p) {
    if (p == CutSpeed && inInches) {
        return "5in/min a click";
    }
    return thc_param_text(p, PARAMS[p].step) + " a click";
}

std::string thc_param_range_hint(int p) {
    if (p == CutSpeed && inInches) {
        return "5 to 390in/min";
    }
    const ParamDef& d = PARAMS[p];
    std::string from = thc_param_text(p, d.min);
    size_t      u    = from.find("mm/min");
    if (u != std::string::npos) {
        from.erase(u);  // the unit once: "100mm/min to 10000mm/min" is wider than the screen
    }
    return from + " to " + thc_param_text(p, d.max);
}

void load_thc_settings() {
    if (!thc_nvs) {
        thc_nvs = nvs_init("thc");
    }
    for (int p = 0; p < NUM_THC_PARAMS; ++p) {
        thc_params[p] = PARAMS[p].def;
        int32_t v;
        if (thc_nvs && nvs_get_i32(thc_nvs, PARAMS[p].key, &v) == ESP_OK) {
            float f = v / 1000.0f;
            if (f >= PARAMS[p].min && f <= PARAMS[p].max) {
                thc_params[p] = f;
            }
        }
    }
}

void thc_cache_param(int p) {
    ++thc_params_changes;
    if (!thc_nvs) {
        thc_nvs = nvs_init("thc");
    }
    if (thc_nvs && p >= 0 && p < NUM_THC_PARAMS) {
        nvs_set_i32(thc_nvs, PARAMS[p].key, (int32_t)lroundf(thc_params[p] * 1000.0f));
        nvs_commit(thc_nvs);
    }
}

void save_thc_param(int p) {
    thc_cache_param(p);
    thc_link_send_param(p);  // waits for the link if the THC is not heard yet
}
