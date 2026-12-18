// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Blank_3: placeholder scene (formerly the Macros menu). Only the bottom
// button legends and their handlers remain; add functionality here.

#include "Scene.h"

class Blank3Scene : public Scene {
public:
    Blank3Scene() : Scene("Blank_3", 4) {}

    // Purple (left) button, called "red" in the code: back to the menu
    void onRedButtonPress() override { pop_scene(); }

    // Green button (bottom right)
    void onGreenButtonPress() override {}

    // Dial button (bottom centre): no action (Back moved to purple)
    void onDialButtonPress() override {}

    void onLeftFlick() override { pop_scene(); }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        drawButtonLegends("Back", "Green", "");
        drawError();
        refreshDisplay();
    }
};

Blank3Scene blank3Scene;
