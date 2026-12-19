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

    // Green "Run" (bottom right): no action yet
    void onGreenButtonPress() override {}

    // Orange (centre) "Backup": no action yet
    void onDialButtonPress() override {}


    void onStateChange(state_t old_state) override { request_redisplay(); }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        drawButtonLegends("Back", "Run", "Backup");
        drawError();
        refreshDisplay();
    }
};

PlasmaScene plasmaScene;
