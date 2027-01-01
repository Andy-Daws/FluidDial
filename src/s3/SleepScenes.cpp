// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// See SleepScenes.h. The values are kept in Settings.cpp.

#include "SleepScenes.h"
#include "SleepS3.h"
#include "../Settings.h"
#include "../System.h"
#include "../SystemScene.h"

static constexpr int GREY_FILL = 0x2104;  // RGB565, like the colours in System.h

// ── Sleep Timer ──────────────────────────────────────────────────────────────
class SleepTimerScene : public Scene {
    static constexpr int CHOICES[] = { 1, 2, 5, 10, 15, 20, 30, 45, 60, 0 };  // minutes; 0 = never
    static constexpr int N         = sizeof(CHOICES) / sizeof(CHOICES[0]);

    int _choice = 0;

    void step(int by) {
        int choice = std::max(0, std::min(N - 1, _choice + by));
        if (choice != _choice) {
            _choice = choice;
            set_sleep_minutes(CHOICES[_choice]);
            reDisplay();
        }
    }

public:
    SleepTimerScene() : Scene("Sleep Timer", 4) {}

    void onEntry(void* arg) override {
        for (_choice = N - 1; _choice > 0 && CHOICES[_choice] != sleep_minutes; _choice--) {}
    }
    void onEncoder(int delta) override { step(delta); }
    void onPurpleButtonPress() override { activate_scene(&systemScene); }
    void onDialButtonPress() override { step(-1); }
    void onGreenButtonPress() override { step(1); }

    void reDisplay() override {
        background();
        centered_text("Sleep Timer", 24, WHITE, SMALL);
        drawRect(45, 38, 150, 1, 0, DARKGREY);

        char buf[24];
        if (CHOICES[_choice]) {
            snprintf(buf, sizeof(buf), "%d min", CHOICES[_choice]);
        } else {
            strcpy(buf, "Never");
        }
        centered_text(buf, 85, WHITE, LARGE);

        centered_text(CHOICES[_choice] ? "Powers off when it has not" : "Stays on until it is", 130, LIGHTGREY, TINY);
        centered_text(CHOICES[_choice] ? "been used for this long" : "powered off by hand", 148, LIGHTGREY, TINY);
        centered_text("Never during a job", 176, DARKGREY, TINY);

        drawButtonLegends("Back", _choice < N - 1 ? "More" : "", _choice > 0 ? "Less" : "");
        refreshDisplay();
    }
};
constexpr int SleepTimerScene::CHOICES[];

// ── Shake to Wake ────────────────────────────────────────────────────────────
// Effort 1 to 10, and "Try it": shake the pendant within a few seconds and it
// says whether that would have woken it. Only then is the motion sensor on, as
// touch does not work meanwhile.
class ShakeWakeScene : public Scene {
    static constexpr int   BAR_X = 20, BAR_Y = 56, BAR_W = 20, BAR_H = 26;  // one block for each effort
    static constexpr int   METER_Y = 138, METER_H = 12;
    static constexpr float METER_G = 4;                                     // full scale
    static constexpr int   TRY_X = 50, TRY_Y = 172, TRY_W = 140, TRY_H = 32;
    static constexpr uint32_t TRY_MS = 6000;

    enum class Show { Nothing, Listening, Wakes, TooGentle, NoSensor } _show = Show::Nothing;
    uint32_t _started   = 0;
    float    _strongest = 0;

    void set(int effort) {
        effort = std::max(1, std::min(SHAKE_EFFORT_MAX, effort));
        if (effort != shake_effort && _show != Show::Listening) {
            set_shake_effort(effort);
#ifdef DEV_SCREEN_SERIAL
            Serial.printf("t %lu: effort %d\n", millis(), effort);
#endif
            _show = Show::Nothing;
            reDisplay();
        }
    }
    void try_it() {
        if (_show == Show::Listening) {
            return;
        }
        _strongest = 0;
        _show      = Show::Listening;
        reDisplay();
        if (!s3_shake_try_begin()) {
            finish(Show::NoSensor);
        }
        _started = millis();
    }
    void finish(Show show) {
        s3_shake_try_end();
        _show = show;
        reDisplay();
    }

public:
    ShakeWakeScene() : Scene("Shake to Wake", 4) {}

