// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma: placeholder scene, opened by tapping the plasma logo in the centre
// of the main menu. Title, status and bottom button legends as for the other
// scenes; add functionality here.

#include "Scene.h"
#include "RunCode.h"
#include <string>

extern Scene menuScene;
extern Scene backupScene;
extern Scene plasmaSetupScene;

class PlasmaScene : public Scene {
public:
    PlasmaScene() : Scene("Plasma", 4) {}

    // A job is running (or held part way): the screen stays on Plasma
    bool jobRunning() { return myJobActive || state == Cycle || state == Hold || state == DoorOpen || state == DoorClosed; }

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
            case DoorOpen:
                // Parking (Z lifting or returning): reset once it has stopped
                _abort_pending = true;
                _abort_start   = millis();
                _hold_seen     = 0;
                break;
            case Hold:
            case DoorClosed:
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

    // A job that runs to the end (no longer running, machine Idle) goes back
    // to the home screen. An abort goes there already (abortReset()); a job
    // that ends in an Alarm stays here so the alarm can be seen.
    bool _was_running = false;

    void onEntry(void* arg) override { _was_running = jobRunning(); }

    void onPoll() override {
        bool running = jobRunning();
        if (_was_running && !running && state == Idle && !_abort_pending) {
            _was_running = false;
            activate_at_top_level(&menuScene);
            return;
        }
        _was_running = running;
        if (!_abort_pending) {
            return;
        }
        uint32_t now = millis();
        if (state == Hold || state == DoorClosed) {
            if (_hold_seen == 0) {
                _hold_seen = now ? now : 1;
            } else if (now - _hold_seen >= ABORT_HOLD_MS) {
                abortReset();
                return;
            }
        } else if (state != Cycle && state != DoorOpen) {
            _abort_pending = false;  // stopped some other way (reset, alarm)
            return;
        }
        if (now - _abort_start >= ABORT_TIMEOUT_MS) {
            abortReset();
        }
    }

    // Orange (centre): "Backup" while the job is paused (held or parked),
    // opening the Backup screen; "Setup" when Idle, opening Plasma Setup;
    // greyed otherwise. Both screens' Back return here.
    void onDialButtonPress() override {
        if (job_paused()) {
            ackBeep();
            push_scene(&backupScene);
        } else if (state == Idle) {
            ackBeep();
            push_scene(&plasmaSetupScene);  // its Back returns here
        }
    }


    void onStateChange(state_t old_state) override { request_redisplay(); }

    // Something for Abort to stop (see onGreenButtonPress())
    bool can_abort() {
        return state == Cycle || state == Hold || state == DoorOpen || state == DoorClosed || state == Homing || state == Jog;
    }

    // The right (Abort) button is drawn red (data/red_button.png) while there
    // is something to abort, greyed with no legend otherwise (Idle, Alarm);
    // the left (Back) one blanked while a job runs; the centre one greyed
    // unless it is Backup (job paused) or Setup (Idle)
    ButtonLook buttonLook(int i) override {
        if (i == 2) {
            return can_abort() ? ButtonLook::Red : ButtonLook::Blanked;
        }
        if (i == 1 && !job_paused() && state != Idle) {
            return ButtonLook::Blanked;
        }
        if (i == 0 && jobRunning()) {
            return ButtonLook::Blanked;
        }
        return ButtonLook::Normal;
    }

    // Status reports (job %) arrive here
    void onDROChange() override { reDisplay(); }

    // Running code, below the progress bar (drawRunningCode() in Drawing.cpp)
    static const int CODE_Y = 90;  // top of the first row

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        drawProgressBar(66);  // job %, just below the status bar
        drawRunningCode(CODE_Y);
        drawButtonLegends(jobRunning() ? "" : "Back", can_abort() ? "Abort" : "", job_paused() ? "Backup" : state == Idle ? "Setup" : "", ORANGE, RED);  // right legend in red
        drawError();
        refreshDisplay();
        update_button_states();  // blank / restore Back as the job starts / ends, Backup as it pauses / resumes
    }
};

PlasmaScene plasmaScene;
