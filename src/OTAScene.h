#pragma once


#include "Scene.h"

class OTAScene : public Scene {
public:
    OTAScene() : Scene("OTA Update") {}

    void onEntry(void* arg = nullptr) override;
    void onPurpleButtonPress() override;
    void onGreenButtonPress() override;
    void reDisplay() override;
};

extern OTAScene otaScene;

