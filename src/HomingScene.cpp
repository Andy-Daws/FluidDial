// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "Scene.h"
#include "ConfigItem.h"
#include "MultiJogScene.h"
#include "Settings.h"  // z_home_enable
#include "PauseHome.h"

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

bool table_homed = false;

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

// X and Y can be homed on their own ("$HXY"): both have
// homing/allow_single_axis: true in the FluidNC config
bool can_home_xy() {
    return homing_allows[0].known() && homing_allows[0].get() && homing_allows[1].known() && homing_allows[1].get();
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

    // "Saved" shown for SAVED_MS after Pause Home, in place of the Z Home
    // label (half way between the axis letters and the buttons)
    static const uint32_t SAVED_MS      = 1000;
    bool                  _saved_shown  = false;
    uint32_t              _saved_until  = 0;

public:
    HomingScene() : MultiJogScene("Homing") {}

    bool has_jog_rate_button() override { return false; }
    bool shows_jog_done() override { return false; }  // no Dynamic / Precise label here

    // "Z Home Enabled" / "Z Home Disabled" label, half way between the bottom
    // of the axis letters (about AXIS_ROW_Y + 31) and the button legend line
    // (y = 228). Tapping it toggles the global z_home_enable setting
    // (Settings.h) and saves it.
    static constexpr int Z_LABEL_Y      = (AXIS_ROW_Y + 31 + 228) / 2;  // 182
    static constexpr int Z_LABEL_HALF_H = 15;  // touch band half-height

    void drawZHomeLabel() {
        text(z_home_enable ? "Z Home Enabled" : "Z Home Disabled", display_short_side() / 2, Z_LABEL_Y,
             z_home_enable ? GREEN : RED, SMALL, middle_center);
    }
    // Z Home Disabled: show only X and Y, centred with the usual letter
    // spacing. Z Home Enabled: show every axis (X, Y and Z).
    int shown_axes() override {
        int n = num_axes();
        return (z_home_enable || n < 2) ? n : 2;
    }
    // A hidden axis must not stay selected (the hand wheel would jog it).
    // If nothing shown is left selected, select X.
    void drop_hidden_axes() {
        _selected_mask &= (1 << shown_axes()) - 1;
        if (_selected_mask == 0) {
            _selected_mask = 1 << 0;
        }
    }

    bool zHomeLabelTouched() { return std::abs(touchY - Z_LABEL_Y) <= Z_LABEL_HALF_H; }

    // Jog servicing (MultiJogScene) plus the end of the "Saved" message
    void onPoll() override {
        MultiJogScene::onPoll();
        if (_saved_shown && (int32_t)(millis() - _saved_until) >= 0) {
            _saved_shown = false;
            reDisplay();
        }
    }

    void onTouchClick() override {
        if (!_saved_shown && state != Jog && !_cancelling && zHomeLabelTouched()) {
            set_z_home_enable(!z_home_enable);  // toggle and save
            drop_hidden_axes();
            ackBeep();
            reDisplay();
            return;
        }
        MultiJogScene::onTouchClick();  // axis selection
    }

    void onEntry(void* arg) override {
        const char* s = static_cast<const char*>(arg);
        if (state == Idle && _auto) {
            pop_scene();
        }
        _auto = s && strcmp(s, "auto") == 0;
        refresh_units();  // FluidNC's current G20 / G21, for Pause Home
        // Jog with the settings saved on the Jog scene
        multiJogScene.load_settings();
        copy_jog_settings_from(multiJogScene);
        drop_hidden_axes();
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
    //   centre (drawn blue here, orange elsewhere) = "Pause Home": saves the
    //     current X, Y and Z work position in pause_home_x/y/z (PauseHome.h)
    //   green (right) = Home, in Idle or a homing alarm (Unhomed after a
    //     restart, or homing failed; see home_state_ok()). What it homes follows the
    //     global z_home_enable setting (the Z Home label):
    //       Z Home Enabled  -> "$H": the full homing cycle as configured in
    //                          FluidNC (X, Y and Z, in the configured cycle
    //                          order, so Z can lift first)
    //       Z Home Disabled -> "$HXY": X and Y only. Needs
    //                          homing/allow_single_axis: true on X and Y; if
    //                          either is false the label is blank and the
    //                          button does nothing.
    // Hold / Resume are on the physical yellow button (Scene.cpp).
    // No on-screen E-Stop (the physical red button is the stop) and no
    // Unlock/Reset here: clear an alarm with Enable on the Status scene.
    // States in which Home works: Idle, or an Alarm that homing itself clears
    // (alarm_is_homing(): 14 Unhomed, raised after FluidNC restarts when the
    // machine must be homed, and 6-9 homing failed, so homing can be retried).
    // Any other alarm (limit hit, reset during motion, ...) must be cleared
    // with Enable on the Status scene first.
    bool home_state_ok() { return state == Idle || (state == Alarm && alarm_is_homing()); }

    // Same conditions as the "Home" label in reDisplay(): the button does
    // something exactly when the label is shown.
    void onGreenButtonPress() override {
        if (!home_state_ok() || !have_homing_info() || _cancelling) {
            return;
        }
        if (z_home_enable) {
            if (has_home_all_axes()) {
                send_line("$H");
                home_pressed = true;  // allows the physical blue button
            }
        } else if (can_home_xy()) {
            send_line("$HXY");
            home_pressed = true;  // allows the physical blue button
        }
    }
    // Button looks on this scene only:
    //   orange (centre) is drawn blue (data/blue_button.png)
    //   green is blanked out (dark grey, no label) in an Alarm that homing does
    //   not clear (see home_state_ok())
    ButtonLook buttonLook(int i) override {
        if (i == 1) {
            return ButtonLook::Blue;
        }
        if (i == 2 && state == Alarm && !alarm_is_homing()) {
            return ButtonLook::Blanked;
        }
        return ButtonLook::Normal;
    }
    // Pause Home: save the current X, Y and Z (no Zero All here). Needs a
    // connection, so the saved values are real positions.
    void onDialButtonPress() override {
        if (state != Disconnected) {
            save_pause_home();
            ackBeep();
            _saved_shown = true;
            _saved_until = millis() + SAVED_MS;
            reDisplay();
        }
    }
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
        drawStatus(true);  // Jog drawn as Idle: no flicker while hand-wheel jogging

        if (state != Jog && _cancelling) {
            _cancelling = false;
        }
        const char* grnLabel = "";
        if (HOMING_INVALID_STATE_WARNING && !valid_state()) {
            centered_text("Invalid State", 105, WHITE, MEDIUM);
            centered_text("For Homing", 145, WHITE, MEDIUM);
        } else {
            // No "Jog Canceled" message (see MultiJogScene::reDisplay)
            drawAxisLetters();
            if (_saved_shown) {
                text("Saved", display_short_side() / 2, Z_LABEL_Y, BUTTON_BLUE, SMALL, middle_center);
            } else {
                drawZHomeLabel();
            }
            // Z Home Enabled: "$H" needs at least one axis in a homing cycle.
            // Z Home Disabled: "$HXY" needs allow_single_axis on X and Y.
            // While hand-wheel jogging (Jog) the label stays: the Idle/Jog
            // flips would otherwise flicker it. A press during Jog is ignored
            // by home_state_ok().
            if ((home_state_ok() || state == Jog) && have_homing_info() && (z_home_enable ? has_home_all_axes() : can_home_xy())) {
                // "Home Table" until the first homing after a FluidNC restart
                grnLabel = (!table_homed || (state == Alarm && lastAlarm == 14)) ? "Home\nTable" : "Home";
            }
        }
        drawButtonLegends("Back", grnLabel, "Set Pause\nHome", BUTTON_BLUE);
        update_button_states();  // blank / restore green on entering / leaving Alarm

        refreshDisplay();
    }
};
HomingScene homingScene;
