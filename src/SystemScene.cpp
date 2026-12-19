// 2026 - Figamore
// SystemScene.cpp — "More" settings hub: display orientation, restart, sleep.


#include "SystemScene.h"
#include "DisplaySettingsScene.h"
#include "BrightnessScene.h"
#include "WiFiSetupScene.h"
#include "WiFiConnection.h"   // wifi_request_ota_reboot()
#include "Drawing.h"
#include "System.h"
#include "FluidNCModel.h"
#include <esp_heap_caps.h>

struct SysItem {
    const char* label;
    const char* sublabel;
};

static const SysItem items[] = {
    { "Restart",    ""                   },
    { "Orientation",    "" },
    { "Brightness", ""     },
    { "OTA Update", ""  },
};
static const int N_ITEMS = (int)(sizeof(items) / sizeof(items[0]));

static constexpr int ITEM_H_ROUND     = 38;
static constexpr int ITEM_PITCH_ROUND = 38;
static constexpr int ITEM_H_CYD       = 34;  // smaller than before, to make room for
static constexpr int ITEM_PITCH_CYD   = 36;  // the memory readout under the list
static constexpr int MEM_Y_CYD        = 194; // memory readout lines (legends are at 228)
static constexpr int MEM_Y2_CYD       = 210;
static constexpr uint32_t MEM_REFRESH_MS = 1000;
static constexpr int START_Y_ROUND    = 38;
static constexpr int START_Y_CYD      = 46;

int SystemScene::itemCount() { return N_ITEMS; }

void SystemScene::onEntry(void* arg) {
    _selected = 0;
    reDisplay();
}

// Keep the memory readout current while this screen is open
void SystemScene::onPoll() {
    if (millis() - _mem_drawn >= MEM_REFRESH_MS) {
        reDisplay();
    }
}

void SystemScene::onEncoder(int delta) {
    _selected += delta;
    if (_selected < 0)        _selected = N_ITEMS - 1;
    if (_selected >= N_ITEMS) _selected = 0;
    reDisplay();
}

void SystemScene::activateSelected() {
    switch (_selected) {
        case 0:
            esp_restart();
            break;
        case 1:
            activate_scene(&displaySettingsScene);
            break;
        case 2:
            activate_scene(&brightnessScene);
            break;
        case 3:
            wifi_request_ota_reboot();
            break;
    }
}

// Orange (centre) "More": open the Button Test screen. Back there returns here.
extern Scene buttonTestScene;
void SystemScene::onDialButtonPress()  { push_scene(&buttonTestScene); }
void SystemScene::onGreenButtonPress() { activateSelected(); }
void SystemScene::onPurpleButtonPress()   { activate_scene(&wifiSetupScene); }

void SystemScene::onTouchClick() {
    int item_h    = round_display ? ITEM_H_ROUND    : ITEM_H_CYD;
    int item_pitch = round_display ? ITEM_PITCH_ROUND : ITEM_PITCH_CYD;
    int start_y   = round_display ? START_Y_ROUND   : START_Y_CYD;
    for (int i = 0; i < N_ITEMS; i++) {
        int y = start_y + i * item_pitch;
        if (touchX >= 30 && touchX <= 210 && touchY >= y - 2 && touchY < y + item_h - 4) {
            _selected = i;
            reDisplay();
            activateSelected();
            return;
        }
    }
}

void SystemScene::reDisplay() {
    int item_h     = round_display ? ITEM_H_ROUND    : ITEM_H_CYD;
    int item_pitch = round_display ? ITEM_PITCH_ROUND : ITEM_PITCH_CYD;
    int start_y    = round_display ? START_Y_ROUND   : START_Y_CYD;

    background();
    centered_text("Settings", 16);
    drawRect(55, 26, 130, 1, 0, DARKGREY);

    for (int i = 0; i < N_ITEMS; i++) {
        int  y   = start_y + i * item_pitch;
        bool sel = (i == _selected);

        if (sel) {
            drawOutlinedRect(30, y, 180, item_h - 4, 0x001a4d, 0x4da6ff);
        }

        bool has_sub  = items[i].sublabel[0] != '\0';
        int  label_y  = has_sub ? y + item_h / 4 : y + item_h / 2;
        int  sub_y    = y + item_h * 3 / 4;
        centered_text(items[i].label,    label_y, sel ? WHITE    : LIGHTGREY, SMALL);
        if (has_sub) {
            centered_text(items[i].sublabel, sub_y, sel ? 0x4da6ff : DARKGREY, TINY);
        }
    }

    if (!round_display) {
        int mv = battery_millivolts();
        if (mv > 0) {
            char buf[16];
            snprintf(buf, sizeof(buf), "%d.%02d V", mv / 1000, (mv % 1000) / 10);
            centered_text(buf, 36, DARKGREY, TINY);
        }

        // Memory (heap) in KB: free now and the largest single block that
        // could be allocated; then the lowest it has been since start-up
        // and what was running when it got there (mem_mark())
        char mem[48];
        snprintf(mem,
                 sizeof(mem),
                 "RAM free %uK  blk %uK",
                 (unsigned)(esp_get_free_heap_size() / 1024),
                 (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) / 1024));
        centered_text(mem, MEM_Y_CYD, LIGHTGREY, TINY);
        snprintf(mem, sizeof(mem), "low %uK at %s", (unsigned)(esp_get_minimum_free_heap_size() / 1024), mem_low_tag());
        centered_text(mem, MEM_Y2_CYD, LIGHTGREY, TINY);
    }
    _mem_drawn = millis();

    drawButtonLegends("Back", "Select", "More");
    refreshDisplay();
}

SystemScene systemScene;

