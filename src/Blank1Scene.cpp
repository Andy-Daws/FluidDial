// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Blank_1: placeholder scene (formerly the Probe scene). Only the bottom
// button legends and their handlers remain; add functionality here.

#include "Scene.h"

class Blank1Scene : public Scene {
public:
    Blank1Scene() : Scene("Blank_1", 4) {}

    // Purple (left) button, called "red" in the code
    void onRedButtonPress() override {}

    // Green button (bottom right)
    void onGreenButtonPress() override {}

    // Dial button (bottom centre): back to the menu
    void onDialButtonPress() override { pop_scene(); }

    void onLeftFlick() override { pop_scene(); }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        drawButtonLegends("Purple", "Green", "Back");
        drawError();
        refreshDisplay();
    }
};

Blank1Scene blank1Scene;
