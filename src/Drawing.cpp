// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "System.h"
#include "Drawing.h"
#include "FluidNCModel.h"
#include "RunCode.h"  // drawRunningCode()
#include "alarm.h"
#include <map>
#include <string>
#include <cstring>
#include <cctype>
#include "WiFiConnection.h"
#include "PeerLink.h"

void drawBackground(int color) {
    canvas.fillSprite(color);
}

void drawFilledCircle(int x, int y, int radius, int fillcolor) {
    canvas.fillCircle(x, y, radius, fillcolor);
}
void drawFilledCircle(Point xy, int radius, int fillcolor) {
    Point dispxy = xy.to_display();
    drawFilledCircle(dispxy.x, dispxy.y, radius, fillcolor);
}

void drawCircle(int x, int y, int radius, int thickness, int outlinecolor) {
    for (int i = 0; i < thickness; i++) {
        canvas.drawCircle(x, y, radius - i, outlinecolor);
    }
}
void drawCircle(Point xy, int radius, int thickness, int outlinecolor) {
    Point dispxy = xy.to_display();
    drawCircle(dispxy.x, dispxy.y, radius, thickness, outlinecolor);
}

void drawOutlinedCircle(int x, int y, int radius, int fillcolor, int outlinecolor) {
    canvas.fillCircle(x, y, radius, fillcolor);
    canvas.drawCircle(x, y, radius, outlinecolor);
}
void drawOutlinedCircle(Point xy, int radius, int fillcolor, int outlinecolor) {
    Point dispxy = xy.to_display();
    drawOutlinedCircle(dispxy.x, dispxy.y, radius, fillcolor, outlinecolor);
}

void drawRect(int x, int y, int width, int height, int radius, int bgcolor) {
    canvas.fillRoundRect(x, y, width, height, radius, bgcolor);
}
void drawRect(Point xy, int width, int height, int radius, int bgcolor) {
    Point offsetxy = { width / 2, -height / 2 };    // { 30, -30}
    Point dispxy   = (xy - offsetxy).to_display();  // {i
    drawRect(dispxy.x, dispxy.y, width, height, radius, bgcolor);
}
void drawRect(Point xy, Point wh, int radius, int bgcolor) {
    drawRect(xy, wh.x, wh.y, radius, bgcolor);
}

void drawOutlinedRect(int x, int y, int width, int height, int bgcolor, int outlinecolor) {
    canvas.fillRoundRect(x, y, width, height, 5, bgcolor);
    canvas.drawRoundRect(x, y, width, height, 5, outlinecolor);
}
void drawOutlinedRect(Point xy, int width, int height, int bgcolor, int outlinecolor) {
    Point dispxy = xy.to_display();
    drawOutlinedRect(dispxy.x, dispxy.y, width, height, bgcolor, outlinecolor);
}
void drawPngFile(const char* filename, Point xy) {
    //    drawPngFile(filename, xo(xy.x), yo(xy.y));
    //    drawPngFile(filename, xy.x - 40, xy.y);
    drawPngFile(filename, xy.x, xy.y);
}
void drawPngBackground(const char* filename) {
    drawPngFile(filename, 0, 0);
}
void drawBackground(LGFX_Sprite* sprite) {
    sprite->pushSprite(0, 0);
}
LGFX_Sprite* createPngBackground(const char* filename) {
    LGFX_Sprite* sprite = new LGFX_Sprite(&canvas);
    sprite->setColorDepth(canvas.getColorDepth());
    sprite->createSprite(canvas.width(), canvas.height());
    drawPngFile(sprite, filename, 0, 0);
    return sprite;
}

