#pragma once


#include "Scene.h"

class TransportScene : public Scene {
    int _selected = 0;

public:
    TransportScene() : Scene("Transport", 4) {}

    void onEntry(void* arg = nullptr) override;
    void onEncoder(int delta) override;
    void onDialButtonPress() override;
    void onGreenButtonPress() override;
    void onPurpleButtonPress() override;
    void onTouchClick() override;
    void reDisplay() override;

    // Cancel and Select are used: the centre button is not drawn at all
    ButtonLook buttonLook(int i) override { return i == 1 ? ButtonLook::Hidden : ButtonLook::Normal; }

private:
    void confirmSelection();
};

extern TransportScene transportScene;

