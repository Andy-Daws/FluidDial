// 2026 - Figamore
// Connection Settings (Settings icon): the transport in use, UART or
// ESP-NOW (Transport.h), with Switch Mode, and ESP-NOW pairing / machines.


#include "ConnectionScene.h"
#include "Transport.h"
#include "PeerLink.h"
#include "ESPNowPairingScene.h"
#include "ESPNowMachineScene.h"
#include "TransportScene.h"
#include "Drawing.h"
#include "Menu.h"
#include "System.h"
#include "Button.h"
#include "SystemScene.h"

extern Scene       menuScene;
extern const char* git_info;

// ─── Geometry ─────────────────────────────────────────────────────────────────

static constexpr int BX = 20, BY = 28, BW = 200, BH = 34;       // status badge
static constexpr int CX = 15, CW = 210, CH = 28, CI = 8;        // info cards
static constexpr int SBX = 12, SBY = 160, SBW = 216, SBH = 36;  // switch button

static constexpr int CARD_Y0    = 68;
static constexpr int CARD_PITCH = CH + 4;  // 32 px per card row

// ─── Card drawing helpers ──────────────────────────────────────────────────────

static void drawCard(int y, const char* label, const char* value, int val_color = WHITE) {
    drawOutlinedRect(CX, y, CW, CH, NAVY, WHITE);
    int mid = y + CH / 2 + 2;
    text(label, CX + CI, mid, DARKGREY, TINY, middle_left);
    text(value, CX + CW - CI, mid, val_color, SMALL, middle_right);
}

static void drawCardAuto(int y, const char* label, const char* value, int val_color = WHITE) {
    drawOutlinedRect(CX, y, CW, CH, NAVY, WHITE);
    int mid = y + CH / 2 + 2;
    text(label, CX + CI, mid, DARKGREY, TINY, middle_left);
    static constexpr int VALUE_W = 130;
    auto_text(std::string(value), CX + CW - CI, mid, VALUE_W, val_color, SMALL, middle_right);
}

// ─── Event handlers ───────────────────────────────────────────────────────────

void ConnectionScene::onEntry(void* arg)    { reDisplay(); }
void ConnectionScene::onStateChange(state_t){ reDisplay(); }

void ConnectionScene::onModeSwitchButtonPress() {
    push_scene(&transportScene);
}

void ConnectionScene::onPurpleButtonPress() {
    activate_scene(&menuScene);
}

// Green: ESP-NOW's machines (or pairing, with none yet); in UART mode, Restart
void ConnectionScene::onGreenButtonPress() {
    if (transport_is_espnow()) {
        if (espnow_profile_count() > 0) {
            push_scene(&espnowMachineScene);
        } else {
            push_scene(&espnowPairingScene);
        }
    } else {
        ESP.restart();
    }
}

void ConnectionScene::onDialButtonPress() {
    activate_scene(&systemScene);
}

void ConnectionScene::onTouchClick() {
    modeSwitchBtn.handleTouch(touchX, touchY);
}

// ─── Drawing ──────────────────────────────────────────────────────────────────

