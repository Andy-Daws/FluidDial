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
// stores it (NVS) and goes back to THC Setup. Purple: Back, to THC Setup,
// and right (red): Exit, to the home screen, both leave the value as it was.

#include "Scene.h"
#include "THC.h"
#include <string>

extern Scene menuScene;

// -- One setting's screen ----------------------------------------------------

class ThcValueScene : public Scene {
    int   _param;
    float _orig = 0;  // value when the screen opened, put back by Back / Exit

public:
    ThcValueScene(int param) : Scene(thc_param_name(param), 4), _param(param) {}

    void onEntry(void* arg) override { _orig = thc_params[_param]; }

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

// -- The list ----------------------------------------------------------------

class THCSetupScene : public Scene {
    static constexpr int TOP   = 71;  // centre of the first line
    static constexpr int PITCH = 19;  // as Plasma Setup: all seven fit

    int _sel = 0;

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
    void onGreenButtonPress() override { push_scene(thc_value_scenes[_sel]); }

    // Hand wheel: up and down the list, wrapping past either end
    void onEncoder(int delta) override { select(_sel + delta); }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void select(int n) {
        n = ((n % NUM_THC_PARAMS) + NUM_THC_PARAMS) % NUM_THC_PARAMS;
        if (n == _sel) {
            return;
        }
        _sel = n;
        reDisplay();
    }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();

        for (int i = 0; i < NUM_THC_PARAMS; i++) {
            int  y  = TOP + i * PITCH;
            bool on = i == _sel;
            if (on) {
                canvas.fillRoundRect(8, y - PITCH / 2, 224, PITCH, 6, BLUE);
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
        drawError();
        refreshDisplay();
    }
};

THCSetupScene thcSetupScene;
