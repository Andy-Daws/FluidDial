// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "Scene.h"
#include "ConfigItem.h"
#include "System.h"
#include "PauseHome.h"
#include "DryRun.h"  // dryrun_abort()
#include "Backup.h"  // backup_abort()
#include "Framing.h"  // framing_abort()
#include "Drawing.h"
#include "Text.h"

extern int red_button_pin;  // Hardware2432.cpp

#include <vector>

extern Scene homingScene;
extern Scene statusScene;

Scene* current_scene = nullptr;

int touchX;
int touchY;

std::vector<Scene*> scene_stack;

static void button_mode_scene_change();  // hand-wheel button mode, below

static Scene* _previous_scene = nullptr;  // the scene shown before current_scene
Scene*        previous_scene() {
    return _previous_scene;
}

void activate_scene(Scene* scene, void* arg) {
    bool prev_show = !current_scene || current_scene->showButtons();
    if (current_scene) {
        current_scene->onExit();
    }
    button_mode_scene_change();  // the new scene draws its own legends
    _previous_scene = current_scene;
    current_scene   = scene;
    current_scene->onEntry(arg);
    // Redraw (or clear) the button strip before the scene draws itself, so a
    // scene that uses the blank strip (home screen status) isn't wiped.
    // Otherwise after: which buttons are greyed depends on the legends the
    // new scene draws (refreshDisplay() updates them too).
    bool strip_changed = current_scene->showButtons() != prev_show;
    if (strip_changed) {
        redrawButtons();
    }
    current_scene->reDisplay();
    if (!strip_changed) {
        update_button_states();  // e.g. a button the old or new scene blanks
    }
}
void push_scene(Scene* scene, void* arg) {
    scene_stack.push_back(current_scene);
    activate_scene(scene, arg);
}
void pop_scene(void* arg) {
    if (scene_stack.size()) {
        Scene* last_scene = scene_stack.back();
        scene_stack.pop_back();
        activate_scene(last_scene, arg);
    }
}
void activate_at_top_level(Scene* scene, void* arg) {
    scene_stack.clear();
    activate_scene(scene, arg);
}
Scene* parent_scene() {
    return scene_stack.size() ? scene_stack.back() : nullptr;
}

bool touchIsCenter() {
    // Convert from screen coordinates to 0,0 in the center
    Point ctr = Point { touchX, touchY }.from_display();

    int center_radius = display_short_side() / 6;

    return (ctr.x * ctr.x + ctr.y * ctr.y) < (center_radius * center_radius);
}

// Whether the hard-wired blue/yellow push buttons (and the red one on
// release) call the scenes' onPurple/onDial/onGreenButton handlers. Off in
// Version_2; set to 1 to restore the old mapping. The red press is always
// the stop (Reset) and never reaches a scene.
#ifndef PHYSICAL_BUTTONS_DRIVE_SCENES
#    define PHYSICAL_BUTTONS_DRIVE_SCENES 0
#endif

static bool button_usable(int i);

void dispatch_button(bool pressed, int button) {
    if (!button_usable(button)) {
        return;  // greyed (unlabelled, or blanked by the scene): does nothing
    }
    switch (button) {
        case 0:
            if (pressed) {
                current_scene->onPurpleButtonPress();
            } else {
                current_scene->onPurpleButtonRelease();
            }
            break;
        case 1:
            if (pressed) {
                current_scene->onDialButtonPress();
            } else {
                current_scene->onDialButtonRelease();
            }
            break;
        case 2:
            if (pressed) {
                current_scene->onGreenButtonPress();
            } else {
                current_scene->onGreenButtonRelease();
            }
            break;
        default:
            break;
    }
}
// ---------------------------------------------------------------------------
// Hand-wheel button mode
//
// On a screen that shows the on-screen buttons, a push of the hand-wheel
// button turns the mode on: a white ring marks one button (the first one that
// does something). While the mode is on, turning the wheel moves the ring
// between the buttons, one per detent, instead of jogging / scrolling the
// scene. A second push presses the ringed button (press and release, as a tap
// would) and turns the mode off, giving the wheel back to the scene.
//
// The mode also ends on a scene change, a tap on an on-screen button, or after
// BUTTON_MODE_TIMEOUT_MS with no wheel activity. On screens without on-screen
// buttons (the home screen), the push goes to the scene as before
// (onRotaryButtonPress(): open the highlighted icon).
// ---------------------------------------------------------------------------
static constexpr uint32_t BUTTON_MODE_TIMEOUT_MS = 10000;
static constexpr int      COUNTS_PER_DETENT      = 4;  // quadrature counts per wheel click

