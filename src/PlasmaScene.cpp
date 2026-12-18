// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma: placeholder scene, opened by tapping the plasma logo in the centre
// of the main menu. Title, status and bottom button legends as for the other
// scenes; add functionality here.

#include "Scene.h"

class PlasmaScene : public Scene {
public:
    PlasmaScene() : Scene("Plasma", 4) {}

    // Purple (left) button: back to the menu
    void onPurpleButtonPress() override { pop_scene(); }

    // Green button (bottom right)
    void onGreenButtonPress() override {}

    // Orange (centre) button: no action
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

PlasmaScene plasmaScene;
