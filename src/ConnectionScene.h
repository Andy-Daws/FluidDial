#pragma once


#include "Scene.h"
#include "Button.h"

class ConnectionScene : public Scene {
public:
    ConnectionScene() : Scene("Settings") {}

    void onEntry(void* arg = nullptr) override;
    void onPurpleButtonPress() override;    // Back to the home menu
    void onGreenButtonPress() override;  // ESP-NOW machines / pairing, or Restart (UART)
    void onDialButtonPress() override;   // Display settings
    void onTouchClick() override;        // Interactive button
    void onStateChange(state_t) override;
    void reDisplay() override;

private:
    void onModeSwitchButtonPress();
    void drawSettingsView();
    Button modeSwitchBtn;
};

extern ConnectionScene connectionScene;