void ConnectionScene::drawSettingsView() {
    bool uart_mode = transport_is_uart();

    // ── Status badge ──────────────────────────────────────────────────────────
    int         badge_fill;
    int         badge_outline;
    int         badge_text;
    const char* badge_label;

    if (uart_mode) {
        badge_fill    = 0x001a4d;
        badge_outline = 0x4da6ff;
        badge_label   = "UART Mode";
        badge_text    = 0x4da6ff;
    } else {
        if (espnow_is_connected()) {
            badge_fill    = 0x003300;
            badge_outline = 0xcc66ff;
            badge_label   = "Using ESP-NOW";
            badge_text    = 0xcc66ff;
        } else if (espnow_is_reconnecting()) {
            static const char* rc_frames[] = {"Searching", "Searching.", "Searching..", "Searching..."};
            badge_fill    = 0x1a0033;
            badge_outline = 0xcc66ff;
            badge_label   = rc_frames[(millis() / 400) % 4];
            badge_text    = 0xcc66ff;
        } else if (espnow_is_paired()) {
            badge_fill    = 0x1a001a;
            badge_outline = 0xcc66ff;
            badge_label   = "ESP-NOW Paired";
            badge_text    = 0xcc66ff;
        } else {
            badge_fill    = 0x1a001a;
            badge_outline = 0xcc66ff;
            badge_label   = "ESP-NOW";
            badge_text    = 0xcc66ff;
        }
    }

    int bx = round_display ? 55 : BX;
    int by = round_display ? BY + 6 : BY - 3;
    int bw = round_display ? 130 : BW;
    int bh = round_display ? 24 : BH;
    int ty = round_display ? BY + bh / 2 + 9 : BY + bh / 2 + 3;
    drawOutlinedRect(bx - 5, by, bw + 10, bh + 6, badge_fill, badge_outline);
    centered_text(badge_label, ty, badge_text, round_display ? TINY : SMALL);

    // ── Info section ──────────────────────────────────────────────────────────
    int y = CARD_Y0;

    if (uart_mode) {
        y += 28;
        centered_text("1 Mbaud", y, 0xe02b2b, SMALL);
        y += 20;
        centered_text("Wired UART", y, WHITE, TINY);
    } else {
        y += (round_display ? 8 : 14);
        if (!espnow_is_paired()) {
            centered_text("Not yet paired", y, DARKGREY, TINY);
            y += 18;
            centered_text("Press green to pair", y, 0xcc66ff, TINY);
        } else if (espnow_is_reconnecting()) {
            centered_text("Connection lost", y, YELLOW, TINY);
            y += 18;
            centered_text("Scanning...", y, 0xcc66ff, TINY);
        } else {
            y += 18;
            ESPNowProfileInfo profile;
            int active_profile = espnow_active_profile_index();
            if (active_profile >= 0 && espnow_get_profile((size_t)active_profile, profile)) {
                const char* name = profile.hostname[0] ? profile.hostname : "Selected Machine";
                auto_text(std::string(name), display.width() / 2, y, round_display ? 150 : 190, WHITE, SMALL);
                y += (round_display ? 18 : 22);
            } else {
                y += (round_display ? 14 : 20);
            }
            y += 14;
            if (espnow_is_connected()) {
                int8_t rssi = espnow_rssi();
                if (rssi != 0) {
                    char rssi_buf[16];
                    snprintf(rssi_buf, sizeof(rssi_buf), "%d dBm", rssi);
                    centered_text(rssi_buf, y, 0xcc66ff, SMALL);
                } else {
                    // centered_text(espnow_status_str(), y, 0xcc66ff, SMALL);
                }
            } else {
                centered_text(espnow_status_str(), y, DARKGREY, SMALL);
            }
        }
    }

    {
        int sbx = round_display ? 40 : SBX;
        int sbw = round_display ? 160 : SBW;
        int sby = round_display ? SBY : SBY + 6;
        modeSwitchBtn.font = round_display ? TINY : SMALL;
        modeSwitchBtn.set(sbx, sby, sbw, SBH, "Switch Mode",
                          0x001a4d, 0x4da6ff, 0x4da6ff,
                          [this]() { onModeSwitchButtonPress(); });
    }

    // ── Button legends ────────────────────────────────────────────────────────
    const char* green_label = uart_mode ? "Restart" : espnow_profile_count() > 0 ? "Machines" : "Pair";
    drawButtonLegends("Back", green_label, "More");
}

void ConnectionScene::reDisplay() {
    background();

    const char* title = (round_display && transport_is_espnow()) ? "ESP-NOW" : "Connection Settings";
    if (round_display) {
        centered_text(title, 18);
        drawRect(70, 28, 100, 1, 0, DARKGREY);
    } else {
        drawMenuTitle(title);  // capitals where they fit
        drawRect(55, 22, 130, 1, 0, DARKGREY);
    }

    drawSettingsView();

    drawError();
    refreshDisplay();
}

ConnectionScene connectionScene;