// We use 1 to mean no background
// 1 is visually indistinguishable from black so losing that value is unimportant
#define NO_BG 1
// clang-format off
std::map<state_t, int> stateBGColors = {
    { Idle,        NO_BG },
    { Alarm,       RED },
    { CheckMode,   WHITE },
    { Homing,      NO_BG },
    { Cycle,       NO_BG },
    { Hold,        YELLOW },
    { Jog,         NO_BG },
    { DoorOpen,  RED },
    { DoorClosed,  YELLOW },
    { GrblSleep,   WHITE },
    { ConfigAlarm, WHITE },
    { Critical,    WHITE },
    { Disconnected, RED },
};
std::map<state_t, int> stateFGColors = {
    { Idle,        LIGHTGREY },
    { Alarm,       BLACK },
    { CheckMode,   BLACK },
    { Homing,      CYAN },
    { Cycle,       GREEN },
    { Hold,        BLACK },
    { Jog,         CYAN },
    { DoorOpen,  BLACK },
    { DoorClosed,  BLACK },
    { GrblSleep,   BLACK },
    { ConfigAlarm, BLACK },
    { Critical,    BLACK },
    { Disconnected, BLACK },
};
// clang-format on

void drawStatus(bool jog_as_idle) {
    static constexpr int x      = 100;
    static constexpr int y      = 24;
    static constexpr int width  = 140;
    static constexpr int height = 36;

    if (state == Disconnected && !wifi_use_uart_mode()) {
        // Not shown in UART mode — fall through to the standard N/C display.
        int         bgColor;
        const char* line1;
        const char* line2;
        if (wifi_use_espnow_mode()) {
            bgColor = 0x1a001a;
            line1   = "ESP-NOW";
            if (espnow_is_reconnecting()) {
                static const char* rc[] = { "Searching", "Searching.", "Searching..", "Searching..." };
                line2 = rc[(millis() / 400) % 4];
            } else {
                line2 = espnow_is_paired() ? "Lost Signal" : "Not Paired";
            }
        } else if (wifi_in_ap_mode()) {
            bgColor = 0x8400;       // dark orange
            line1   = "AP Setup";
            line2   = "192.168.4.1";
        } else if (wifi_is_connected()) {
            bgColor = YELLOW;       // WiFi up, Telnet still connecting
            line1   = "FluidNC";
            static const char* nc_frames[] = { "Connecting", "Connecting.", "Connecting..", "Connecting..." };
            line2   = nc_frames[(millis() / 400) % 4];
        } else {
            bgColor = RED;
            line1   = "WiFi";
            static const char* wifi_frames[] = { "Scanning", "Scanning.", "Scanning..", "Scanning..." };
            line2   = wifi_frames[(millis() / 400) % 4];
        }
        canvas.fillRoundRect((display_short_side() - width) / 2, y, width, height, 5, bgColor);
        centered_text(line1, y + height / 2 - 4, BLACK, SMALL);
        centered_text(line2, y + height / 2 + 12, BLACK, TINY);
        return;
    }

    bool as_idle = jog_as_idle && state == Jog;
    int  bgColor = stateBGColors[as_idle ? Idle : state];
    if (bgColor != 1) {
        canvas.fillRoundRect((display_short_side() - width) / 2, y, width, height, 5, bgColor);
    }
    int fgColor = stateFGColors[as_idle ? Idle : state];
    if (state == Alarm) {
        // "Alarm" over the alarm name (e.g. "Unhomed"), the pair centred
        // vertically in the box on their capitals, placed by baseline:
        // SMALL (FreeSansBold12pt) capitals are 18 px tall (17 above the
        // baseline), TINY (9pt) 13 px (12 above). Neither text has
        // descenders. 18 + 3 gap + 13 = 34 px, 1 px clear top and bottom.
        // Both lines in capitals ("ALARM" / "UNHOMED"). A long alarm name that
        // would not fit the box in capitals keeps its normal case.
        static constexpr int caps1 = 18, caps2 = 13, gap = 3;
        int                  top   = y + (height - (caps1 + gap + caps2)) / 2;
        int                  cx    = canvas.width() / 2;
        std::string          line1 = my_state_string;
        std::string          line2 = alarm_name_short[lastAlarm];
        for (auto& c : line1) {
            c = toupper((unsigned char)c);
        }
        std::string upper2 = line2;
        for (auto& c : upper2) {
            c = toupper((unsigned char)c);
        }
        extern const GFXfont* font[];  // Text.cpp
        canvas.setFont(font[TINY]);
        if (canvas.textWidth(upper2.c_str()) <= width - 8) {
            line2 = upper2;
        }
        text(line1.c_str(), cx, top + caps1 - 1, fgColor, SMALL, baseline_center);
        text(line2.c_str(), cx, top + caps1 + gap + caps2 - 1, fgColor, TINY, baseline_center);
    } else {
        centered_text(as_idle ? "Idle" : my_state_string, y + height / 2 + 3, fgColor, MEDIUM);
    }
}

