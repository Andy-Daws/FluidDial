#pragma once


#include "Scene.h"

class SystemScene : public Scene {
    int      _selected   = 0;
    uint32_t _mem_drawn  = 0;  // millis() of the last memory readout

public:
    void onPoll() override;
    SystemScene() : Scene("System", 4) {}

    void onEntry(void* arg = nullptr) override;
    void onEncoder(int delta) override;
    void onDialButtonPress() override;
    void onGreenButtonPress() override;
    void onPurpleButtonPress() override;
    void onTouchClick() override;
    void reDisplay() override;

private:
    void activateSelected();
    static int itemCount();
};

extern SystemScene systemScene;

