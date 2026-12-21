// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// G-Code: a list of G-code tools, opened by the G-code icon on the main
// menu (the place the Simulate icon had; Simulate is opened from a file's
// Preview). Laid out as the Plasma Setup list: one line per option, the
// hand wheel or Next moves the highlight, Select opens it.
//   Strip 'Z' Code  a file list (stripFileScene, FileSelectScene.cpp); a
//                   file opened there asks "Strip Z code from file?"
//
// Icon (data/gcodetp.png): "G-code icon" from Freepik,
// https://www.freepik.com/premium-vector/g-code-icon-vector-image-can-be-used-3d-printing_229407047.htm

#include "Scene.h"

extern Scene stripFileScene;

class GcodeScene : public Scene {
    static constexpr int TOP   = 74;  // centre of the first line
    static constexpr int PITCH = 30;  // one line of text plus a blank line

    struct Option {
        const char* name;
        Scene*      scene;
    };
    static constexpr int N_OPTIONS = 1;
    const Option         _options[N_OPTIONS] = {
        { "Strip 'Z' Code", &stripFileScene },
    };

    int _sel = 0;

public:
    GcodeScene() : Scene("G-Code", 4) {}

    // Purple (left) button: back to the menu (the list starts at the top
    // next time)
    void onPurpleButtonPress() override {
        _sel = 0;
        pop_scene();
    }

    // Centre: Next, wrapping to the top after the last option
    void onDialButtonPress() override {
        if (N_OPTIONS > 1) {
            select((_sel + 1) % N_OPTIONS);
        }
    }

    // Right: Select, the highlighted option's screen (its Back returns here)
    void onGreenButtonPress() override {
        ackBeep();
        push_scene(_options[_sel].scene);
    }

    // Hand wheel: up and down the list, wrapping past either end
    void onEncoder(int delta) override { select(((_sel + delta) % N_OPTIONS + N_OPTIONS) % N_OPTIONS); }

    void select(int n) {
        if (n != _sel) {
            _sel = n;
            reDisplay();
        }
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        for (int i = 0; i < N_OPTIONS; i++) {
            int  y  = TOP + i * PITCH;
            bool on = i == _sel;
            if (on) {
                canvas.fillRoundRect(8, y - 12, 224, 24, 6, BLUE);
            }
            text(_options[i].name, 16, y, on ? WHITE : LIGHTGREY, TINY, middle_left);
        }
        drawButtonLegends("Back", "Select", N_OPTIONS > 1 ? "Next" : "");
        drawError();
        refreshDisplay();
    }
};

GcodeScene gcodeScene;