void drawStatusTiny(int y) {
    static constexpr int width  = 90;
    static constexpr int height = 20;

    int bgColor = stateBGColors[state];
    if (bgColor != 1) {
        canvas.fillRoundRect((display_short_side() - width) / 2, y, width, height, 5, bgColor);
    }
    centered_text(my_state_string, y + height / 2 + 3, stateFGColors[state], TINY);
}

extern const GFXfont* font[];  // Text.cpp

// Job progress bar: grey track, green fill for the percentage FluidNC last
// reported (empty until it reports one). "0%" is left-justified at the left
// screen edge and "100%" right-justified at the right edge; the bar fills the
// space between with the same gap to each label. Labels are stretched 1.5x
// vertically. y is the top of the bar. Used by Status and Plasma.
void drawProgressBar(int y, int percent) {
    static constexpr int   height  = 15;    // was 10
    static constexpr int   margin  = 4;     // screen edge to label
    static constexpr int   gap     = 6;     // label to bar
    static constexpr float label_v = 1.5f;  // label height scale
    canvas.setFont(font[TINY]);
    int screen_w  = display_short_side();
    int w100      = canvas.textWidth("100%");
    int bar_left  = margin + canvas.textWidth("0%") + gap;
    int bar_right = screen_w - margin - w100 - gap;
    int bar_width = bar_right - bar_left;
    int mid_y     = y + height / 2;

    canvas.setTextSize(1.0f, label_v);
    canvas.setTextColor(LIGHTGREY);
    canvas.setTextDatum(middle_left);
    canvas.drawString("0%", margin, mid_y);
    canvas.drawString("100%", bar_right + gap, mid_y);
    canvas.setTextSize(1);  // other drawing assumes unscaled text

    drawRect(bar_left, y, bar_width, height, height / 2, LIGHTGREY);
    int p     = percent >= 0 ? percent : myPercent;  // default: FluidNC's job %
    int pct   = p < 0 ? 0 : (p > 100 ? 100 : p);
    int width = (bar_width * pct) / 100;
    if (width > 0) {
        drawRect(bar_left, y, width, height, height / 2, GREEN);
    }
}

// Running code: the line FluidNC read last (highlighted), one before it and
// three after, with the top row at y. Only G-code lines are listed; blank and
// comment-only lines were left out when the file was read (RunCode.h).
// FluidNC reads ahead of the motion, so the highlighted line can be a few
// moves ahead of the torch. Used by Plasma and Simulate.
static constexpr int CODE_ROW   = 22;  // row pitch
static constexpr int CODE_ROWS  = 5;
static constexpr int CODE_FOCUS = 1;  // row of the current line

void drawCodeRows(int y, int cur, int n, std::string (*line)(int), const char* after_last) {
    static constexpr int X = 8;
    int                  w = display_short_side() - 2 * X;
    if (cur < 0) {
        cur = 0;  // nothing read yet: the first line is next
    }
    for (int r = 0; r < CODE_ROWS; ++r) {
        int i   = cur - CODE_FOCUS + r;
        int row = y + r * CODE_ROW;
        if (i < 0) {
            continue;
        }
        if (i >= n) {
            if (i == n && after_last) {
                centered_text(after_last, row + CODE_ROW / 2, DARKGREY, TINY);
            }
            break;
        }
        int color = LIGHTGREY;
        if (r == CODE_FOCUS) {
            drawRect(X - 4, row - 1, w + 8, CODE_ROW - 2, 4, NAVY);
            color = WHITE;
        } else if (r < CODE_FOCUS) {
            color = DARKGREY;  // already read
        }
        canvas.setFont(font[TINY]);  // auto_text() measures with the current font
        auto_text(line(i), X, row + 1, w, color, TINY, top_left, false, false);
    }
}

