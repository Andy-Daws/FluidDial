// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// thcdisplay build: the running screen, shown from power-on. The pendant's
// THC screen (THCScene.cpp) without the job status, progress bar and pause,
// which need FluidNC. The state and the arc voltage take their place, large.
// Centre: Setup (THC Setup), with the arc off.

#include "DisplayApp.h"
#include "../Scene.h"
#include "../THC.h"
#include "../FluidNCModel.h"  // inInches
#include <cmath>
#include <cstdio>
#include <string>

extern Scene& thcSetupSceneRef;

int thc_state_color(ThcState s) {
    switch (s) {
        case ThcState::Active: return GREEN;
        case ThcState::Fault: return RED;
        case ThcState::Idle:
        case ThcState::Off: return WHITE;
        default: return YELLOW;  // waiting or holding
    }
}

void draw_thc_state() {
    bool link = thc_linked();
    centered_text(link ? thc_state_text(thc_status.state) : "No link", 45, link ? thc_state_color(thc_status.state) : RED, MEDIUM);
}

bool thc_can_set_up() {
    return thc_linked() && (thc_status.state == ThcState::Idle || thc_status.state == ThcState::Fault);
}

class ThcRunScene : public Scene {
    uint32_t _shown_rx   = 0;
    bool     _shown_link = false;

    static constexpr int ROW_TOP   = 132;
    static constexpr int ROW_PITCH = 23;

    static void row(int i, const char* label, const std::string& value, int color) {
        int y = ROW_TOP + i * ROW_PITCH;
        text(label, 12, y, LIGHTGREY, TINY, middle_left);
        text(value.c_str(), 228, y, color, TINY, middle_right);
    }

    static std::string fmt(const char* f, float v) {
        char buf[24];
        snprintf(buf, sizeof(buf), f, v);
        return buf;
    }

public:
    ThcRunScene() : Scene("THC") {}

    void onDialButtonPress() override {
        if (thc_can_set_up()) {
            push_scene(&thcSetupSceneRef);
        }
    }

    // Only the centre button is used here
    ButtonLook buttonLook(int i) override { return i == 1 ? ButtonLook::Normal : ButtonLook::Hidden; }

    void onPoll() override {
        bool link = thc_linked();
        if (link != _shown_link || (link && thc_status.rx_ms != _shown_rx)) {
            request_redisplay();
        }
    }

    void reDisplay() override {
        const ThcStatus& s    = thc_status;
        bool             link = thc_linked();
        _shown_link           = link;
        _shown_rx             = s.rx_ms;
        const std::string none("--");

        background();
        drawMenuTitle("THC");
        draw_thc_state();

        // Measured arc voltage: green within 2 V of the target while the THC
        // is holding the height, yellow when further off
        int color = WHITE;
        if (link && s.state == ThcState::Active) {
            color = fabsf(s.arc_v - s.target_v) <= 2.0f ? GREEN : YELLOW;
        }
        centered_text((link ? fmt("%.1fV", s.arc_v) : none).c_str(), 92, link ? color : LIGHTGREY, LARGE);

        row(0, "Set Voltage", link ? fmt("%.0fV", s.target_v) : none, WHITE);
        std::string z = inInches ? fmt("%+.3f\"", s.z_mm / 25.4f) : fmt("%+.2fmm", s.z_mm);
        row(1, "Z Correction", link ? z : none, WHITE);
        std::string spd = inInches ? fmt("%.0fin/min", s.speed_mm_min / 25.4f) : fmt("%.0fmm/min", s.speed_mm_min);
        row(2, "Speed", link ? spd : none, link && s.arc_ok && s.speed_mm_min < s.thresh_mm_min ? YELLOW : WHITE);

        drawButtonLegends("", "", thc_can_set_up() ? "Setup" : "");
        refreshDisplay();
    }
};

ThcRunScene thcRunScene;
Scene&      thcRunSceneRef = thcRunScene;
