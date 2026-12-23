// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// THC Setup: opened by the Setup button on the THC screen when the machine
// is Idle. Lists the torch height controller's settings (THC.h), as Plasma
// Setup lists the plasma ones: the hand wheel or the centre Next button moves
// the highlight, the right Select button opens the setting's own screen.
// Purple: Back, to THC.
//
// Each setting's screen (ThcValueScene) shows "THC Setup" on the first line
// and the setting's name on the second. The knob changes the value, wrapping
// round at each end (SmartTHC's ranges and steps). Centre (green): Enter
// stores it (NVS), sends it to the THC and goes back to THC Setup. Purple:
// Back, to THC Setup, and right (red): Exit, to the home screen, both leave
// the value as it was.
//
// The last line, Pair THC, opens the pairing screen (ThcPairScene). While a
// setting's screen is open the THC's reports do not change that value; a
// THC answer such as "busy" shows for a few seconds at the top.

#include "Scene.h"
#include "THC.h"
#include "ThcLink.h"
#include <Arduino.h>  // millis()
#include <string>

extern Scene menuScene;

// A short THC answer ("THC busy ..."), over the status line, for a few seconds
static void drawThcNotice() {
    const char* n = thc_link_notice();
    if (n) {
        canvas.fillRoundRect(4, 25, 232, 24, 6, BLACK);
        canvas.drawRoundRect(4, 25, 232, 24, 6, YELLOW);
        centered_text(n, 37, YELLOW, TINY);
    }
}

// -- One setting's screen ----------------------------------------------------

class ThcValueScene : public Scene {
    int         _param;
    float       _orig         = 0;  // value when the screen opened, put back by Back / Exit
    const char* _shown_notice = nullptr;

public:
    ThcValueScene(int param) : Scene(thc_param_name(param), 4), _param(param) {}

    void onEntry(void* arg) override {
        _orig             = thc_params[_param];
        thc_editing_param = _param;  // the THC's reports leave it alone
    }

    void onExit() override { thc_editing_param = -1; }

    void onPoll() override {
        if (thc_link_notice() != _shown_notice) {
            _shown_notice = thc_link_notice();
            reDisplay();
        }
    }

    // Purple: Back, to THC Setup without the change
    void onPurpleButtonPress() override {
        thc_params[_param] = _orig;
        pop_scene();
    }

    // Centre (green): Enter, store the value, back to THC Setup
    void onDialButtonPress() override {
        save_thc_param(_param);
        pop_scene();
    }

    // Right (red): Exit, to the home screen without the change
    void onGreenButtonPress() override {
        thc_params[_param] = _orig;
        activate_at_top_level(&menuScene);
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void onEncoder(int delta) override {
        thc_params[_param] = thc_param_step(_param, thc_params[_param], delta);
        reDisplay();
    }

    ButtonLook buttonLook(int i) override {
        return i == 1 ? ButtonLook::Green : i == 2 ? ButtonLook::Red : ButtonLook::Normal;
    }

    void reDisplay() override {
        background();
        drawMenuTitle("THC Setup");
        centered_text(name(), 36, WHITE, TINY);
        centered_text(thc_param_text(_param, thc_params[_param]).c_str(), 100, WHITE, MEDIUM);
        centered_text("Turn the knob to adjust", 132, LIGHTGREY, TINY);
        centered_text(thc_param_step_hint(_param).c_str(), 152, LIGHTGREY, TINY);
        centered_text(thc_param_range_hint(_param).c_str(), 172, LIGHTGREY, TINY);
        centered_text("loops round at each end", 192, LIGHTGREY, TINY);
        drawButtonLegends("Back", "Exit", "Enter", GREEN, RED);
        drawThcNotice();
        drawError();
        refreshDisplay();
    }
};

ThcValueScene thcSetVoltageScene(SetVoltage);
ThcValueScene thcVoltCorrectionScene(VoltCorrection);
ThcValueScene thcCutSpeedScene(CutSpeed);
ThcValueScene thcSpeedThresholdScene(SpeedThreshold);
ThcValueScene thcKpScene(PidKp);
ThcValueScene thcKiScene(PidKi);
ThcValueScene thcKdScene(PidKd);

static Scene* const thc_value_scenes[NUM_THC_PARAMS] = { &thcSetVoltageScene, &thcVoltCorrectionScene, &thcCutSpeedScene,
                                                         &thcSpeedThresholdScene, &thcKpScene, &thcKiScene, &thcKdScene };

// -- Pair THC ----------------------------------------------------------------
//
// Not paired: opening the screen starts the search (the pendant broadcasts
// its pairing request; the THC answers inside its 2-minute window after
// power-on or a 3 s hold of its BOOT button). Paired: centre Re-pair starts
// a new search, right (red) Forget deletes the pairing. Purple: Back, which
// stops a search and keeps the pairing there was.

class ThcPairScene : public Scene {
    ThcPairState _shown = ThcPairState::Idle;
    uint32_t     _drawn_ms = 0;

public:
    ThcPairScene() : Scene("Pair THC", 4) {}

    void onEntry(void* arg) override {
        if (thc_link_running() && !thc_link_paired()) {
            thc_link_start_pairing();
        }
        reDisplay();
    }

    // Stops a search (the pairing there was stays); after Done, back to Idle
    void onExit() override { thc_link_cancel_pairing(); }

    void onPurpleButtonPress() override { pop_scene(); }

    // Centre: Re-pair (paired), or search again after a stop
    void onDialButtonPress() override {
        if (thc_link_running() && !searching()) {
            thc_link_start_pairing();
            reDisplay();
        }
    }