void drawRunningCode(int y) {
    int mid = y + (CODE_ROWS * CODE_ROW) / 2;
    if (!myJobActive || !myJobFile[0]) {
        centered_text("No job running", mid, DARKGREY, TINY);
        return;
    }
    if (!runcode_matches(myJobFile)) {
        // Started some other way (not Run on the pendant's Preview)
        centered_text("Code not loaded", mid, DARKGREY, TINY);
        return;
    }
    int n = runcode_count();
    if (n == 0) {
        // Nothing kept: say why (the free memory when Run was pressed)
        if (runcode_truncated()) {
            centered_text("Code not loaded: low memory", mid - 10, DARKGREY, TINY);
            centered_text((std::to_string(runcode_start_free() / 1024) + " KB free").c_str(), mid + 12, DARKGREY, TINY);
        } else {
            centered_text("No G-code lines in file", mid, DARKGREY, TINY);
        }
        return;
    }
    uint32_t pos = (uint32_t)(myJobPercent * runcode_file_size() / 100.0f + 0.5f);
    drawCodeRows(y, runcode_index_at(pos), n, runcode_text, runcode_truncated() ? "(rest of file not loaded)" : nullptr);
}

static void box_text(LGFX_Sprite& dst, const char* msg, int x, int y, int color, fontnum_t fontnum) {
    dst.setFont(font[fontnum]);
    dst.setTextDatum(middle_center);
    dst.setTextColor(color);
    dst.drawString(msg, x, y);
}

// Draws the machine-state box (or the Wi-Fi / ESP-NOW connection state when
// disconnected) into any sprite: x,y = top-left of the box. stateFont is used
// for the state name, linkFont for the smaller connection labels.
void drawStatusBox(LGFX_Sprite& dst, int x, int y, int width, int height, fontnum_t stateFont, fontnum_t linkFont) {
    int cx    = x + width / 2;
    int ytext = y + height / 2 + (height * 3 + 12) / 25;  // +3 px at the original 25 px height

    if (state == Disconnected && !wifi_use_uart_mode()) {
        // Not shown in UART mode — fall through to the standard N/C display.
        int         bgColor;
        const char* label;
        if (wifi_use_espnow_mode()) {
            bgColor = 0x1a001a;
            if (espnow_is_reconnecting()) {
                static const char* rc[] = { "Searching", "Search.", "Search..", "Search..." };
                label = rc[(millis() / 400) % 4];
            } else {
                label = espnow_is_paired() ? "ESP-NOW" : "Unpaired";
            }
        } else if (wifi_in_ap_mode()) {
            bgColor = 0x8400;    // dark orange
            label   = "AP Mode";
        } else if (wifi_is_connected()) {
            bgColor = YELLOW;   // WiFi up, Telnet still connecting
            static const char* nc_frames[] = { "FluidNC", "FluidNC.", "FluidNC..", "FluidNC..." };
            label   = nc_frames[(millis() / 400) % 4];
        } else {
            bgColor = RED;
            static const char* wifi_frames[] = { "WiFi", "WiFi.", "WiFi..", "WiFi..." };
            label   = wifi_frames[(millis() / 400) % 4];
        }
        dst.fillRoundRect(x, y, width, height, 5, bgColor);
        box_text(dst, label, cx, ytext, BLACK, linkFont);
        return;
    }

    int bgColor = stateBGColors[state];
    if (bgColor != 1) {
        dst.fillRoundRect(x, y, width, height, 5, bgColor);
    }
    box_text(dst, my_state_string, cx, ytext, stateFGColors[state], stateFont);
}

void drawStatusSmall(int y) {
    static constexpr int width  = 90;
    static constexpr int height = 25;
    drawStatusBox(canvas, (display_short_side() - width) / 2, y, width, height, SMALL, TINY);
}

Stripe::Stripe(int x, int y, int width, int height, fontnum_t font, int gap)
    : _x(x), _width(width), _height(height), _gap(gap), _y(y), _font(font) {}

