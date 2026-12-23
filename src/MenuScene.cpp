#include "Menu.h"
#include "PieMenu.h"
#include "System.h"
#include "ConnectionScene.h"
#include "Settings.h"  // thc_enable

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
extern Scene framingFileScene;  // Framing: its file list first (FramingScene.cpp)
extern Scene gcodeScene;
extern Scene statusScene;
extern Scene thcScene;
extern Scene plasmaScene;

extern Scene fileSelectScene;

Scene& jogScene = multiJogScene;


IB statusButton("Status", &statusScene, "statustp.png");
IB homingButton("Homing", &homingScene, "hometp.png");
IB jogButton("Jog", &jogScene, "jogtp.png");
IB framingButton("Framing", &framingFileScene, "framingtp.png");
// G-Code, in the place the Simulate icon had (Simulate is opened from a
// file's Preview). Icon: Freepik, see GcodeScene.cpp.
IB gcodeButton("G-Code", &gcodeScene, "gcodetp.png");

IB filesButton("Files", &fileSelectScene, "filestp.png");

// THC icon: the torch height controller screen (THCScene.cpp, SmartTHC-ESP32)
IB spareButton("THC", &thcScene, "thctp.png");
// The Connection Settings scene takes the About button's place
extern ConnectionScene connectionScene;
IB setupButton("Settings", &connectionScene, "abouttp.png");

class MenuScene : public PieMenu {
public:
    MenuScene() : PieMenu("Main", buttonRadius) {}
    // No on-screen purple/orange/green buttons on the home screen: the strip
    // below the menu shows the machine state instead, and taps there are
    // ignored (see redrawButtons() and screen_button_touched() in
    // Hardware2432.cpp). A menu item opens with a tap, or with the hand-wheel
    // push button (onRotaryButtonPress()).
    bool showButtons() override { return false; }

    // The hand wheel moves the highlight round the ring and onto the plasma
    // logo in the centre: Status ... Settings, Plasma, Status ...
    // _centre_selected is true while the centre logo is highlighted (the
    // ring icons are then all unhighlighted).
    bool _centre_selected = false;

    void select_centre() {
        if (_selected != -1) {
            _items[_selected]->unhighlight();
        }
        _centre_selected = true;
        reDisplay();
    }
    void select_ring(int item) {
        _centre_selected = false;
        select(item);
    }
    void onEncoder(int delta) override {
        // Positions 0 .. n-1 are the ring icons, n is the centre logo
        const int n   = num_items();
        int       pos = _centre_selected ? n : _selected;
        pos           = ((pos + delta) % (n + 1) + (n + 1)) % (n + 1);
        if (pos == n) {
            select_centre();
        } else {
            select_ring(pos);
        }
    }
    // Hand-wheel push button: open the highlighted icon
    void onRotaryButtonPress() override {
        ackBeep();
        if (_centre_selected) {
            push_scene(&plasmaScene);
        } else {
            invoke();
        }
    }

    // Plasma logo in the centre of the ring of icons, in place of the
    // selected item's name. The PNG is 81x81 (was 90x90, made 10% smaller)
    // and is kept in a sprite while the menu is open (onExit() gives it
    // back), filled from its .raw file (tools/png2raw.py). Black is the
    // transparent colour, as for the menu icons.
    static constexpr const char* CENTRE_ICON      = "plasmatp.png";
    static constexpr int         CENTRE_ICON_SIZE = 81;
    LGFX_Sprite*                 _centre_icon     = nullptr;

    void menuBackground() override {
        if (!drawStatusInButtonStrip()) {
            PieMenu::menuBackground();
            return;
        }
        background();
        Point c = Point { 0, 0 }.to_display();
        if (_centre_selected) {
            // Orange ring round the logo, like a highlighted menu icon: the
            // black disc inside keeps the logo's own black (transparent) parts
            drawFilledCircle(c.x, c.y, CENTRE_ICON_SIZE / 2 + 5, HILITE_ORANGE);
            drawFilledCircle(c.x, c.y, CENTRE_ICON_SIZE / 2 + 1, BLACK);
        }
        if (_centre_icon == nullptr) {
            _centre_icon = loadImageSprite(CENTRE_ICON, CENTRE_ICON_SIZE, CENTRE_ICON_SIZE);  // 16-colour, 4 KB
            if (_centre_icon == nullptr) {
                // Not enough memory for a copy: draw from the file this time
                drawPngFile(CENTRE_ICON, Point { 0, 0 });
                return;
            }
        }
        _centre_icon->pushSprite(c.x - CENTRE_ICON_SIZE / 2, c.y - CENTRE_ICON_SIZE / 2, (uint32_t)0);
    }

    // Leaving the menu: give back the icon copies (8 x 1.8 KB, plus 4 KB
    // for the centre logo) so the other screens have that memory. They are
    // filled again from the .raw files the next time the menu is drawn.
    void onExit() override {
        releaseItems();
        if (_centre_icon != nullptr) {
            delete _centre_icon;
            _centre_icon = nullptr;
        }
    }
    void disableIcons() {
        statusButton.disable();
        homingButton.disable();
        jogButton.disable();
        framingButton.disable();
        gcodeButton.disable();
        filesButton.disable();
        spareButton.disable();
        setupButton.enable();
    }
    void enableIcons() {
        statusButton.enable();
        homingButton.enable();
        jogButton.enable();
        framingButton.enable();
        gcodeButton.enable();
        filesButton.enable();
        spareButton.enable();
        setupButton.enable();
    }
    void onEntry(void* arg) {
        PieMenu::onEntry(arg);
        if (_centre_selected && _selected != -1) {
            _items[_selected]->unhighlight();  // the centre logo keeps the highlight
        }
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
        // THC greyed out unless Plasma Setup > THC is Enabled
        if (!thc_enable) {
            spareButton.disable();
        }
    }
    // Centre (the plasma logo): a tap opens the Plasma scene.
    void onTouchClick() override {
        if (touchIsCenter()) {
            select_centre();
            push_scene(&plasmaScene);
            return;
        }
        if (touchedItem(touchX, touchY) != -1) {
            _centre_selected = false;  // a ring icon takes the highlight
        }
        PieMenu::onTouchClick();
    }
    void onTouchHold() override {
        if (touchedItem(touchX, touchY) != -1) {
            _centre_selected = false;
        }
        PieMenu::onTouchHold();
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
    // matches the home screen layout: Status at top, Framing top-right,
    // G-Code right, Jog bottom-right, Homing bottom, Files bottom-left,
    // Spare left, Settings top-left.
    menuScene.addItem(&statusButton);
    menuScene.addItem(&framingButton);
    menuScene.addItem(&gcodeButton);
    menuScene.addItem(&jogButton);
    menuScene.addItem(&homingButton);
    menuScene.addItem(&filesButton);
    menuScene.addItem(&spareButton);
    menuScene.addItem(&setupButton);

    return &menuScene;
}
