// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// THC: opened by the THC icon on the main menu (greyed out unless Plasma
// Setup > THC is Enabled). The Plasma screen (PlasmaScene.h: title, status,
// job progress bar, the same buttons and hand wheel), with the torch height
// controller's running values in place of the toolpath, most important
// first:
//   Arc Voltage   measured; green within 2V of the set voltage, else yellow
//   Set Voltage   the target in use (the saved THC Setup value with no link)
//   State         Active / held (why) / Idle / Off / Fault
//   Z Correction  the THC's Z change from the cut height
//   Speed         X/Y speed; yellow below the threshold (height held)
//   THC Link      OK, or No link (no report for THC_LINK_TIMEOUT_MS)
// "--" while there is no link. Centre Setup (Idle) opens THC Setup.

#include "PlasmaScene.h"
#include "THC.h"
#include <cmath>
#include <cstdio>

extern Scene thcSetupScene;

class THCScene : public PlasmaScene {
    uint32_t _shown_rx   = 0;  // the report on screen
    bool     _shown_link = false;

    static constexpr int ROW_TOP   = 94;  // centre of the first row
    static constexpr int ROW_PITCH = 21;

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

    static int state_color(ThcState s) {
        switch (s) {
            case ThcState::Active: return GREEN;
            case ThcState::Fault: return RED;
            case ThcState::Idle:
            case ThcState::Off: return WHITE;
            default: return YELLOW;  // waiting or holding
        }
    }

public:
    THCScene() : PlasmaScene("THC") {}

    Scene* setupScene() override { return &thcSetupScene; }

    // Redraw when a THC report arrives or the link comes or goes
    void onPoll() override {
        PlasmaScene::onPoll();
        if (current_scene != this) {
            return;  // the job ended: back on the menu
        }
        bool link = thc_linked();
        if (link != _shown_link || (link && thc_status.rx_ms != _shown_rx)) {
            request_redisplay();
        }
    }

    void drawBody() override {
        const ThcStatus& s    = thc_status;
        bool             link = thc_linked();
        _shown_link           = link;
        _shown_rx             = s.rx_ms;
        const std::string none("--");

        float target = link ? s.target_v : thc_params[SetVoltage];
        bool  near   = fabsf(s.arc_v - target) <= 2.0f;
        row(0, "Arc Voltage", link ? fmt("%.1fV", s.arc_v) : none, !link ? WHITE : near ? GREEN : YELLOW);
        row(1, "Set Voltage", fmt("%.1fV", target), WHITE);
        row(2, "State", link ? thc_state_text(s.state) : none, link ? state_color(s.state) : WHITE);
        std::string z = inInches ? fmt("%+.3f\"", s.z_mm / 25.4f) : fmt("%+.2fmm", s.z_mm);
        row(3, "Z Correction", link ? z : none, WHITE);
        std::string spd = inInches ? fmt("%.0fin/min", s.speed_mm_min / 25.4f) : fmt("%.0fmm/min", s.speed_mm_min);
        row(4, "Speed", link ? spd : none, link && s.speed_mm_min < s.thresh_mm_min ? YELLOW : WHITE);
        row(5, "THC Link", link ? "OK" : "No link", link ? GREEN : RED);
    }
};

THCScene thcScene;