void Stripe::draw(char left, const char* right, bool highlighted, int left_color) {
    char t[2] = { left, '\0' };
    draw(t, right, highlighted, left_color);
}
void Stripe::draw(const char* left, const char* right, bool highlighted, int left_color) {
    drawOutlinedRect(_x, _y, _width, _height, highlighted ? BLUE : NAVY, WHITE);
    if (*left) {
        text(left, text_left_x(), text_middle_y(), left_color, _font, middle_left);
    }
    if (*right) {
        text(right, text_right_x(), text_middle_y(), WHITE, _font, middle_right);
    }
    advance();
}
void Stripe::draw(const char* center, bool highlighted) {
    drawOutlinedRect(_x, _y, _width, _height, highlighted ? BLUE : NAVY, WHITE);
    text(center, text_center_x(), text_middle_y(), WHITE, _font, middle_center);
    advance();
}

#define PUSH_BUTTON_LINE 212
#define DIAL_BUTTON_LINE 228

static int side_button_line() {
    return round_display ? PUSH_BUTTON_LINE : DIAL_BUTTON_LINE;
}

// This shows on the display what the button currently do.
// A legend with a '\n' is drawn as two lines centred on each other, the pair
// centred on the legend line as far as the 240-px canvas allows: the second
// line must end above the button strip, so the pair may sit a few pixels
// higher. y1 / y2 are the two lines' middles.
static void two_line_ys(int& y1, int& y2) {
    static constexpr int pitch  = 14;  // line spacing; TINY capitals are 13 px tall
    static constexpr int half_h = 7;   // half a line of capitals
    y1                          = DIAL_BUTTON_LINE - pitch / 2;
    y2                          = y1 + pitch;
    int over                    = y2 + half_h - (canvas.height() - 1);
    if (over > 0) {
        y1 -= over;
        y2 -= over;
    }
}

// Which on-screen buttons the current scene labels (0 purple, 1 orange,
// 2 green), as last drawn. Used by the hand-wheel button mode (Scene.cpp) to
// skip buttons that do nothing. Reset on every scene change.
static bool s_legend_set[3]   = { false, false, false };
static bool s_legends_drawn   = false;

void reset_button_legends() {
    s_legend_set[0] = s_legend_set[1] = s_legend_set[2] = false;
    s_legends_drawn                                      = false;
}
bool button_has_legend(int i) {
    // A scene that draws no legends at all: treat every button as usable
    return !s_legends_drawn || (i >= 0 && i < 3 && s_legend_set[i]);
}

void drawButtonLegends(const char* purple, const char* green, const char* orange, int centreColor, int greenColor, int purpleColor) {
    s_legends_drawn = true;
    s_legend_set[0] = purple && *purple;
    s_legend_set[1] = orange && *orange;
    s_legend_set[2] = green && *green;

    text(purple, round_display ? 50 : 10, side_button_line(), purpleColor, TINY, middle_left);

    // Green (right): one line right-aligned, or two lines (with '\n')
    // centred on each other, the wider line right-aligned
    int         right  = display_short_side() - (round_display ? 50 : 10);
    const char* grn_nl = strchr(green, '\n');
    if (grn_nl) {
        extern const GFXfont* font[];  // Text.cpp
        std::string           l1(green, grn_nl - green);
        canvas.setFont(font[TINY]);
        int w1 = canvas.textWidth(l1.c_str());
        int w2 = canvas.textWidth(grn_nl + 1);
        int cx = right - (w1 > w2 ? w1 : w2) / 2;
        int y1, y2;
        two_line_ys(y1, y2);
        text(l1.c_str(), cx, y1, greenColor, TINY, middle_center);
        text(grn_nl + 1, cx, y2, greenColor, TINY, middle_center);
    } else {
        text(green, right, side_button_line(), greenColor, TINY, middle_right);
    }

    // Centre: one line, or two centred lines (with '\n')
    const char* nl = strchr(orange, '\n');
    if (nl) {
        int y1, y2;
        two_line_ys(y1, y2);
        centered_text(std::string(orange, nl - orange).c_str(), y1, centreColor);
        centered_text(nl + 1, y2, centreColor);
    } else {
        centered_text(orange, DIAL_BUTTON_LINE, centreColor);
    }
}