// The ring moves over "slots": first the scene's own targets (focusTargets(),
// e.g. the Jog screen's axis letters and Jog Rate button), then the three
// on-screen buttons. s_focus is the slot, -1 = mode off.
static int      s_focus          = -1;  // ringed slot, -1 = mode off
static int      s_button_accum   = 0;   // encoder counts not yet a whole detent
static uint32_t s_button_mode_ms = 0;   // last wheel activity in the mode

static int scene_targets() {
    return current_scene ? current_scene->focusTargets() : 0;
}
static int num_slots() {
    return scene_targets() + 3;
}

int button_focus() {
    int e = scene_targets();
    return s_focus >= e ? s_focus - e : -1;
}
int scene_focus() {
    return (s_focus >= 0 && s_focus < scene_targets()) ? s_focus : -1;
}

// Scene change: mode off and the old scene's legends forgotten. No redraw
// here: activate_scene() redraws the button strip right after.
static void button_mode_scene_change() {
    s_focus        = -1;
    s_button_accum = 0;
    reset_button_legends();
}

// Button i can be picked: not blanked (lockout, or the scene greys it) and labelled
static bool button_usable(int i) {
    return current_scene && current_scene->buttonLook(i) != Scene::ButtonLook::Blanked &&
           current_scene->buttonLook(i) != Scene::ButtonLook::Hidden && button_has_legend(i);
}
static bool slot_usable(int slot) {
    int e = scene_targets();
    if (slot < e) {
        return current_scene && current_scene->focusTargetUsable(slot);
    }
    return button_usable(slot - e);
}

// Redraw after the ring moved: the scene if the ring left or reached one of
// its targets, and the button strip
static void focus_changed(int old_slot) {
    int e = scene_targets();
    if ((old_slot >= 0 && old_slot < e) || (s_focus >= 0 && s_focus < e)) {
        current_scene->reDisplay();
    }
    update_button_states();
}

static void button_mode_off() {
    if (s_focus >= 0) {
        int old = s_focus;
        s_focus = -1;
        focus_changed(old);  // remove the ring
    }
}

// Turn the mode on; false when this screen has nothing to pick
static bool button_mode_on() {
    if (!current_scene || !current_scene->showButtons()) {
        return false;
    }
    for (int slot = 0; slot < num_slots(); slot++) {
        if (slot_usable(slot)) {
            s_focus          = slot;
            s_button_accum   = 0;
            s_button_mode_ms = millis();
            focus_changed(-1);  // draw the ring
            return true;
        }
    }
    return false;
}

// Move the ring by steps usable slots (negative = back), wrapping around
static void button_mode_move(int steps) {
    int old = s_focus;
    int n   = num_slots();
    int dir = steps > 0 ? 1 : -1;
    for (int k = steps > 0 ? steps : -steps; k > 0; k--) {
        int next = s_focus;
        for (int tries = 0; tries < n; tries++) {
            next = (next + dir + n) % n;
            if (slot_usable(next)) {
                break;
            }
        }
        s_focus = next;
    }
    focus_changed(old);
}

// Wheel turned while the mode is on
static void button_mode_encoder(int delta) {
    s_button_mode_ms = millis();
    s_button_accum += delta;
    int steps = s_button_accum / COUNTS_PER_DETENT;
    s_button_accum %= COUNTS_PER_DETENT;
    if (steps) {
        button_mode_move(steps);
    }
}

// Hand-wheel button pushed (not while the UI is locked)
static void rotary_button_pressed() {
    if (s_focus >= 0) {
        int slot = s_focus;
        int e    = scene_targets();
        button_mode_off();
        if (slot_usable(slot)) {
            if (slot < e) {
                current_scene->onFocusTargetPress(slot);
            } else {
                dispatch_button(true, slot - e);
                dispatch_button(false, slot - e);
            }
        }
        return;
    }
    if (current_scene->onRotaryButtonCapture()) {
        return;
    }
    if (!button_mode_on()) {
        current_scene->onRotaryButtonPress();
    }
}

// End the mode after BUTTON_MODE_TIMEOUT_MS without wheel activity, or when
// the screen no longer shows the buttons or the ringed slot became unusable
static void button_mode_poll() {
    if (s_focus < 0) {
        return;
    }
    if (s_focus >= num_slots() || (millis() - s_button_mode_ms) >= BUTTON_MODE_TIMEOUT_MS ||
        !current_scene->showButtons() || ui_locked()) {
        button_mode_off();
    } else if (!slot_usable(s_focus)) {
        button_mode_move(1);  // e.g. the scene relabelled or blanked it
        if (!slot_usable(s_focus)) {
            button_mode_off();
        }
    }
}

