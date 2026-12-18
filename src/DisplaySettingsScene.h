#pragma once


#include "Scene.h"

class DisplaySettingsScene : public Scene {
public:
    DisplaySettingsScene() : Scene("Display", 4) {}

    void onEntry(void* arg = nullptr) override;
    void onEncoder(int delta) override;
    void onDialButtonPress() override;
    void onPurpleButtonPress() override;
    void onGreenButtonPress() override;
    void reDisplay() override;
};

extern DisplaySettingsScene displaySettingsScene;