    void onEntry(void* arg) override { _show = Show::Nothing; }
    void onExit() override {
        if (_show == Show::Listening) {
            s3_shake_try_end();
        }
    }

    void onEncoder(int delta) override { set(shake_effort + delta); }
    void onPurpleButtonPress() override { activate_scene(&systemScene); }
    void onDialButtonPress() override { set(shake_effort - 1); }
    void onGreenButtonPress() override { set(shake_effort + 1); }
    void onTouchClick() override {
        if (touchX >= TRY_X && touchX < TRY_X + TRY_W && touchY >= TRY_Y - 4 && touchY < TRY_Y + TRY_H + 4) {
            try_it();
        }
    }
    // "Try it" with the hand-wheel button
    int  focusTargets() override { return 1; }
    void onFocusTargetPress(int k) override { try_it(); }

    void onPoll() override {
        if (_show != Show::Listening) {
            return;
        }
        ShakeTry now = s3_shake_try();
        if (now == ShakeTry::Wakes || now == ShakeTry::TooGentle) {
            _strongest = std::max(_strongest, s3_shake_try_strongest());
        }
        if (now == ShakeTry::Wakes) {
            finish(Show::Wakes);
        } else if (millis() - _started >= TRY_MS && now != ShakeTry::Moving) {
            finish(Show::TooGentle);
        }
    }

    void reDisplay() override {
        background();
        centered_text("Shake to Wake", 24, WHITE, SMALL);
        drawRect(45, 38, 150, 1, 0, DARKGREY);

        for (int i = 0; i < SHAKE_EFFORT_MAX; i++) {
            drawRect(BAR_X + i * BAR_W + 1, BAR_Y, BAR_W - 2, BAR_H, 3, i < shake_effort ? BUTTON_BLUE : GREY_FILL);
        }
        text("Light", BAR_X, 93, LIGHTGREY, TINY, middle_left);
        text("Hard", BAR_X + BAR_W * SHAKE_EFFORT_MAX, 93, LIGHTGREY, TINY, middle_right);
        char buf[16];
        snprintf(buf, sizeof(buf), "%d", shake_effort);
        centered_text(buf, 95, WHITE, SMALL);

        const char* msg   = "";
        int         color = WHITE;
        switch (_show) {
            case Show::Nothing:
                break;
            case Show::Listening:
                msg = "Shake it now";
                break;
            case Show::Wakes:
                msg   = "That would wake it";
                color = GREEN;
                break;
            case Show::TooGentle:
                msg   = "Not enough";
                color = ORANGE;
                break;
            case Show::NoSensor:
                msg   = "No motion sensor";
                color = ORANGE;
                break;
        }
        centered_text(msg, 121, color, SMALL);

        // Strongest movement of the last try, and the strength needed
        auto along = [](float g) { return (int)(std::min(g / METER_G, 1.0f) * BAR_W * SHAKE_EFFORT_MAX); };
        drawRect(BAR_X, METER_Y, BAR_W * SHAKE_EFFORT_MAX, METER_H, 0, GREY_FILL);
        if (_show == Show::Wakes || _show == Show::TooGentle) {
            drawRect(BAR_X, METER_Y, std::max(1, along(_strongest)), METER_H, 0, color);
        }
        drawRect(BAR_X + along(s3_shake_needed()) - 1, METER_Y - 3, 3, METER_H + 6, 0, WHITE);
        centered_text("White line: strength needed", 161, LIGHTGREY, TINY);

        bool on = _show != Show::Listening;
        drawOutlinedRect(TRY_X, TRY_Y, TRY_W, TRY_H, on ? BUTTON_BLUE : GREY_FILL, scene_focus() == 0 ? WHITE : on ? BUTTON_BLUE : GREY_FILL);
        centered_text("Try it", TRY_Y + TRY_H / 2, on ? WHITE : DARKGREY, SMALL);

        drawButtonLegends("Back", shake_effort < SHAKE_EFFORT_MAX ? "Harder" : "", shake_effort > 1 ? "Lighter" : "");
        refreshDisplay();
    }
};

static SleepTimerScene s_sleep_timer;
static ShakeWakeScene  s_shake_wake;
Scene&                 sleepTimerScene = s_sleep_timer;
Scene&                 shakeWakeScene  = s_shake_wake;
