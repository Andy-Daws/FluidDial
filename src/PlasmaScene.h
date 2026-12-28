// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma: the job screen, opened by tapping the plasma logo in the centre of
// the main menu (and by Run on the file Preview). The class is here so the
// THC screen (THCScene.cpp) can be the same screen with its own body and
// Setup screen.

#pragma once

#include "Scene.h"
#include "RunCode.h"
#include "Toolpath.h"
#include <string>

extern Scene menuScene;
extern Scene backupScene;
extern Scene plasmaSetupScene;

class PlasmaScene : public Scene {
public:
    PlasmaScene(const char* name = "Plasma") : Scene(name, 4) {}

    // What a derived screen (THC, THCScene.cpp) changes: the centre Setup
    // button's screen, and the area below the progress bar
    virtual Scene* setupScene() { return &plasmaSetupScene; }

    // A job is running (or held part way): the screen stays on Plasma
    bool jobRunning() { return myJobActive || state == Cycle || state == Hold || state == DoorOpen || state == DoorClosed; }

    // Buttons, as on the Simulate screen: left a red Stop while there is
    // something to stop (Back otherwise), centre the speed (feed override,
    // set with the hand wheel) while a job runs, orange Backup while it is
    // paused, Setup when Idle; right Pause / Resume (yellow, as the physical
    // yellow button).

    // Left button: red "Stop" while there is something to stop (doAbort()).
    // Otherwise Back to the main menu, also when opened by Run on the file
    // Preview (so not back to Files).
    void onPurpleButtonPress() override {
        if (abort_shown()) {
            doAbort();
            return;
        }
        if (jobRunning()) {
            return;
        }
        activate_at_top_level(&menuScene);
    }

    // Speed: FluidNC's feed override, set with the hand wheel while a job
    // runs and shown in place of the centre button: 5% steps from 25% to
    // 200%. FluidNC steps by 10% and 1%: a 5%
    // step is 5 x 1%. Back to 100% when the job ends or is stopped.
    static constexpr int      SPEED_STEP    = 5;   // % per knob click (Simulate uses 25)
    static constexpr int      SPEED_MIN     = 25;
    static constexpr int      SPEED_MAX     = 200;
    static constexpr uint32_t SPEED_SYNC_MS = 1500;  // after a wheel change, trust our figure this long
    int      _speed         = 100;
    uint32_t _speed_changed = 0;

    bool speed_shown() { return abort_shown() && !job_paused(); }

    void speed_reset() {
        fnc_realtime(FeedOvrReset);
        _speed         = 100;
        _speed_changed = millis();
    }

    void onEncoder(int delta) override {
        if (!abort_shown()) {
            return;
        }
        int target = _speed + delta * SPEED_STEP;
        target     = target < SPEED_MIN ? SPEED_MIN : target > SPEED_MAX ? SPEED_MAX : target;
        if (target == _speed) {
            return;  // at the end of the range: no effect
        }
        int change = target - _speed;
        int sign   = change < 0 ? -1 : 1;
        int coarse = (change * sign) / 10;
        int fine   = (change * sign) % 10;
        for (int i = 0; i < coarse; ++i) {
            fnc_realtime(sign > 0 ? FeedOvrCoarsePlus : FeedOvrCoarseMinus);
        }
        for (int i = 0; i < fine; ++i) {
            fnc_realtime(sign > 0 ? FeedOvrFinePlus : FeedOvrFineMinus);
        }
        _speed         = target;
        _speed_changed = millis();
        update_button_states();  // the figure in place of the centre button
        request_redisplay();
    }

    std::string buttonValue(int i) override { return i == 1 ? std::to_string(_speed) + "%" : ""; }

