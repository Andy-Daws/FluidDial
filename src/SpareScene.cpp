// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Spare (formerly Camera, Blank_3, and before that the Macros menu):
// placeholder scene, opened by the blue Spare icon on the main menu. Only
// the bottom button legends and their handlers remain; add functionality here.

#include "Scene.h"

class SpareScene : public Scene {
public:
    SpareScene() : Scene("Spare", 4) {}

    // Purple (left) button: back to the menu
    void onPurpleButtonPress() override { pop_scene(); }

    // Green button (bottom right)
    void onGreenButtonPress() override {}

    // Orange (centre) button: no action (Back moved to purple)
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

SpareScene spareScene;
