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

    // Buttons: left Back (Backup while the job is paused), centre Abort
    // (red, while there is something to stop; Setup when Idle), right
    // Pause / Resume (yellow, as the physical yellow button).

    // Left button: back to the main menu, also when opened by Run on the
    // file Preview (so not back to Files). While the job is paused (held or
    // parked) it is "Backup" (orange), opening the Backup screen (its Back
    // returns here). Disabled (blanked, no legend) while a job runs
    // otherwise: the operator watches the cut from here, and the menu would
    // also be slow with the job's code lines held in RAM.
    void onPurpleButtonPress() override {
        if (job_paused()) {
            ackBeep();
            push_scene(&backupScene);
            return;
        }
        if (jobRunning()) {
            return;
        }
        activate_at_top_level(&menuScene);
    }

    // Right button, yellow "Pause" / "Resume": what the physical yellow
    // button does (Scene.cpp). Pause with the safety-door command (FluidNC
    // parks: Z to the pierce height, torch off); Cycle Start resumes.
    bool can_pause() { return state == Cycle; }
    void onGreenButtonPress() override {
        if (can_pause()) {
            ackBeep();
            fnc_realtime(SafetyDoorEvent);
            fnc_realtime(StatusReport);
        } else if (job_paused()) {
            ackBeep();
            fnc_realtime(CycleStart);
            fnc_realtime(StatusReport);
        }
    }

    // Centre button, red "Abort": stop the running job.
    // A running cut is first feed-held so it decelerates under control and
    // FluidNC keeps its position, then a Reset (Ctrl-X) cancels the job (and
    // turns the torch off). Already held: reset at once. Jogging: jog cancel.
    // Homing: reset at once. Idle during a job (between moves): reset.
    // Otherwise (Idle with no job, Alarm): nothing to abort.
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

    void doAbort() {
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
            case Idle:
                // A job between moves (FluidNC reports Idle for a moment):
                // the Reset cancels it
                if (abort_shown()) {
                    abortReset();
                    break;
                }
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

    // "Setup" (centre) only once the machine has been Idle, with no job, for
    // SETUP_DELAY_MS: during a run FluidNC can report Idle for a moment
    // (between moves, or before the job shows as running), which made Setup
    // flash up and go again
    static constexpr uint32_t SETUP_DELAY_MS = 1500;
    uint32_t                  _idle_since    = 0;  // millis() when Idle began, 0 = not Idle
    bool                      _setup_shown   = false;
    bool                      _run_seen      = false;  // a job has run since the last steady Idle

    bool idle_no_job() { return state == Idle && !jobRunning(); }
    bool setup_ready() { return _idle_since != 0 && millis() - _idle_since >= SETUP_DELAY_MS; }

    void onEntry(void* arg) override {
        _was_running = jobRunning();
        // Opened while already Idle: Setup at once
        _idle_since  = idle_no_job() ? (millis() - SETUP_DELAY_MS) | 1 : 0;
        _setup_shown = setup_ready();
        _run_seen    = jobRunning();
    }

    void onPoll() override {
        if (!idle_no_job()) {
            _idle_since = 0;
        } else if (_idle_since == 0) {
            _idle_since = millis() | 1;
        }
        if (jobRunning()) {
            _run_seen = true;
        } else if (setup_ready()) {
            _run_seen = false;
        }
        if (setup_ready() != _setup_shown) {
            _setup_shown = setup_ready();
            request_redisplay();  // Setup appears (or goes)
        }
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

    // Centre: red "Abort" while there is something to stop (doAbort());
    // orange "Setup" when Idle (after SETUP_DELAY_MS), opening Plasma Setup
    // (its Back returns here); greyed otherwise.
    void onDialButtonPress() override {
        if (abort_shown()) {
            doAbort();
        } else if (_setup_shown) {
            ackBeep();
            push_scene(&plasmaSetupScene);
        }
    }


    void onStateChange(state_t old_state) override { request_redisplay(); }

    // Something for Abort to stop (see doAbort())
    bool can_abort() {
        return state == Cycle || state == Hold || state == DoorOpen || state == DoorClosed || state == Homing || state == Jog;
    }
    // Abort enabled: something to stop, or a job in its Idle moments (it
    // stays enabled until the machine has been Idle for SETUP_DELAY_MS, as
    // Setup waits, so it does not grey out and back during a run)
    bool abort_shown() {
        return can_abort() || (state == Idle && (jobRunning() || (_run_seen && !setup_ready())));
    }

    // Left: orange while it is Backup, blanked while a job runs otherwise.
    // Centre: red while it is Abort, orange Setup, greyed otherwise.
    // Right: yellow while there is a job to pause or resume, greyed otherwise.
    ButtonLook buttonLook(int i) override {
        if (i == 0) {
            return job_paused() ? ButtonLook::Orange : jobRunning() ? ButtonLook::Blanked : ButtonLook::Normal;
        }
        if (i == 1) {
            return abort_shown() ? ButtonLook::Red : _setup_shown ? ButtonLook::Normal : ButtonLook::Blanked;
        }
        return (can_pause() || job_paused()) ? ButtonLook::Yellow : ButtonLook::Blanked;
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
        bool        paused = job_paused();
        const char* left   = paused ? "Backup" : jobRunning() ? "" : "Back";
        const char* centre = abort_shown() ? "Abort" : _setup_shown ? "Setup" : "";
        const char* right  = can_pause() ? "Pause" : paused ? "Resume" : "";
        drawButtonLegends(left, right, centre, abort_shown() ? RED : ORANGE, YELLOW, paused ? ORANGE : PURPLE);
        drawError();
        refreshDisplay();
        update_button_states();  // blank / restore Back as the job starts / ends, Backup as it pauses / resumes
    }
};

PlasmaScene plasmaScene;