void drawCentreChoiceLegend(const char* left, const char* right, bool right_selected, int color) {
    s_legends_drawn = true;
    s_legend_set[1] = true;  // the centre button toggles the choice
    extern const GFXfont* font[];  // Text.cpp
    canvas.setFont(font[TINY]);
    canvas.setTextSize(1);
    int w_left  = canvas.textWidth(left);
    int w_slash = canvas.textWidth(" / ");  // spaced: "mm / in"
    int w_right = canvas.textWidth(right);
    int x       = canvas.width() / 2 - (w_left + w_slash + w_right) / 2;
    int y       = DIAL_BUTTON_LINE;
    text(left, x, y, color, TINY, middle_left);
    text(" / ", x + w_left, y, color, TINY, middle_left);
    text(right, x + w_left + w_slash, y, color, TINY, middle_left);

    // Box round the selected choice: 3 px clear each side, 19 px tall,
    // centred on the legend line (ends at y 237, inside the 240-px canvas)
    static constexpr int pad = 3, half_h = 9, radius = 3;
    int bx = right_selected ? x + w_left + w_slash : x;
    int bw = right_selected ? w_right : w_left;
    canvas.drawRoundRect(bx - pad, y - half_h, bw + 2 * pad, 2 * half_h + 1, radius, color);
}

void putDigit(int& n, int x, int y, int color, fontnum_t font = MEDIUM) {
    char txt[2] = { '\0', '\0' };
    txt[0]      = "0123456789"[n % 10];
    n /= 10;
    text(txt, x, y, color, font, middle_right);
}
void fancyNumber(pos_t n, int n_decimals, int hl_digit, int x, int y, int text_color, int hl_text_color, fontnum_t font = SMALL) {
    int       n_digits = n_decimals + 1;
    int       i;
    bool      isneg = n < 0;
    if (isneg) {
        n = -n;
    }
#ifdef E4_POS_T
    for (i = 4; i > n_decimals; --i) {
        if (i == (n_decimals + 1)) {  // Round
            n += 5;
        }
        n /= 10;
    }
#else
    for (i = 0; i < n_decimals; i++) {
        n *= 10;
    }
#endif
    const int char_width = (font == TINY ? 10 : (font == SMALL ? 14 : 20));

    int ni = (int)n;
    for (i = 0; i < n_decimals; i++) {
        putDigit(ni, x, y, i == hl_digit ? hl_text_color : text_color, font);
        x -= char_width;
    }
    if (n_decimals) {
        text(".", x - char_width / 2, y, text_color, font, middle_center);
        x -= char_width;
    }
    do {
        putDigit(ni, x, y, i++ == hl_digit ? hl_text_color : text_color, font);
        x -= char_width;
    } while (ni || i <= hl_digit);
    if (isneg) {
        text("-", x, y, text_color, font, middle_right);
    }
}

void DRO::drawHoming(int axis, bool highlight, bool homed) {
    text(axisNumToCStr(axis), text_left_x(), text_middle_y(), myLimitSwitches[axis] ? GREEN : YELLOW, _font, middle_left);
    fancyNumber(myAxes[axis], num_digits(), -1, text_right_x(), text_middle_y(), highlight ? (homed ? GREEN : RED) : DARKGREY, RED, _font);
    advance();
}

void DRO::draw(int axis, int hl_digit, bool highlight) {
    text(axisNumToCStr(axis), text_left_x(), text_middle_y(), highlight ? GREEN : DARKGREY, _font, middle_left);
    fancyNumber(
        myAxes[axis], num_digits(), hl_digit, text_right_x(), text_middle_y(), highlight ? WHITE : DARKGREY, highlight ? RED : DARKGREY, _font);
    advance();
}

void DRO::draw(int axis, bool highlight) {
    Stripe::draw(axisNumToChar(axis), pos_to_cstr(myAxes[axis], num_digits()), highlight, myLimitSwitches[axis] ? GREEN : WHITE);
}

void LED::draw(bool highlighted) {
    drawOutlinedCircle(_x, _y, _radius, (highlighted) ? GREEN : DARKGREY, WHITE);
    _y += _gap;
}

