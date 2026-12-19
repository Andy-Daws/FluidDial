// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma: placeholder scene, opened by tapping the plasma logo in the centre
// of the main menu. Title, status and bottom button legends as for the other
// scenes; add functionality here.

#include "Scene.h"
#include "RunCode.h"
#include <string>

extern Scene menuScene;

class PlasmaScene : public Scene {
public:
    PlasmaScene() : Scene("Plasma", 4) {}

    // A job is running (or held part way): the screen stays on Plasma
    bool jobRunning() { return myJobActive || state == Cycle || state == Hold; }

    // Purple (left) button: back to the main menu, also when opened by Run
    // on the file Preview (so not back to Files). Disabled (blanked, no
    // legend) while a job runs: the operator watches the cut from here, and
    // the menu would also be slow with the job's code lines held in RAM.
    void onPurpleButtonPress() override {
        if (jobRunning()) {
            return;
        }
        activate_at_top_level(&menuScene);
    }

    // Right button, red "Abort": stop the running job.
    // A running cut is first feed-held so it decelerates under control and
    // FluidNC keeps its position, then a Reset (Ctrl-X) cancels the job (and
    // turns the torch off). Already held: reset at once. Jogging: jog cancel.
    // Homing: reset at once. Idle / Alarm: nothing to abort.
    // Once the reset (or jog cancel) is sent, the main menu is shown.
    static const uint32_t ABORT_HOLD_MS    = 300;   // in Hold this long, then reset
    static const uint32_t ABORT_TIMEOUT_MS = 2000;  // reset anyway after this
    bool     _abort_pending = false;
    uint32_t _abort_start   = 0;
    uint32_t _hold_seen     = 0;

    void abortReset() {
        _abort_pending = false;
        fnc_realtime(Reset);
        fnc_realtime(StatusReport);
        // The job is over: give the running-code lines back now, before the
        // menu makes its icon copies (the next status report would do it,
        // but only after the menu is drawn)
        runcode_clear();
        activate_at_top_level(&menuScene);  // after an abort: back to the main menu
    }

    void onGreenButtonPress() override {
        switch (state) {
            case Cycle:
                fnc_realtime(FeedHold);
                fnc_realtime(StatusReport);
                _abort_pending = true;
                _abort_start   = millis();
                _hold_seen     = 0;
                break;
            case Hold:
            case Homing:
                abortReset();
                break;
            case Jog:
                fnc_realtime(JogCancel);
                ackBeep();
                activate_at_top_level(&menuScene);
                return;
            default:
                return;  // nothing running
        }
        ackBeep();
    }

    void onPoll() override {
        if (!_abort_pending) {
            return;
        }
        uint32_t now = millis();
        if (state == Hold) {
            if (_hold_seen == 0) {
                _hold_seen = now ? now : 1;
            } else if (now - _hold_seen >= ABORT_HOLD_MS) {
                abortReset();
                return;
            }
        } else if (state != Cycle) {
            _abort_pending = false;  // stopped some other way (reset, alarm)
            return;
        }
        if (now - _abort_start >= ABORT_TIMEOUT_MS) {
            abortReset();
        }
    }

    // Orange (centre) "Backup": no action yet
    void onDialButtonPress() override {}


    void onStateChange(state_t old_state) override { request_redisplay(); }

    // The right (Abort) button is drawn red in every state (data/red_button.png);
    // the left (Back) one blanked while a job runs
    ButtonLook buttonLook(int i) override {
        if (i == 2) {
            return ButtonLook::Red;
        }
        if (i == 0 && jobRunning()) {
            return ButtonLook::Blanked;
        }
        return ButtonLook::Normal;
    }

    // Status reports (job %) arrive here
    void onDROChange() override { reDisplay(); }

    // Running code, below the progress bar: the line FluidNC read last
    // (highlighted), one before it and three after. Only G-code lines are
    // listed; blank and comment-only lines were left out when the file was
    // read (RunCode.h). FluidNC reads ahead of the motion, so the highlighted
    // line can be a few moves ahead of the torch.
    static const int CODE_Y     = 90;   // top of the first row
    static const int CODE_ROW   = 22;   // row pitch
    static const int CODE_X     = 8;
    static const int CODE_W     = 240 - 2 * CODE_X;
    static const int CODE_ROWS  = 5;
    static const int CODE_FOCUS = 1;    // row of the current line

    void drawRunningCode() {
        extern const GFXfont* font[];  // Text.cpp
        int mid = CODE_Y + (CODE_ROWS * CODE_ROW) / 2;
        if (!myJobActive || !myJobFile[0]) {
            centered_text("No job running", mid, DARKGREY, TINY);
            return;
        }
        if (!runcode_matches(myJobFile)) {
            // Started some other way (not Run on the pendant's Preview)
            centered_text("Code not loaded", mid, DARKGREY, TINY);
            return;
        }
        uint32_t pos = (uint32_t)(myJobPercent * runcode_file_size() / 100.0f + 0.5f);
        int      cur = runcode_index_at(pos);
        if (cur < 0) {
            cur = 0;  // nothing read yet: the first line is next
        }
        int n = runcode_count();
        if (n == 0) {
            // Nothing kept: say why (the free memory when Run was pressed)
            if (runcode_truncated()) {
                centered_text("Code not loaded: low memory", mid - 10, DARKGREY, TINY);
                centered_text((std::to_string(runcode_start_free() / 1024) + " KB free").c_str(), mid + 12, DARKGREY, TINY);
            } else {
                centered_text("No G-code lines in file", mid, DARKGREY, TINY);
            }
            return;
        }
        canvas.setFont(font[TINY]);  // auto_text() measures with the current font
        for (int r = 0; r < CODE_ROWS; ++r) {
            int i = cur - CODE_FOCUS + r;
            int y = CODE_Y + r * CODE_ROW;
            if (i < 0) {
                continue;
            }
            if (i >= n) {
                if (i == n && runcode_truncated()) {
                    centered_text("(rest of file not loaded)", y + CODE_ROW / 2, DARKGREY, TINY);
                }
                break;
            }
            int color = LIGHTGREY;
            if (r == CODE_FOCUS) {
                drawRect(CODE_X - 4, y - 1, CODE_W + 8, CODE_ROW - 2, 4, NAVY);
                color = WHITE;
            } else if (r < CODE_FOCUS) {
                color = DARKGREY;  // already read
            }
            canvas.setFont(font[TINY]);
            auto_text(runcode_text(i), CODE_X, y + 1, CODE_W, color, TINY, top_left, false, false);
        }
    }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        drawProgressBar(66);  // job %, just below the status bar
        drawRunningCode();
        drawButtonLegends(jobRunning() ? "" : "Back", "Abort", "Backup", ORANGE, RED);  // right legend in red
        drawError();
        refreshDisplay();
        update_button_states();  // blank / restore Back as the job starts / ends
    }
};

PlasmaScene plasmaScene;
