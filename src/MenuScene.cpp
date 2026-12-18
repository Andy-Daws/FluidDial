#include "Menu.h"
#include "PieMenu.h"
#ifdef USE_WMB_FSS
#    include "FileMenu.h"
#endif
#include "System.h"
#ifdef USE_WIFI
#    include "WiFiSetupScene.h"
#endif

void noop(void* arg) {}

// TEMPORARY (Version_2): greying out the main-menu icons while FluidNC is
// disconnected is turned OFF, so every screen can be opened and tested on
// the bench without a controller attached.
// TO REVERSE: set this to 1 (or delete the #if/#else/#endif in
// MenuScene::onEntry() below, keeping the original disableIcons() branch).
// Original behaviour: when disconnected, every icon except Settings is
// disabled and can't be opened.
#ifndef DISABLE_ICONS_WHEN_DISCONNECTED
#    define DISABLE_ICONS_WHEN_DISCONNECTED 0
#endif

const int buttonRadius = 30;

static const char* menu_help_text[] = { "FluidDial",
                                        "Touch icon for scene",
                                        "Touch center for help",
                                        "Flick left to go back",
                                        "Authors: @bdring,@Mitch",
                                        "Bradley,@bDuthieDev,",
                                        "@Design8Studio",
                                        "WiFi by @Figamore",
                                        NULL };

// PieMenu axisMenu("Axes", buttonRadius);

class LB : public RoundButton {
public:
    LB(const char* text, callback_t callback, color_t base_color) :
        RoundButton(text, callback, buttonRadius, base_color, GREEN, BLUE, WHITE) {}
    LB(const char* text, Scene* scene, color_t base_color) : RoundButton(text, scene, buttonRadius, base_color, GREEN, BLUE, WHITE) {}
};

constexpr int LIGHTYELLOW = 0xFFF0;
class IB : public ImageButton {
public:
    IB(const char* text, callback_t callback, const char* filename) : ImageButton(text, callback, filename, buttonRadius, WHITE) {}
    IB(const char* text, Scene* scene, const char* filename) : ImageButton(text, scene, filename, buttonRadius, WHITE) {}
};

extern Scene homingScene;
//extern Scene joggingScene;
//extern Scene joggingScene2;
extern Scene multiJogScene;
extern Scene blank1Scene;
extern Scene blank2Scene;
extern Scene statusScene;
extern Scene blank3Scene;

#ifdef USE_WMB_FSS
extern Scene wmbFileSelectScene;
#else
extern Scene fileSelectScene;
#endif

Scene& jogScene = multiJogScene;

extern Scene controlScene;
extern Scene aboutScene;

IB statusButton("Status", &statusScene, "statustp.png");
IB homingButton("Homing", &homingScene, "hometp.png");
IB jogButton("Jog", &jogScene, "jogtp.png");
IB blank1Button("Blank_1", &blank1Scene, "blank1tp.png");
IB blank2Button("Blank_2", &blank2Scene, "blank2tp.png");

#ifdef USE_WMB_FSS
IB filesButton("Files", &wmbFileSelectScene, "filestp.png");
#else
IB filesButton("Files", &fileSelectScene, "filestp.png");
#endif

IB blank3Button("Blank_3", &blank3Scene, "blank3tp.png");
#ifdef USE_WIFI
// WiFi scene replaces About button; will reintroduce display orientation later
extern WiFiSetupScene wifiSetupScene;
IB setupButton("Settings", &wifiSetupScene, "abouttp.png");
#else
IB setupButton("About", &aboutScene, "abouttp.png");
#endif

class MenuScene : public PieMenu {
public:
    MenuScene() : PieMenu("Main", buttonRadius, menu_help_text) {}
    // No on-screen red/orange/green buttons on the home screen: the button
    // strip is left blank and taps there are ignored (see redrawButtons() and
    // screen_button_touched() in Hardware2432.cpp). The physical buttons
    // are not mapped to scenes either (PHYSICAL_BUTTONS_DRIVE_SCENES in
    // Scene.cpp), so nothing opens a menu item except a tap.
    bool showButtons() override { return false; }
    void disableIcons() {
        statusButton.disable();
        homingButton.disable();
        jogButton.disable();
        blank1Button.disable();
        blank2Button.disable();
        filesButton.disable();
        blank3Button.disable();
        setupButton.enable();
    }
    void enableIcons() {
        statusButton.enable();
        homingButton.enable();
        jogButton.enable();
        blank1Button.enable();
        blank2Button.enable();
        filesButton.enable();
        blank3Button.enable();
        setupButton.enable();
    }
    void onEntry(void* arg) {
        PieMenu::onEntry(arg);
#if DISABLE_ICONS_WHEN_DISCONNECTED
        // Original behaviour: grey out all icons but Settings when disconnected.
        if (state == Disconnected) {
            disableIcons();
        } else {
            enableIcons();
        }
#else
        // TEMPORARY (Version_2): always enabled, even when disconnected.
        // See DISABLE_ICONS_WHEN_DISCONNECTED at the top of this file to reverse.
        enableIcons();
#endif
    }
    void onTouchClick() override {
        if (touchIsCenter() && state == Alarm) {
            push_scene(&statusScene);
            return;
        }
        PieMenu::onTouchClick();
    }
    void onStateChange(state_t old_state) override {
        if (state != Disconnected) {
            enableIcons();
            if (old_state == Disconnected) {
#ifdef AUTO_JOG_SCENE
                if (state == Idle) {
                    push_scene(&jogScene);
                    return;
                }
#endif
#ifdef AUTO_HOMING_SCENE
                if (state == Alarm && lastAlarm == 14) {  // Unknown or Unhomed
                    push_scene(&homingScene, (void*)"auto");
                    return;
                }
#endif
            }
        }
        reDisplay();
    }
} menuScene;

Scene* initMenus() {
    // Items are placed clockwise from the top, in the order added. This order
    // matches the home screen layout: Status at top, Blank_1 top-right,
    // Blank_2 right, Jog bottom-right, Homing bottom, Files bottom-left,
    // Blank_3 left, Settings top-left.
    menuScene.addItem(&statusButton);
    menuScene.addItem(&blank1Button);
    menuScene.addItem(&blank2Button);
    menuScene.addItem(&jogButton);
    menuScene.addItem(&homingButton);
    menuScene.addItem(&filesButton);
    menuScene.addItem(&blank3Button);
    menuScene.addItem(&setupButton);

    return &menuScene;
}
