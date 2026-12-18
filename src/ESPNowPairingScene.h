#pragma once

#include "Scene.h"

class ESPNowPairingScene : public Scene {
    Scene* _fallback = nullptr;
public:
    ESPNowPairingScene() : Scene("Pair") {}

    void onEntry(void* arg = nullptr) override;
    void onExit() override;
    void onPurpleButtonPress() override;
    void onPoll() override;
    void reDisplay() override;
};

extern ESPNowPairingScene espnowPairingScene;