    // Right button, yellow "Pause" / "Resume": what the physical yellow
    // button does (Scene.cpp). Pause with the safety-door command (FluidNC
    // parks: Z to the pierce height, torch off); Cycle Start resumes.
    // Always shown (yellow, "Pause", or "Resume" while paused) and always
    // live, as the physical button: it only acts when there is something to
    // pause or resume, otherwise it asks for a status report
    bool can_pause() { return state == Cycle; }
    void onGreenButtonPress() override {
        ackBeep();
        if (can_pause()) {
            fnc_realtime(SafetyDoorEvent);
        } else if (job_paused()) {
            fnc_realtime(CycleStart);
        }
        fnc_realtime(StatusReport);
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
        speed_reset();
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
        // (+ 1: the | 1 can add a millisecond, which showed Setup greyed first)
        _idle_since  = idle_no_job() ? (millis() - SETUP_DELAY_MS - 1) | 1 : 0;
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
        // FluidNC's own speed figure, once the wheel has been still a while
        if (running && myFro != _speed && millis() - _speed_changed > SPEED_SYNC_MS) {
            _speed = myFro;
            update_button_states();
        }
        if (_was_running && !running && state == Idle && !_abort_pending) {
            _was_running = false;
            speed_reset();  // so the next job starts at 100%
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

    // Centre: the speed while a job runs (no button); orange "Backup" while
    // the job is paused (held or parked), opening the Backup screen (its Back
    // returns here); orange "Setup" when Idle (after SETUP_DELAY_MS), opening
    // Plasma Setup (its Back returns here); greyed otherwise.
    void onDialButtonPress() override {
        if (job_paused()) {
            ackBeep();
            _show_code = true;  // code lines here until the pause ends
            push_scene(&backupScene);
        } else if (abort_shown()) {
            return;  // the speed: set with the hand wheel
        } else if (_setup_shown) {
            ackBeep();
            push_scene(setupScene());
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

    // Left: red while it is Stop, blanked while a job is between moves
    // otherwise. Centre: the speed (no button) while a job runs, orange
    // Backup while paused, orange Setup, greyed otherwise. Right: always
    // yellow (Pause / Resume).
    ButtonLook buttonLook(int i) override {
        if (i == 0) {
            return abort_shown() ? ButtonLook::Red : jobRunning() ? ButtonLook::Blanked : ButtonLook::Normal;
        }
        if (i == 1) {
            return job_paused() ? ButtonLook::Orange : speed_shown() ? ButtonLook::Hidden : _setup_shown ? ButtonLook::Normal : ButtonLook::Blanked;
        }
        return ButtonLook::Yellow;
    }

    // Status reports (job %) arrive here
    void onDROChange() override { request_redisplay(); }  // merged with other redraws (~30 ms)

    // Below the progress bar: the job's toolpath with the torch as a green
    // dot (Toolpath.h, as the Framing preview). Once Backup has been opened
    // during a pause, the running code lines (drawRunningCode() in
    // Drawing.cpp) instead, until the pause ends; also when there is no
    // toolpath (the job was not started from the pendant's Preview).
    static const int CODE_Y = 90;  // top of the first code row
    static const int PATH_X = 8, PATH_Y = 86, PATH_W = 224, PATH_H = 118;
    bool             _show_code = false;

    virtual void drawBody() {
        if (!_show_code && myJobActive && runcode_matches(myJobFile) && toolpath_any()) {
            drawToolpath(PATH_X, PATH_Y, PATH_W, PATH_H, YELLOW, true);
        } else {
            drawRunningCode(CODE_Y);
        }
    }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        drawProgressBar(66);  // job %, just below the status bar
        if (!job_paused()) {
            _show_code = false;  // resumed (or the job is over)
        }
        drawBody();
        bool        paused = job_paused();
        const char* left   = abort_shown() ? "Abort" : jobRunning() ? "" : "Back";
        const char* centre = paused ? "Backup" : speed_shown() ? "Speed" : _setup_shown ? "Setup" : "";
        const char* right  = paused ? "Resume" : "Pause";
        drawButtonLegends(left, right, centre, speed_shown() ? WHITE : ORANGE, YELLOW, abort_shown() ? RED : PURPLE);
        drawError();
        refreshDisplay();
        update_button_states();  // Back <-> Stop as the job starts / ends, speed <-> Backup as it pauses / resumes
    }
};
