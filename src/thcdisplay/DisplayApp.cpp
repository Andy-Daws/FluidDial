// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// thcdisplay build: start-up, main loop and scene handling. It takes the
// place of ardmain.cpp and Scene.cpp, which are tied to FluidNC. The
// hardware, drawing and THC code is the pendant's own.

#include "DisplayApp.h"
#include "../BootLog.h"
#include "../FluidNCModel.h"
#include "../NVS.h"
#include "../PeerLink.h"
#include "../Scene.h"
#include "../System.h"
#include "../ThcLink.h"
#include "../Transport.h"
#include <vector>

// -- What the shared files expect from the FluidNC side ----------------------
// There is no FluidNC here: no transport, and the machine state is never shown.

state_t     state       = Idle;
int         lastError   = 0;
bool        inInches    = false;  // set from the THC's reports (ThcLinkWired.cpp)

bool transport_is_uart() { return false; }
bool transport_is_espnow() { return false; }
int  espnow_signal_bars() { return 0; }
void bootlog_printf(const char* fmt, ...) {}

// -- Scenes ------------------------------------------------------------------

Scene* current_scene = nullptr;
int    touchX;
int    touchY;

static std::vector<Scene*> scene_stack;
static bool                redisplay_wanted  = false;
static uint32_t            last_redisplay_ms = 0;

void activate_scene(Scene* scene, void* arg) {
    if (current_scene) {
        current_scene->onExit();
    }
    reset_button_legends();
    current_scene = scene;
    current_scene->onEntry(arg);
    current_scene->reDisplay();
    update_button_states();
}
void push_scene(Scene* scene, void* arg) {
    scene_stack.push_back(current_scene);
    activate_scene(scene, arg);
}
void pop_scene(void* arg) {
    if (scene_stack.size()) {
        Scene* last = scene_stack.back();
        scene_stack.pop_back();
        activate_scene(last, arg);
    }
}
void activate_at_top_level(Scene* scene, void* arg) {
    scene_stack.clear();
    activate_scene(scene, arg);
}

void Scene::background() {
    system_background();
}
int Scene::scale_encoder(int delta) {
    _encoder_accum += delta;
    int res = _encoder_accum / _encoder_scale;
    _encoder_accum %= _encoder_scale;
    return res;
}

// No hand-wheel push button: nothing is ever ringed
int button_focus() { return -1; }
int scene_focus() { return -1; }

void request_redisplay() {
    redisplay_wanted = true;
}

static void service_redraw() {
    uint32_t now = millis();
    if (redisplay_wanted && now - last_redisplay_ms >= 100) {
        redisplay_wanted  = false;
        last_redisplay_ms = now;
        current_scene->reDisplay();
    }
}

static void press_button(int i) {
    if (current_scene->buttonLook(i) == Scene::ButtonLook::Hidden || !button_has_legend(i)) {
        return;
    }
    switch (i) {
        case 0: current_scene->onPurpleButtonPress(); break;
        case 1: current_scene->onDialButtonPress(); break;
        case 2: current_scene->onGreenButtonPress(); break;
    }
}

static void service_touch() {
    static m5::touch_state_t last_state = {};
    update_events();
    auto t = touch.getDetail();
    if (t.state == last_state) {
        return;
    }
    last_state = t.state;
    touchX     = t.x - sprite_offset.x;
    touchY     = t.y - sprite_offset.y;
    int  button;
    bool down = t.state == m5::touch_state_t::touch;
    if (screen_button_touched(down, t.x, t.y, button)) {
        if (down) {
            press_button(button);
        }
        return;
    }
    if (touchX < 0 || touchY < 0 || touchX >= display_short_side() || touchY >= display_short_side()) {
        return;
    }
    if (down) {
        current_scene->onTouchPress();
    }
}

// Optional hand wheel on the display's CN1 connector, wired as the pendant's
static void service_encoder() {
    static int16_t old_count = 0;
    int16_t        count     = get_encoder();
    int16_t        delta     = count - old_count;
    if (delta) {
        old_count  = count;
        int scaled = current_scene->scale_encoder(delta);
        if (scaled) {
            current_scene->onEncoder(scaled);
        }
    }
}

void setup() {
    init_system();
    load_thc_settings();
    display.setBrightness(200);
    display.clear();
    thc_link_init();
    activate_scene(&thcRunSceneRef);
    redrawButtons();
}

void loop() {
    thc_link_poll();
    service_touch();
    service_encoder();
    current_scene->onPoll();
    // A cut has started: back to the running screen. A value not yet
    // entered is dropped.
    if (current_scene != &thcRunSceneRef && thc_linked() && !thc_can_set_up()) {
        activate_at_top_level(&thcRunSceneRef);
    }
    service_redraw();
    delay(2);
}
