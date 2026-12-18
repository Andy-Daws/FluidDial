// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Simulate (formerly Blank_2, before that the Tools scene): placeholder
// scene, opened by the play icon on the main menu. Only the bottom
// button legends and their handlers remain; add functionality here.

#include "Scene.h"

class SimulateScene : public Scene {
public:
    SimulateScene() : Scene("Simulate", 4) {}

    // Purple (left) button: back to the menu
    void onPurpleButtonPress() override { pop_scene(); }

    // Green button (bottom right)
    void onGreenButtonPress() override {}

    // Orange (centre) button: no action (Back moved to purple)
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

SimulateScene simulateScene;
