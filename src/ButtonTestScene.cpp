// Button Test: shows the hard-wired buttons live.
// Opened from the orange "More" button on the System page (Settings > More).
// Back returns to the System page; Close goes straight to the main menu.
// While this screen is shown the buttons' machine actions (Reset,
// Hold / Resume, Pause Home) are off: the scene captures them.
//
// Each button is a circle, filled while it is pressed (debounced level),
// with its debounced press count inside. Red, blue and yellow are in a row;
// the encoder push button (white, capacitive CYD only, GPIO35) is below red
// and shows "--" when the board has no encoder button input. To the right of
// its "Encoder" label is the hand-wheel count (steps, + one way, - the other).

#include "Scene.h"
#include "Drawing.h"
#include "System.h"
#include "Text.h"

extern int rotary_button_pin;  // Hardware2432.cpp, -1 when not fitted

class ButtonTestScene : public Scene {
    static constexpr int N        = 4;  // red, blue, yellow, encoder
    static constexpr int ENCODER  = 3;
    static constexpr int CIRCLE_Y = 110;
    static constexpr int RADIUS   = 26;
    static constexpr int LABEL_Y  = 150;
    static constexpr int ENC_Y    = 188;  // encoder circle, below red

    bool     _down[N]    = { false, false, false, false };
    uint32_t _presses[N] = { 0, 0, 0, 0 };
    int32_t  _enc_count  = 0;  // hand-wheel counts since entry or Clear

    static int x_of(int i) { return i == ENCODER ? 40 : 40 + 80 * i; }
    static int y_of(int i) { return i == ENCODER ? ENC_Y : CIRCLE_Y; }

    void clear_counts() {
        for (int i = 0; i < N; i++) {
            _presses[i] = 0;
        }
        _enc_count = 0;
    }

public:
    ButtonTestScene() : Scene("Button Test") {}

    bool capturesPhysicalButtons() override { return true; }

    void onPhysicalButton(int button, bool pressed) override {
        if (button < 0 || button >= N) {
            return;
        }
        _down[button] = pressed;
        if (pressed) {
            _presses[button]++;
        }
        reDisplay();
    }

    void onEntry(void* arg) override {
        for (int i = 0; i < N; i++) {
            _down[i] = false;
        }
        clear_counts();
    }

    // Purple (left): back to the screen this was opened from
    void onPurpleButtonPress() override { pop_scene(); }
    void onLeftFlick() override { pop_scene(); }

    // Orange (centre) "Close": straight back to the main (menu) screen
    void onDialButtonPress() override {
        extern Scene menuScene;
        activate_at_top_level(&menuScene);
    }

    // Green (right): zero the counts
    void onGreenButtonPress() override {
        clear_counts();
        reDisplay();
    }

    // Hand wheel: count its steps (encoder scale 1 = raw counts)
    void onEncoder(int delta) override {
        _enc_count += delta;
        reDisplay();
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void reDisplay() override {
        static const char* const names[3]  = { "E Stop", "Home", "Pause" };
        static const int         colors[N] = { RED, BUTTON_BLUE, YELLOW, WHITE };

        background();
        drawMenuTitle(current_scene->name());
        drawStatus();

        centered_text("'Press / turn to test'", 72, LIGHTGREY, TINY);

        for (int i = 0; i < N; i++) {
            int x = x_of(i);
            int y = y_of(i);
            if (_down[i]) {
                drawFilledCircle(x, y, RADIUS, colors[i]);
            } else {
                drawFilledCircle(x, y, RADIUS, BLACK);
                drawCircle(x, y, RADIUS, 3, colors[i]);
            }
            // Count inside the circle: black on a filled (pressed) circle
            bool        fitted = i != ENCODER || rotary_button_pin != -1;
            std::string count  = fitted ? std::to_string(_presses[i]) : "--";
            text(count, x, y, _down[i] ? BLACK : WHITE, SMALL, middle_center);
            if (i < 3) {
                text(names[i], x, LABEL_Y, colors[i], TINY, middle_center);
            }
        }
        text("Encoder", x_of(ENCODER) + RADIUS + 8, ENC_Y, WHITE, TINY, middle_left);
        text(std::to_string(_enc_count), 154, ENC_Y, CYAN, SMALL, middle_left);

        drawButtonLegends("Back", "Clear", "Close");
        drawError();
        refreshDisplay();
    }
};

ButtonTestScene buttonTestScene;