void dispatch_touch() {
    static m5::touch_state_t last_touch_state = {};

    auto t = touch.getDetail();
    if (t.state != last_touch_state) {
        last_touch_state = t.state;
        touchX           = t.x - sprite_offset.x;
        touchY           = t.y - sprite_offset.y;
        int delta;
        if (screen_encoder(t.x, t.y, delta) && t.state == m5::touch_state_t::touch) {
            current_scene->onEncoder(delta);
            return;
        }
        int button;
       
        if (screen_button_touched(t.state == m5::touch_state_t::touch, t.x, t.y, button)) {
            button_mode_off();  // a tap on a button ends the hand-wheel button mode
            if (t.state == m5::touch_state_t::touch) {
                dispatch_button(true, button);
            } else if (t.state == m5::touch_state_t::none) {
                dispatch_button(false, button);
            }
            return;
        }
        // Ignore touches outside the scene's sprite, e.g. the blank button
        // strip on screens that hide the on-screen buttons (home screen).
        // Otherwise the pie menu treats a tap there as a pick of the
        // bottom icon.
        if (touchX < 0 || touchY < 0 || touchX >= display_short_side() || touchY >= display_short_side()) {
            return;
        }
        if (t.state == m5::touch_state_t::touch) {
            current_scene->onTouchPress();
        } else if (t.state == m5::touch_state_t::none) {
            current_scene->onTouchRelease();
        }
        if (t.wasClicked()) {
            current_scene->onTouchClick();
        } else if (t.wasHold()) {
            current_scene->onTouchHold();
        }
        // Swipes (flicks) do nothing: navigation is by the on-screen buttons
        // only (Back on purple), so a stray swipe cannot change scene.
    }
}

ActionHandler action = nullptr;

void schedule_action(ActionHandler _action) {
    action = _action;
}

// Coalesced redraw bookkeeping. See Scene.h for rationale.
static volatile bool s_redisplay_dirty   = false;
static uint32_t      s_last_redisplay_ms = 0;

void request_redisplay() {
    s_redisplay_dirty = true;
}

void service_redisplay() {
    if (!s_redisplay_dirty) {
        return;
    }
    uint32_t now = millis();
    // Cap UI refresh to UPDATE_RATE_MS (~30 ms). Multiple parser callbacks
    // in the same window collapse to one reDisplay.
    if ((int32_t)(now - s_last_redisplay_ms) < (int32_t)UPDATE_RATE_MS) {
        return;
    }
    s_redisplay_dirty   = false;
    s_last_redisplay_ms = now;
    if (current_scene) {
        current_scene->reDisplay();
    }
}

// Red button held for RED_HOLD_POWER_OFF_MS = power off (deep sleep; a red
// press powers it on again). Ported from dJOS1475/FluidDial-CYD. The press
// itself has already sent Reset, so the machine is stopped first.
static constexpr uint32_t RED_HOLD_POWER_OFF_MS = 5000;
static bool               s_red_held            = false;
static uint32_t           s_red_down_ms         = 0;

static void power_off() {
    drawBackground(BLACK);
    drawMenuTitle("Powering Off");
    centered_text("Release the red button", 110, WHITE, TINY);
    refreshDisplay();
    // Wait for the release: ext0 wakes on a LOW level, so sleeping with the
    // button still down would wake it straight away.
    while (digitalRead(red_button_pin) == LOW) {
        delay(10);
    }
    drawBackground(BLACK);
    drawMenuTitle("Powering Off");
    centered_text("Press the red button", 110, LIGHTGREY, TINY);
    centered_text("to power on", 135, LIGHTGREY, TINY);
    refreshDisplay();
    delay(1500);
    display.setBrightness(0);
    delay(100);
    deep_sleep(0);  // never returns
}

