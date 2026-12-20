#pragma once

#include "Scene.h"

class BrightnessScene : public Scene {
    int _brightness = 100;  // stored as percentage 0-100

public:
    BrightnessScene() : Scene("Brightness", 4) {}

    void onEntry(void* arg = nullptr) override;
    void onEncoder(int delta) override;
    void onDialButtonPress() override;
    void onPurpleButtonPress() override;
    void reDisplay() override;
    int  getBrightness();

    // Only Back is used: the centre and right buttons are not drawn at all
    ButtonLook buttonLook(int i) override { return i == 0 ? ButtonLook::Normal : ButtonLook::Hidden; }
};

extern BrightnessScene brightnessScene;
