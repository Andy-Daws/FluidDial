// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma Setup: opened by the orange Setup button on the Plasma screen when
// the machine is Idle. Lists the plasma settings (PlasmaSettings.h,
// GcodeState.h), one per line with a blank line between. The hand wheel or the
// centre Next button moves the highlight; the right Select button opens the
// highlighted setting's own screen. Purple: Back, to Plasma.
//
// Each setting's screen (PlasmaValueScene, one per setting) shows
// "Plasma Setup" on the first line and the setting's name on the second.
// Purple: Back, to Plasma Setup. Centre (green): Enter (data entry comes next).
// Right (red): Exit, to the home screen.

#include "Scene.h"
#include "PlasmaSettings.h"
#include "GcodeState.h"  // pierce_height_mm
#include <string>
#include <cstdio>

extern Scene menuScene;

namespace {
    enum Item { PierceHeight, TorchDelay, TorchMode, CutHeight, NUM_ITEMS };

    // Lengths in the pendant's units
    std::string length(float mm) {
        char buf[24];
        if (inInches) {
            snprintf(buf, sizeof(buf), "%.3f in", mm / 25.4f);
        } else {
            snprintf(buf, sizeof(buf), "%.2f mm", mm);
        }
        return buf;
    }

    const char* item_name(int i) {
        switch (i) {
            case PierceHeight:
                return "Pierce Height";
            case TorchDelay:
                return "Torch Delay";
            case TorchMode:
                return "Torch Mode";
            case CutHeight:
                return "Cut Height";
        }
        return "";
    }

    std::string item_value(int i) {
        char buf[24];
        switch (i) {
            case PierceHeight:
                return length(pierce_height_mm);
            case TorchDelay:
                snprintf(buf, sizeof(buf), "%.2f s", torch_delay_s);
                return buf;
            case TorchMode:
                return torch_spindle_name();
            case CutHeight:
                return length(cut_height_mm);
        }
        return "";
    }
}

// ── One setting's screen ────────────────────────────────────────────────────

class PlasmaValueScene : public Scene {
    int _item;

public:
    PlasmaValueScene(int item) : Scene(item_name(item), 4), _item(item) {}

    void onPurpleButtonPress() override { pop_scene(); }

    // Centre: Enter. Data entry for each setting is not written yet.
    void onDialButtonPress() override {}

    // Right: Exit, to the home screen
    void onGreenButtonPress() override { activate_at_top_level(&menuScene); }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    // Centre Enter green, right Exit red (buttons and legends)
    ButtonLook buttonLook(int i) override {
        if (i == 1) {
            return ButtonLook::Green;
        }
        if (i == 2) {
            return ButtonLook::Red;
        }
        return ButtonLook::Normal;
    }

    void reDisplay() override {
        background();
        drawMenuTitle("Plasma Setup");
        centered_text(name(), 36, WHITE, TINY);

        centered_text(item_value(_item).c_str(), 110, WHITE, MEDIUM);

        drawButtonLegends("Back", "Exit", "Enter", GREEN, RED);
        drawError();
        refreshDisplay();
    }
};

PlasmaValueScene pierceHeightScene(PierceHeight);
PlasmaValueScene torchDelayScene(TorchDelay);
PlasmaValueScene torchModeScene(TorchMode);
PlasmaValueScene cutHeightScene(CutHeight);

static Scene* const value_scenes[NUM_ITEMS] = { &pierceHeightScene, &torchDelayScene, &torchModeScene, &cutHeightScene };

// ── The list ────────────────────────────────────────────────────────────────

class PlasmaSetupScene : public Scene {
    static constexpr int TOP     = 74;  // centre of the first visible line
    static constexpr int PITCH   = 30;  // one line of text plus a blank line
    static constexpr int VISIBLE = 5;   // lines that fit above the buttons

    int _sel   = 0;
    int _first = 0;  // first visible item, when the list is longer than VISIBLE

public:
    PlasmaSetupScene() : Scene("Plasma Setup", 4) {}

    // Back to Plasma starts the list at the top next time; coming back from
    // a setting's screen keeps the highlight where it was
    void onPurpleButtonPress() override {
        _sel   = 0;
        _first = 0;
        pop_scene();
    }

    // Centre: Next, wrapping to the top after the last setting
    void onDialButtonPress() override { select((_sel + 1) % NUM_ITEMS); }

    // Right: Select, the highlighted setting's screen
    void onGreenButtonPress() override { push_scene(value_scenes[_sel]); }

    void onEncoder(int delta) override {
        int n = _sel + delta;
        if (n < 0) {
            n = 0;
        }
        if (n >= NUM_ITEMS) {
            n = NUM_ITEMS - 1;
        }
        select(n);
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void select(int n) {
        if (n == _sel) {
            return;
        }
        _sel = n;
        if (_sel < _first) {
            _first = _sel;
        }
        if (_sel >= _first + VISIBLE) {
            _first = _sel - VISIBLE + 1;
        }
        reDisplay();
    }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();

        for (int i = _first; i < NUM_ITEMS && i < _first + VISIBLE; i++) {
            int  y  = TOP + (i - _first) * PITCH;
            bool on = i == _sel;
            if (on) {
                canvas.fillRoundRect(8, y - 12, 224, 24, 6, BLUE);
            }
            text(item_name(i), 16, y, on ? WHITE : LIGHTGREY, TINY, middle_left);
            text(item_value(i).c_str(), 224, y, WHITE, TINY, middle_right);
        }

        drawButtonLegends("Back", "Select", "Next");
        drawError();
        refreshDisplay();
    }
};

PlasmaSetupScene plasmaSetupScene;