    // Right (red): Forget the THC
    void onGreenButtonPress() override {
        if (thc_link_paired() && !searching()) {
            thc_link_forget();
            reDisplay();
        }
    }

    void onPoll() override {
        uint32_t now = millis();
        if (thc_link_pair_state() != _shown || now - _drawn_ms >= 1000) {
            reDisplay();
        }
    }

    static bool searching() {
        ThcPairState s = thc_link_pair_state();
        return s == ThcPairState::Searching || s == ThcPairState::Confirming;
    }

    ButtonLook buttonLook(int i) override {
        return i == 2 && thc_link_paired() && !searching() ? ButtonLook::Red : ButtonLook::Normal;
    }

    void reDisplay() override {
        _shown    = thc_link_pair_state();
        _drawn_ms = millis();
        background();
        drawMenuTitle("THC Setup");
        centered_text(name(), 36, WHITE, TINY);

        const char* centre = "";
        const char* right  = "";
        if (!thc_link_running()) {
            centered_text("The THC link works in", 90, LIGHTGREY, TINY);
            centered_text("ESP-NOW mode only", 110, LIGHTGREY, TINY);
            centered_text("(Settings > Switch Mode)", 130, LIGHTGREY, TINY);
        } else if (_shown == ThcPairState::Searching) {
            centered_text("Searching for the THC...", 76, YELLOW, TINY);
            centered_text("Power the THC on, or hold", 106, LIGHTGREY, TINY);
            centered_text("its BOOT button 3 seconds:", 126, LIGHTGREY, TINY);
            centered_text("it accepts pairing for", 146, LIGHTGREY, TINY);
            centered_text("2 minutes after that", 166, LIGHTGREY, TINY);
        } else if (_shown == ThcPairState::Confirming) {
            centered_text("Found the THC,", 100, YELLOW, TINY);
            centered_text("checking the link...", 120, YELLOW, TINY);
        } else if (thc_link_paired()) {
            centered_text(_shown == ThcPairState::Done ? "Paired" : "Paired with", 76, GREEN, TINY);
            centered_text(thc_link_thc_mac(), 100, WHITE, TINY);
            if (*thc_link_thc_firmware()) {
                centered_text((std::string("SmartTHC ") + thc_link_thc_firmware()).c_str(), 122, LIGHTGREY, TINY);
            }
            centered_text(thc_linked() ? "THC link OK" : "THC not heard", 150, thc_linked() ? GREEN : YELLOW, TINY);
            centre = "Re-pair";
            right  = "Forget";
        } else {
            centered_text("Not paired", 100, LIGHTGREY, TINY);
            centre = "Pair";
        }
        drawButtonLegends("Back", right, centre, WHITE, RED);
        drawError();
        refreshDisplay();
    }
};

ThcPairScene thcPairScene;

// -- The list ----------------------------------------------------------------

class THCSetupScene : public Scene {
    static constexpr int TOP   = 71;  // centre of the first line
    static constexpr int PITCH = 19;  // as Plasma Setup: all eight fit
    static constexpr int PAIR  = NUM_THC_PARAMS;  // the last line: Pair THC
    static constexpr int ROWS  = NUM_THC_PARAMS + 1;

    int         _sel           = 0;
    const char* _shown_notice  = nullptr;
    uint32_t    _shown_changes = 0;

public:
    THCSetupScene() : Scene("THC Setup", 4) {}

    // Back to THC starts the list at the top next time
    void onPurpleButtonPress() override {
        _sel = 0;
        pop_scene();
    }

    // Centre: Next, wrapping to the top after the last setting
    void onDialButtonPress() override { select(_sel + 1); }

    // Right: Select, the highlighted setting's screen
    void onGreenButtonPress() override { push_scene(_sel == PAIR ? &thcPairScene : thc_value_scenes[_sel]); }

    // Redraw for a THC answer, and when the THC's settings arrive
    void onPoll() override {
        if (thc_link_notice() != _shown_notice || thc_params_changes != _shown_changes) {
            reDisplay();
        }
    }

    // Hand wheel: up and down the list, wrapping past either end
    void onEncoder(int delta) override { select(_sel + delta); }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void select(int n) {
        n = ((n % ROWS) + ROWS) % ROWS;
        if (n == _sel) {
            return;
        }
        _sel = n;
        reDisplay();
    }

    void reDisplay() override {
        _shown_notice  = thc_link_notice();
        _shown_changes = thc_params_changes;
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();

        for (int i = 0; i < ROWS; i++) {
            int  y  = TOP + i * PITCH;
            bool on = i == _sel;
            if (on) {
                canvas.fillRoundRect(8, y - PITCH / 2, 224, PITCH, 6, BLUE);
            }
            if (i == PAIR) {
                text("Pair THC", 12, y, on ? WHITE : LIGHTGREY, TINY, middle_left);
                const char* v = !thc_link_running() ? "ESP-NOW only" : thc_link_paired() ? "Paired" : "Not paired";
                text(v, 228, y, WHITE, TINY, middle_right);
                continue;
            }
            text(thc_param_name(i), 12, y, on ? WHITE : LIGHTGREY, TINY, middle_left);
            std::string v = thc_param_text(i, thc_params[i]);
            size_t      u = v.find("/min");
            if (u != std::string::npos) {
                v.replace(u, 4, "/m");  // as Plasma Setup's Frame Speed: fits the row
            }
            text(v.c_str(), 228, y, WHITE, TINY, middle_right);
        }

        drawButtonLegends("Back", "Select", "Next");
        drawThcNotice();
        drawError();
        refreshDisplay();
    }
};

THCSetupScene thcSetupScene;