void dispatch_events() {
    update_events();
    service_config_requests();

    static int16_t oldEncoder   = 0;
    int16_t        newEncoder   = get_encoder();
    int16_t        encoderDelta = newEncoder - oldEncoder;
    if (encoderDelta) {
        oldEncoder = newEncoder;

        if (s_focus >= 0) {
            // Hand-wheel button mode: the wheel moves the ring, not the scene
            if (!ui_locked()) {
                button_mode_encoder(encoderDelta);
            }
        } else {
            int16_t scaledDelta = current_scene->scale_encoder(encoderDelta);
            if (scaledDelta && !ui_locked()) {
                current_scene->onEncoder(scaledDelta);
            }
        }
    }
    button_mode_poll();

    // Hard-wired push buttons. Read on every pass, even while the UI is
    // locked, so the red stop button always works.
    bool pressed;
    int  button;
    if (switch_button_touched(pressed, button)) {
        if (button == 0) {
            // Start / stop the power-off hold (not on the Button Test screen)
            s_red_held    = pressed && !(current_scene && current_scene->capturesPhysicalButtons());
            s_red_down_ms = millis();
        }
        if (current_scene && current_scene->capturesPhysicalButtons()) {
            // Button Test: report the button only, send nothing to FluidNC
            current_scene->onPhysicalButton(button, pressed);
        } else if (button == 0 && pressed) {
            // Physical red (left) button = stop, on every screen: send
            // FluidNC a Reset (Ctrl-X). Motion stops at once and the machine
            // goes into Alarm until it is unlocked. This is a software stop
            // over the pendant link, not a safety-rated hardware E-stop.
            fnc_realtime(Reset);
            dryrun_abort();  // a Simulate dry run sends nothing more
            backup_abort();  // nor a Backup restart
            framing_abort(); // nor a frame
        } else if (button == 2 && pressed) {
            // Physical yellow (right) button = Pause / Resume, on every screen:
            // the safety-door command while a job runs; Cycle Start to resume
            // a paused (held or parked) job.
            // Hold always works; Resume is ignored while the UI is locked.
            if (current_scene && !ui_locked() && current_scene->onPauseButton()) {
                // used by the scene (Backup: restart from the chosen line)
            } else if (state == Cycle) {
                // Pause with the safety-door command: FluidNC stops, lifts Z
                // to the pierce height and turns the torch off (parking,
                // PlasmaSettings.h); resume relights it and lowers Z
                fnc_realtime(SafetyDoorEvent);
                fnc_realtime(StatusReport);
            } else if (job_paused() && !ui_locked()) {
                fnc_realtime(CycleStart);
                fnc_realtime(StatusReport);
            } else {
                fnc_realtime(StatusReport);
            }
        } else if (button == 1 && pressed) {
            // Physical blue (centre) button = go to Pause Home, on every
            // screen: rapid back to the X, Y, Z saved with the Pause Home
            // button on the Homing scene. Idle only, not while the UI is
            // locked, and nothing until Pause Home or the green Home button
            // has been pressed (see goto_pause_home()).
            if (state == Idle && !ui_locked()) {
                goto_pause_home();
            }
            fnc_realtime(StatusReport);
        } else if (button == 3 && pressed) {
            // Hand-wheel push button: button mode on screens with on-screen
            // buttons (see rotary_button_pressed()); otherwise passed to the
            // scene (the home screen opens the highlighted icon). Not while
            // the UI is locked.
            if (!ui_locked()) {
                rotary_button_pressed();
            }
        }
#if PHYSICAL_BUTTONS_DRIVE_SCENES
        else if (!ui_locked()) {
            dispatch_button(pressed, button);
        }
#endif
        // The hard-wired buttons are not mapped to the scene button
        // handlers. The on-screen buttons still are (screen_button_touched()).
    }
    if (s_red_held && (millis() - s_red_down_ms) >= RED_HOLD_POWER_OFF_MS) {
        s_red_held = false;
        power_off();
    }

    if (!ui_locked()) {
        dispatch_touch();
    }

    current_scene->onPoll();

    if (!fnc_is_connected()) {
        if (state != Disconnected) {
            set_disconnected_state();
            extern Scene menuScene;
            activate_at_top_level(&menuScene);
            fnc_realtime(StatusReport);
        }
    }
    if (action) {
        action();
        action = nullptr;
    }
}

static const char* setting_name(const char* base_name, int axis) {
    static char name[32];
    if (axis == -1) {
        return base_name;
    }
    sprintf(name, "%s%c", base_name, axisNumToChar(axis));
    return name;
}

void Scene::setPref(const char* name, int value) {
    setPref(name, -1, value);
}
void Scene::getPref(const char* name, int* value) {
    getPref(name, -1, value);
}

void Scene::setPref(const char* base_name, int axis, int value) {
    if (!_prefs) {
        return;
    }
    nvs_set_i32(_prefs, setting_name(base_name, axis), value);
}
void Scene::getPref(const char* base_name, int axis, int* value) {
    if (!_prefs) {
        return;
    }
    nvs_get_i32(_prefs, setting_name(base_name, axis), reinterpret_cast<int32_t*>(value));
}
void Scene::setPref(const char* base_name, int axis, const char* value) {
    if (!_prefs) {
        return;
    }
    nvs_set_str(_prefs, setting_name(base_name, axis), value);
}
void Scene::getPref(const char* base_name, int axis, char* value, int maxlen) {
    if (!_prefs) {
        return;
    }
    size_t len = maxlen;
    nvs_get_str(_prefs, setting_name(base_name, axis), value, &len);
}
bool Scene::initPrefs() {
    if (_prefs) {
        return false;  // Already open
    }
    _prefs = nvs_init(name());
    return _prefs;
}

int Scene::scale_encoder(int delta) {
    _encoder_accum += delta;
    int res = _encoder_accum / _encoder_scale;
    _encoder_accum %= _encoder_scale;
    return res;
}

void Scene::background() {
    system_background();
}

void act_on_state_change() {
    current_scene->onStateChange(previous_state);
}
