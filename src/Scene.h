// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#pragma once

#include "GrblParserC.h"
#include "Drawing.h"
#include "NVS.h"
#include <vector>

void pop_scene(void* arg = nullptr);

extern int touchX;
extern int touchY;

class Scene {
private:
    const char* _name;

    nvs_handle_t _prefs {};

    int _encoder_accum = 0;
    int _encoder_scale = 1;

public:
    Scene(const char* name, int encoder_scale = 1) : _name(name), _encoder_scale(encoder_scale) {}

    const char* name() { return _name; }

    virtual void onPurpleButtonPress() {}
    virtual void onPurpleButtonRelease() {}
    virtual void onGreenButtonPress() {}
    virtual void onGreenButtonRelease() {}
    virtual void onDialButtonPress() {}
    virtual void onDialButtonRelease() {}
    virtual void onTouchPress() {}
    virtual void onTouchRelease() {}
    virtual void onTouchClick() {}
    virtual void onTouchHold() {}

    virtual void onError(const char* errstr) {}

    virtual void onStateChange(state_t) {}
    virtual void onDROChange() {}
    virtual void onLimitsChange() {}
    virtual void onProbe(const pos_t* axes, bool success, size_t n_axis) {}
    virtual void onMessage(char* command, char* arguments) {}
    virtual void onEncoder(int delta) {}
    virtual void onPoll() {}

    // A scene that returns true gets the hard-wired buttons itself through
    // onPhysicalButton(), and their normal actions (Reset, Hold / Resume,
    // Pause Home) are not run. Used by the Button Test scene.
    virtual bool capturesPhysicalButtons() { return false; }
    virtual void onPhysicalButton(int button, bool pressed) {}
    // Hand-wheel (encoder) push button pressed (capacitive CYD, GPIO35).
    // The home screen opens the highlighted icon with it.
    virtual void onRotaryButtonPress() {}
    // Hand-wheel push before the button ring starts: return true if the scene
    // used it (the Jog screen ends a Jog Rate edit with it)
    virtual bool onRotaryButtonCapture() { return false; }
    // Hand-wheel button ring (Scene.cpp): extra targets on the scene itself,
    // ringed before the on-screen buttons. The scene draws the ring round
    // target scene_focus() (System.h) in reDisplay(), and is redrawn when
    // the ring moves on or off its targets.
    virtual int  focusTargets() { return 0; }
    virtual bool focusTargetUsable(int k) { return true; }
    virtual void onFocusTargetPress(int k) {}
    // The physical yellow (pause) button: return true if the scene used the
    // press; false for the usual Hold / Resume
    virtual bool onPauseButton() { return false; }
    virtual void reDisplay() {}
    virtual void onEntry(void* arg = nullptr) {}
    virtual void onExit() {}

    virtual bool showButtons() { return true; }
    // How on-screen button i (0 purple, 1 orange, 2 green) is drawn:
    //   Normal  - its usual colour and image
    //   Blanked - plain dark grey, no image (like the lockout look)
    //   Blue    - blue, data/blue_button.png
    //   Red     - red, data/red_button.png
    //   Green   - green, data/green_button.png
    //   Yellow  - yellow, data/yellow_button.png
    //   Orange  - orange, data/orange_button.png (the centre button's look, on any button)
    //   Hidden  - no button: buttonValue(i) is shown in its place
    // After a change, call update_button_states() (System.h) to redraw.
    enum class ButtonLook { Normal, Blanked, Blue, Red, Green, Yellow, Orange, Hidden };
    virtual ButtonLook buttonLook(int i) { return ButtonLook::Normal; }
    // The text shown where a Hidden button would be (redrawn when it changes)
    virtual std::string buttonValue(int i) { return ""; }

    virtual void onFileLines(int firstline, const std::vector<std::string>& lines) {}
    virtual void onFilesList() {}

    bool initPrefs();

    int scale_encoder(int delta);

    void setPref(const char* name, int value);
    void getPref(const char* name, int* value);
    void setPref(const char* name, int axis, int value);
    void getPref(const char* name, int axis, int* value);
    void setPref(const char* name, int axis, const char* value);
    void getPref(const char* name, int axis, char* value, int maxlen);

    void background();
};

bool touchIsCenter();

void   activate_at_top_level(Scene* scene, void* arg = nullptr);
void   activate_scene(Scene* scene, void* arg = nullptr);
void   push_scene(Scene* scene, void* arg = nullptr);
Scene* parent_scene();
Scene* previous_scene();  // the scene shown before the current one (in onEntry(): the one just left)

// helper functions

// Function to rotate through an aaray of numbers
// Example:  rotateNumberLoop(variable, 1, 0, 2)
// The variable can be integer or float.  If it is float, you need
// to cast increment, min, and max to float in the calls, otherwise
// the compiler will try to use double and complain

template <typename T>
void rotateNumberLoop(T& currentVal, T increment, T min, T max) {
    currentVal += increment;
    if (currentVal > max) {
        currentVal = min;
    }
    if (currentVal < min) {
        currentVal = max;
    }
}

// schedule_action() defers a function call until the
// event dispatcher loop runs.  That is useful for
// avoiding recursion in FileParser.cpp
typedef void (*ActionHandler)(void);
void schedule_action(ActionHandler action);

// Coalesced redraw request. Parser callbacks (show_state, show_alarm,
// show_gcode_modes, handle_msg, set_axis_homed, ...) run inside fnc_poll
// on the receive path. Calling current_scene->reDisplay() directly from
// there means every incoming message triggers a full screen redraw —
// which on the menu scene decodes 7+ PNGs from LittleFS, fragments the
// heap allocator, and starves WiFi RX / touch handling.
//
// Use request_redisplay() instead. It sets a dirty flag; service_redisplay()
// runs once per main-loop tick (rate-limited to UPDATE_RATE_MS) and issues
// a single coalesced reDisplay if anything asked for one. Multiple requests
// in the same tick collapse to one redraw.
void request_redisplay();
void service_redisplay();

extern Scene* current_scene;

void dispatch_events();
void act_on_state_change();
