// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// G-Code: placeholder scene, opened by the G-code icon on the main menu (the
// place the Simulate icon had; Simulate is opened from a file's Preview).
// Only the bottom button legends and their handlers so far; add
// functionality here.
//
// Icon (data/gcodetp.png): "G-code icon" from Freepik,
// https://www.freepik.com/premium-vector/g-code-icon-vector-image-can-be-used-3d-printing_229407047.htm

#include "Scene.h"

class GcodeScene : public Scene {
public:
    GcodeScene() : Scene("G-Code", 4) {}

    // Purple (left) button: back to the menu
    void onPurpleButtonPress() override { pop_scene(); }

    // Green button (bottom right): no action yet
    void onGreenButtonPress() override {}

    // Orange (centre) button: no action yet
    void onDialButtonPress() override {}

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        drawButtonLegends("Back", "", "");  // right and centre unused: greyed
        drawError();
        refreshDisplay();
    }
};

GcodeScene gcodeScene;
