// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "Scene.h"
#include "ConfigItem.h"
#include "MultiJogScene.h"

extern Scene statusScene;

#define HOMING_N_AXIS 6

// TEMPORARY while testing the device: the "Invalid State For Homing" warning
// (shown instead of the axis letters when the machine is not Idle, Homing,
// Alarm or Jog, e.g. Disconnected) is turned off, so the letters always show.
// Set to 1 (or build with -DHOMING_INVALID_STATE_WARNING=1) to restore it.
#ifndef HOMING_INVALID_STATE_WARNING
#    define HOMING_INVALID_STATE_WARNING 0
#endif

static int homing_axis_count() {
    if (n_axes <= 0) {
        return 3;
    }
    return n_axes < HOMING_N_AXIS ? n_axes : HOMING_N_AXIS;
}

IntConfigItem homing_cycles[HOMING_N_AXIS] = {
    { "$/axes/x/homing/cycle" },
    { "$/axes/y/homing/cycle" },
    { "$/axes/z/homing/cycle" },
    { "$/axes/a/homing/cycle" },
    { "$/axes/b/homing/cycle" },
    { "$/axes/c/homing/cycle" },
};
BoolConfigItem homing_allows[HOMING_N_AXIS] = {
    { "$/axes/x/homing/allow_single_axis" },
    { "$/axes/y/homing/allow_single_axis" },
    { "$/axes/z/homing/allow_single_axis" },
    { "$/axes/a/homing/allow_single_axis" },
    { "$/axes/b/homing/allow_single_axis" },
    { "$/axes/c/homing/allow_single_axis" },
};

int  homed_axes = 0;
bool is_homed(int axis) {
    return homed_axes & (1 << axis);
}
void set_axis_homed(int axis) {
    homed_axes |= 1 << axis;
    request_redisplay();
}

void detect_homing_info() {
    clear_config_requests();
    for (int i = 0; i < homing_axis_count(); i++) {
        homing_cycles[i].init();
        homing_allows[i].init();
    }
    homed_axes = 0;
}
bool homes_in_all(int axis) {
    return homing_cycles[axis].known() && homing_cycles[axis].get() != 0;
}

bool has_home_all_axes() {
    for (int axis = 0; axis < homing_axis_count(); ++axis) {
        if (homes_in_all(axis)) {
            return true;
        }
    }
    return false;
}

bool have_homing_info() {
    for (int i = 0; i < homing_axis_count(); ++i) {
        if (!homing_cycles[i].known() || !homing_allows[i].known()) {
            return false;
        }
    }
    return true;
}

// The Homing scene reuses the Jog scene (MultiJogScene.h): the same row of
// axis letters, the same axis selection (tap a letter; touch and hold to add
// or remove axes) and hand-wheel jogging of the selected axes, using the jog
// mode and rate set on the Jog scene. There is no Jog Rate button or mode
// toggle here.
class HomingScene : public MultiJogScene {
private:
    int _auto = false;

public:
    HomingScene() : MultiJogScene("Homing") {}

    bool has_jog_rate_button() override { return false; }

    void onEntry(void* arg) override {
        const char* s = static_cast<const char*>(arg);
        if (state == Idle && _auto) {
            pop_scene();
        }
        _auto = s && strcmp(s, "auto") == 0;
        // Jog with the settings saved on the Jog scene
        multiJogScene.load_settings();
        copy_jog_settings_from(multiJogScene);
        if (!have_homing_info()) {
            schedule_action(detect_homing_info);
        }
    }

    void onStateChange(state_t old_state) override {
#ifdef AUTO_HOMING_RETURN
        if (old_state == Homing && state == Idle && _auto) {
            pop_scene();
            return;
        }
#endif
        reDisplay();
    }
    // Button layout:
    //   purple (left) = Back, in every state (any jog is cancelled on exit)
    //   orange (centre) = no action, no label
    //   green (right) = Home All in Idle or Alarm
    // Hold / Resume are on the physical yellow button (Scene.cpp).
    // No on-screen E-Stop (the physical red button is the stop) and no
    // Unlock/Reset here: clear an alarm with Enable on the Status scene.
    void onGreenButtonPress() override {
        if ((state == Idle || state == Alarm) && has_home_all_axes()) {
            send_line("$H");
        }
    }
    void onDialButtonPress() override {}  // no Zero All here
    void onRightFlick() override {}       // no flick to the Files scene

    // The hand wheel jogs the selected axes, only when FluidNC can jog
    // (Idle, or already jogging). In Alarm or while homing it does nothing.
    void onEncoder(int delta) override {
        if (state == Idle || state == Jog) {
            MultiJogScene::onEncoder(delta);
        }
    }

    bool valid_state() { return state == Idle || state == Homing || state == Alarm || state == Jog; }

    void reDisplay() override {
        background();
        drawMenuTitle(name());
        drawStatus();

        if (state != Jog && _cancelling) {
            _cancelling = false;
        }
        const char* grnLabel = "";
        if (HOMING_INVALID_STATE_WARNING && !valid_state()) {
            centered_text("Invalid State", 105, WHITE, MEDIUM);
            centered_text("For Homing", 145, WHITE, MEDIUM);
        } else if (_cancelling || _cancel_held) {
            centered_text("Jog Canceled", 120, RED, MEDIUM);
        } else {
            drawAxisLetters();
            if (state == Jog) {
                centered_text("Touch to cancel jog", 185, YELLOW, TINY);
            } else if ((state == Idle || state == Alarm) && have_homing_info() && has_home_all_axes()) {
                grnLabel = "Home All";
            }
        }
        drawButtonLegends("Back", grnLabel, "");

        refreshDisplay();
    }
};
HomingScene homingScene;
