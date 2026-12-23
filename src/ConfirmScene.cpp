#include "Menu.h"
#include <string>
#include <vector>
#include <cstring>

extern const GFXfont* font[];  // Text.cpp

static bool s_no_back_next = false;  // set by confirm_no_back()
void        confirm_no_back() { s_no_back_next = true; }

class ConfirmScene : public Scene {
    std::string _msg;
    bool        _no_back = false;  // red No, no Back (confirm_no_back())

    // The message box, centred on the 240-px canvas
    static constexpr int BOX_X   = 10;
    static constexpr int BOX_Y   = 80;
    static constexpr int BOX_W   = 220;
    static constexpr int BOX_H   = 100;
    static constexpr int TEXT_W  = BOX_W - 16;  // text width inside the box
    static constexpr int PITCH   = 22;          // SMALL line spacing
    static constexpr int MAX_LINES = 4;         // that fit in the box

    static int width(const std::string& s) { return canvas.textWidth(s.c_str()); }

    // Split s into lines no wider than TEXT_W in the current font. A line
    // breaks after a space, '_', '-' or '.' where one fits (file names often
    // have no spaces), else between characters. Appended to out.
    static void wrap(const std::string& s, std::vector<std::string>& out) {
        size_t start = 0;
        while (start < s.size()) {
            size_t end   = start;  // longest piece that fits: [start, end)
            size_t brk   = 0;      // end after the last break character in it
            while (end < s.size() && width(s.substr(start, end - start + 1)) <= TEXT_W) {
                ++end;
                if (strchr(" _-.", s[end - 1])) {
                    brk = end;
                }
            }
            if (end == start) {
                end = start + 1;  // a single character wider than the box
            } else if (end < s.size() && brk > start) {
                end = brk;  // break after the separator
            }
            std::string line = s.substr(start, end - start);
            while (!line.empty() && line.back() == ' ') {
                line.pop_back();
            }
            out.push_back(line);
            start = end;
            while (start < s.size() && s[start] == ' ') {
                ++start;
            }
        }
    }

public:
    ConfirmScene() : Scene("Confirm") {}
    void onEntry(void* arg) {
        _msg            = (const char*)arg;
        _no_back        = s_no_back_next;
        s_no_back_next  = false;
    }
    ButtonLook buttonLook(int i) override {
        if (_no_back) {
            return i == 0 ? ButtonLook::Red : i == 1 ? ButtonLook::Blanked : ButtonLook::Normal;
        }
        return ButtonLook::Normal;
    }
    void reDisplay() {
        background();

        if (!round_display) {
            drawOutlinedRect(BOX_X, BOX_Y, BOX_W, BOX_H, 0x001a4d, 0x4da6ff);
        }
        size_t nl = _msg.find('\n');
        canvas.setFont(font[MEDIUM]);  // width() measures with the current font
        if (nl == std::string::npos && width(_msg) <= TEXT_W) {
            centered_text(_msg.c_str(), BOX_Y + BOX_H / 2, 0x4da6ff, MEDIUM);  // short: one large line
        } else {
            // A question and (after '\n') a file name: each wrapped to fit
            // the box, at most MAX_LINES in all, the last cut with "..."
            canvas.setFont(font[SMALL]);  // wrap() measures with the current font
            std::vector<std::string> lines;
            if (nl == std::string::npos) {
                wrap(_msg, lines);
            } else {
                wrap(_msg.substr(0, nl), lines);
                wrap(_msg.substr(nl + 1), lines);
            }
            if ((int)lines.size() > MAX_LINES) {
                lines.resize(MAX_LINES);
                std::string& last = lines.back();
                while (!last.empty() && width(last + "...") > TEXT_W) {
                    last.pop_back();
                }
                last += "...";
            }
            int y = BOX_Y + BOX_H / 2 - ((int)lines.size() - 1) * PITCH / 2;
            for (auto const& line : lines) {
                centered_text(line.c_str(), y, 0x4da6ff, SMALL);
                y += PITCH;
            }
        }

        if (_no_back) {
            drawButtonLegends("No", "Yes", "", ORANGE, GREEN, RED);
        } else {
            drawButtonLegends("No", "Yes", "Back");
        }

        refreshDisplay();
    }
    void onPurpleButtonPress() { pop_scene(nullptr); }
    void onGreenButtonPress() {
        dbg_printf("ConfirmScene: Yes pressed\r\n");
        pop_scene((void*)"Confirmed");
    }
    void onDialButtonPress() {
        if (!_no_back) {
            pop_scene(nullptr);
        }
    }
};
ConfirmScene confirmScene;