// Scene title at the top of the screen, in capitals. A title that would be
// too wide in capitals for the gap between the WiFi bars (left) and the
// battery icon (right), about 178 px centred, keeps its normal case.
void drawMenuTitle(const char* name) {
    static constexpr int max_w = 178;
    std::string          upper = name;
    for (auto& c : upper) {
        c = toupper((unsigned char)c);
    }
    extern const GFXfont* font[];  // Text.cpp
    canvas.setFont(font[TINY]);
    centered_text(canvas.textWidth(upper.c_str()) <= max_w ? upper.c_str() : name, 12);
}

void drawWiFiSignalBars(int x0, int y_bot) {
    int bars;
    int bar_color;

    if (wifi_use_espnow_mode()) {
        bars      = espnow_signal_bars();
        bar_color = 0xcc66ff;
        if (bars == 0) return;
    } else {
        if (!wifi_is_connected()) return;
        bars      = wifi_signal_bars();
        bar_color = GREEN;
    }

    static constexpr int W   = 3;
    static constexpr int GAP = 2;
    static const     int H[] = { 4, 7, 10, 13 };   // heights: weak → strong

    for (int i = 0; i < 4; i++) {
        int color = (i < bars) ? bar_color : DARKGREY;
        canvas.fillRect(x0 + i * (W + GAP), y_bot - H[i], W, H[i], color);
    }
}

void drawBatteryLevel(int x0, int y_bot) {
    int level = battery_level();
    if (level < 0) return;

    constexpr int W  = 20;
    constexpr int H  = 13;
    constexpr int NW = 4;
    constexpr int NH = 7;

    bool charging = battery_charging();

    int fill_w, fill_color;
    if (level >= 75) {
        fill_w = W - 2;
        fill_color = GREEN;
    } else if (level >= 50) {
        fill_w = (W - 2) / 2;
        fill_color = GREEN;
    } else if (level >= 25) {
        fill_w = (W - 2) / 4;
        fill_color = YELLOW;
    } else {
        fill_w = 2;
        fill_color = RED;
    }
    if (charging) fill_color = BLACK;

    // Body outline and nub
    canvas.drawRect(x0, y_bot - H, W, H, WHITE);
    canvas.fillRect(x0 + W, y_bot - (H + NH) / 2, NW, NH, WHITE);

    // Level fill
    if (fill_w > 0) {
        canvas.fillRect(x0 + 1, y_bot - H + 1, fill_w, H - 2, fill_color);
    }

    // Lightning bolt overlay when charging
    if (charging) {
        int bx = x0 + W / 2;
        int by = y_bot - (H + 1) / 2;  // vertical center
        canvas.fillTriangle(bx + 3, by - 4, bx - 1, by, bx + 3, by, GREEN);
        canvas.fillTriangle(bx - 3, by, bx + 1, by, bx - 3, by + 4, GREEN);
    }
}

static void drawBatteryLevelOverlay() {
    if (round_display) return;   // M5 Dial: battery indicator only shown in menu scene
    int level = battery_level();
    if (level < 0) return;
    drawBatteryLevel(display_short_side() - 29, 20);
}

static void drawWiFiSignalOverlay() {
    if (round_display) return;   // M5 Dial: WiFi indicator only shown in menu scene
    drawWiFiSignalBars(5, 20);
}

void refreshDisplay() {
    drawWiFiSignalOverlay();
    drawBatteryLevelOverlay();
    display.startWrite();
    canvas.pushSprite(sprite_offset.x, sprite_offset.y);
    display.endWrite();
    update_button_states();  // buttons greyed / restored as the legends just drawn say
}

void drawError() {
    if (lastError) {
        if ((milliseconds() - errorExpire) < 0) {
            canvas.fillCircle(120, 120, 95, RED);
            drawCircle(120, 120, 95, 5, WHITE);
            centered_text("Error", 95, WHITE, MEDIUM);
            centered_text(decode_error_number(lastError), 140, WHITE, TINY);
        } else {
            lastError = 0;
        }
    }
}
