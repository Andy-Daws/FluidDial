// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Plasma Setup: opened by the orange Setup button on the Plasma screen when
// the machine is Idle. Lists the plasma settings (PlasmaSettings.h,
// GcodeState.h), one per line with a blank line between. The hand wheel or the
// centre Next button moves the highlight; the right Select button opens the
// highlighted setting's own screen. Purple: Back, to Plasma.
//
// Each setting's screen (PlasmaValueScene, one per setting) shows
// "Plasma Setup" on the first line and the setting's name on the second.
// The knob changes the value. Centre (green): Enter stores it and goes back
// to Plasma Setup. Purple: Back, to Plasma Setup, and right (red): Exit, to
// the home screen, both leave the value as it was.
//
// Z Axis: Enabled (a powered Z: homing does X, Y and Z, Z is shown on the
// Homing screen, pause parks Z) or Disabled (homing does X and Y only). It
// is the global z_home_enable setting (Settings.h); it used to be the
// "Z Home" label on the Homing screen.
//
// Z Jog: Enabled / Disabled, whether the Jog screen shows (and can jog) Z
// (z_jog_enable, Settings.h).
//
// THC: Enabled / Disabled, whether a torch height controller is fitted
// (thc_enable, Settings.h). Disabled greys out the THC icon on the main
// menu. Its screen works like Z Axis: centre Next, right Select. Like Z Jog,
// it is off, and greyed on the list, while Z Axis is disabled.
//
// Frame Speed: the feed Framing traces at (frame_speed_mm_min,
// PlasmaSettings.h): "File" (the file's highest cutting feed) or a fixed
// speed, 50 mm/min (2 in/min) a click; File sits below the lowest speed.

#include "Scene.h"
#include "PlasmaSettings.h"
#include "GcodeState.h"  // pierce_height_mm
#include "Settings.h"    // z_home_enable, z_jog_enable, thc_enable
#include <string>
#include <cstdio>
#include <cmath>

extern Scene menuScene;

namespace {
    enum Item { PierceHeight, TorchDelay, TorchMode, CutHeight, ZAxis, ZJog, FrameSpeed, THC, NUM_ITEMS };

    // Z Axis / Z Jog / THC choices, in list order
    const char* const Z_CHOICES[] = { "Enabled", "Disabled" };
    constexpr int     NUM_Z_CHOICES = 2;

    // Hand-wheel ranges, in hundredths (one click = 0.01), wrapping round
    constexpr int PIERCE_MIN = 300;   // 3.00 mm
    constexpr int PIERCE_MAX = 1000;  // 10.00 mm
    constexpr int DELAY_MIN  = 10;    // 0.10 s
    constexpr int DELAY_MAX  = 50;    // 0.50 s
    constexpr int CUT_MIN    = 1;     // 0.01 mm
    constexpr int CUT_MAX    = 500;   // 5.00 mm

    // value + delta hundredths, wrapped into min..max (both in hundredths)
    float step_wrapped(float value, int delta, int min, int max) {
        const int span = max - min + 1;
        int       h    = (int)lroundf(value * 100.0f) - min + delta;
        h              = ((h % span) + span) % span;
        return (min + h) / 100.0f;
    }

    // A length setting's hand-wheel step, in the pendant's units (Status
    // screen mm/in): 0.01 mm, or 0.001 in. The range min_h..max_h is given in
    // mm hundredths; in inches its ends are rounded to the nearest 0.001 in
    // (at least 0.001). Wraps past either end. Returns mm: lengths are
    // always stored in mm.
    float step_length(float mm, int delta, int min_h, int max_h) {
        if (!inInches) {
            return step_wrapped(mm, delta, min_h, max_h);
        }
        int lo   = (int)lroundf(min_h / 100.0f / 25.4f * 1000.0f);
        int hi   = (int)lroundf(max_h / 100.0f / 25.4f * 1000.0f);
        lo       = lo < 1 ? 1 : lo;
        int span = hi - lo + 1;
        int t    = (int)lroundf(mm / 25.4f * 1000.0f) - lo + delta;  // thousandths
        t        = ((t % span) + span) % span;
        return (lo + t) / 1000.0f * 25.4f;
    }

    // Hint line for a length setting's range, in the pendant's units
    std::string length_range(int min_h, int max_h) {
        char buf[40];
        if (inInches) {
            int lo = (int)lroundf(min_h / 100.0f / 25.4f * 1000.0f);
            int hi = (int)lroundf(max_h / 100.0f / 25.4f * 1000.0f);
            lo     = lo < 1 ? 1 : lo;
            snprintf(buf, sizeof(buf), "%.3f\" to %.3f\"", lo / 1000.0f, hi / 1000.0f);
        } else {
            snprintf(buf, sizeof(buf), "%gmm to %gmm", min_h / 100.0f, max_h / 100.0f);
        }
        return buf;
    }

    // Frame speed in the pendant's units: 50 mm/min steps (250 to 2500, then
    // FRAME_SPEED_MAX_MM, 2540 = 100 in/min, as the top step), or 2 in/min
    // steps (10 to 100); position 0 is "File" (stored as 0)
    struct SpeedScale {
        int lo, hi, step;  // in mm/min or in/min
    };
    SpeedScale speed_scale() { return inInches ? SpeedScale { 10, 100, 2 } : SpeedScale { FRAME_SPEED_MIN_MM, 2500, 50 }; }
    int speed_positions() {
        SpeedScale sc = speed_scale();
        return (sc.hi - sc.lo) / sc.step + 2 + (inInches ? 0 : 1);  // + File (+ 2540 in mm)
    }
    int speed_position(int mm_min) {
        if (mm_min <= 0) {
            return 0;
        }
        if (!inInches && mm_min > speed_scale().hi) {
            return speed_positions() - 1;  // the top step, 2540
        }
        SpeedScale sc = speed_scale();
        float      u  = inInches ? mm_min / 25.4f : (float)mm_min;
        int        k  = (int)lroundf((u - sc.lo) / sc.step);
        int        n  = (sc.hi - sc.lo) / sc.step;
        return 1 + (k < 0 ? 0 : k > n ? n : k);
    }
    int speed_at(int pos) {  // mm/min, 0 = File
        if (pos <= 0) {
            return 0;
        }
        if (!inInches && pos == speed_positions() - 1) {
            return FRAME_SPEED_MAX_MM;  // the top step, 2540
        }
        SpeedScale sc = speed_scale();
        int        u  = sc.lo + (pos - 1) * sc.step;
        return inInches ? (int)lroundf(u * 25.4f) : u;
    }
    std::string speed_text(int mm_min) {
        if (mm_min <= 0) {
            return "File";
        }
        char buf[24];
        if (inInches) {
            snprintf(buf, sizeof(buf), "%din/min", (int)lroundf(mm_min / 25.4f));
        } else {
            snprintf(buf, sizeof(buf), "%dmm/min", mm_min);
        }
        return buf;
    }

    // Lengths in the pendant's units: mm to 0.01, inches rounded to 0.001
    std::string length(float mm) {
        char buf[24];
        if (inInches) {
            snprintf(buf, sizeof(buf), "%.3f\"", mm / 25.4f);
        } else {
            snprintf(buf, sizeof(buf), "%.2fmm", mm);
        }
        return buf;
    }

    const char* item_name(int i) {
        switch (i) {
            case PierceHeight:
                return "Pierce Height";
            case TorchDelay:
                return "Torch Delay";
            case TorchMode:
                return "Torch Mode";
            case CutHeight:
                return "Cut Height";
            case ZAxis:
                return "Z Axis";
            case ZJog:
                return "Z Jog";
            case FrameSpeed:
                return "Frame Speed";
            case THC:
                return "THC";
        }
        return "";
    }

    std::string item_value(int i) {
        char buf[24];
        switch (i) {
            case PierceHeight:
                return length(pierce_height_mm);
            case TorchDelay:
                snprintf(buf, sizeof(buf), "%.2fs", torch_delay_s);
                return buf;
            case TorchMode:
                return torch_spindle_label(torch_spindle);
            case CutHeight:
                return length(cut_height_mm);
            case ZAxis:
                return Z_CHOICES[z_home_enable ? 0 : 1];
            case ZJog:
                return Z_CHOICES[z_jog_enable ? 0 : 1];
            case FrameSpeed:
                return speed_text(frame_speed_mm_min);
            case THC:
                return Z_CHOICES[thc_enable ? 0 : 1];
        }
        return "";
    }
}

// ── One setting's screen ────────────────────────────────────────────────────

class PlasmaValueScene : public Scene {
    int   _item;
    int   _mode = 0;  // Torch Mode / Z Axis: highlighted line in the list
    float _orig = 0;  // value when the screen opened, put back by Back / Exit

    // The value this screen sets (Torch Mode: as a number)
    float get() const {
        switch (_item) {
            case PierceHeight:
                return pierce_height_mm;
            case TorchDelay:
                return torch_delay_s;
            case TorchMode:
                return (float)(int)torch_spindle;
            case ZAxis:
            case ZJog:
            case THC:
                return 0;  // changed only by Enter / Select
            case FrameSpeed:
                return (float)frame_speed_mm_min;
            default:
                return cut_height_mm;
        }
    }
    void set(float v) {
        switch (_item) {
            case PierceHeight:
                pierce_height_mm = v;
                break;
            case TorchDelay:
                torch_delay_s = v;
                break;
            case TorchMode:
                torch_spindle = (TorchSpindle)(int)v;
                break;
            case ZAxis:
            case ZJog:
            case THC:
                break;  // changed only by Enter / Select
            case FrameSpeed:
                frame_speed_mm_min = (int)v;
                break;
            default:
                cut_height_mm = v;
                break;
        }
    }

    // List screens (Torch Mode, Z Axis, Z Jog, THC): number of lines, the
    // line in use, and each line's text
    bool is_z() const { return _item == ZAxis || _item == ZJog || _item == THC; }
    // Z Axis and THC: centre Next, right Select (green)
    bool next_select() const { return _item == ZAxis || _item == THC; }
    bool is_list() const { return _item == TorchMode || is_z(); }
    int  list_count() const { return is_z() ? NUM_Z_CHOICES : NUM_TORCH_SPINDLES; }
    int  list_in_use() const {
        return _item == ZAxis  ? (z_home_enable ? 0 : 1)
               : _item == ZJog ? (z_jog_enable ? 0 : 1)
               : _item == THC  ? (thc_enable ? 0 : 1)
                               : (int)torch_spindle;
    }
    const char* list_text(int i) const { return is_z() ? Z_CHOICES[i] : torch_spindle_label((TorchSpindle)i); }

    // List: same spacing as the Plasma Setup list
    static constexpr int LIST_TOP   = 74;
    static constexpr int LIST_PITCH = 30;

public:
    PlasmaValueScene(int item) : Scene(item_name(item), 4), _item(item) {}

    void onEntry(void* arg) override {
        _mode = list_in_use();
        _orig = get();
    }

    // Purple: Back, to Plasma Setup without the change
    void onPurpleButtonPress() override {
        set(_orig);
        pop_scene();
    }

    // Centre (green): Enter. Store the value (in use and saved in NVS; item
    // order matches PlasmaSetting), then back to Plasma Setup. Torch Mode:
    // the highlighted type. Z Axis: the highlighted choice (saved in the
    // pendant-wide settings).
    // Z Axis, THC: centre is Next (moves the highlight), right is Select (below).
    void onDialButtonPress() override {
        if (next_select()) {
            _mode = (_mode + 1) % list_count();
            reDisplay();
            return;
        }
        if (_item == ZJog) {
            set_z_jog_enable(_mode == 0);
            pop_scene();
            return;
        }
        if (_item == FrameSpeed) {
            save_plasma_setting(PlasmaSetting::FrameSpeed);
            pop_scene();
            return;
        }
        if (_item == TorchMode) {
            torch_spindle = (TorchSpindle)_mode;
        }
        save_plasma_setting((PlasmaSetting)_item);  // (item order matches PlasmaSetting up to Cut Height)
        pop_scene();
    }

    // Right (red): Exit, to the home screen without the change.
    // Z Axis: right (green) is Select: store the highlighted choice (saved in
    // the pendant-wide settings), then back to Plasma Setup.
    void onGreenButtonPress() override {
        if (_item == ZAxis) {
            set_z_home_enable(_mode == 0);
            pop_scene();
            return;
        }
        if (_item == THC) {
            set_thc_enable(_mode == 0);
            pop_scene();
            return;
        }
        set(_orig);
        activate_at_top_level(&menuScene);
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    // Hand wheel, wrapping past either end:
    //   Pierce Height 0.01 mm steps, 3.00 to 10.00 mm
    //   Torch Delay   0.01 s steps,  0.10 to 0.50 s
    //   Torch Mode    moves the highlight in the list (Enter uses it)
    //   Cut Height    0.01 mm steps, 0.01 to 5.00 mm
    //   Z Axis, Z Jog, THC  moves the highlight: Enabled / Disabled
    void onEncoder(int delta) override {
        switch (_item) {
            case TorchMode:
            case ZAxis:
            case ZJog:
            case THC: {
                int n = list_count();
                _mode = ((_mode + delta) % n + n) % n;
                break;
            }
            case PierceHeight:
                pierce_height_mm = step_length(pierce_height_mm, delta, PIERCE_MIN, PIERCE_MAX);
                break;
            case TorchDelay:
                torch_delay_s = step_wrapped(torch_delay_s, delta, DELAY_MIN, DELAY_MAX);
                break;
            case CutHeight:
                cut_height_mm = step_length(cut_height_mm, delta, CUT_MIN, CUT_MAX);
                break;
            case FrameSpeed: {
                int n              = speed_positions();
                int p              = ((speed_position(frame_speed_mm_min) + delta) % n + n) % n;
                frame_speed_mm_min = speed_at(p);
                break;
            }
            default:
                return;
        }
        reDisplay();
    }

    // Centre Enter green, right Exit red (buttons and legends). Z Axis, THC:
    // centre Next orange, right Select green, as on the Plasma Setup list.
    ButtonLook buttonLook(int i) override {
        if (next_select()) {
            return i == 2 ? ButtonLook::Green : ButtonLook::Normal;
        }
        if (i == 1) {
            return ButtonLook::Green;
        }
        if (i == 2) {
            return ButtonLook::Red;
        }
        return ButtonLook::Normal;
    }

    void reDisplay() override {
        background();
        drawMenuTitle("Plasma Setup");
        centered_text(name(), 36, WHITE, TINY);

        if (is_list()) {
            // One line per choice, a blank line between; the highlight is the
            // knob's, green text marks the choice in use
            for (int i = 0; i < list_count(); i++) {
                int  y   = LIST_TOP + i * LIST_PITCH;
                bool on  = i == _mode;
                bool use = i == list_in_use();
                if (on) {
                    canvas.fillRoundRect(8, y - 12, 224, 24, 6, BLUE);
                }
                text(list_text(i), 16, y, use ? GREEN : on ? WHITE : LIGHTGREY, TINY, middle_left);
                if (use) {
                    text("in use", 224, y, GREEN, TINY, middle_right);
                }
            }
        } else {
            centered_text(item_value(_item).c_str(), 100, WHITE, MEDIUM);
        }
        // Hint, in the pendant's units: knob, step, range, wrap
        const char* length_step = inInches ? "0.001\" a click" : "0.01mm a click";
        const char* step        = _item == PierceHeight || _item == CutHeight ? length_step
                                  : _item == TorchDelay                     ? "0.01s a click"
                                                                            : nullptr;
        if (_item == FrameSpeed) {
            centered_text("Turn the knob to adjust", 132, LIGHTGREY, TINY);
            centered_text(inInches ? "2in/min a click" : "50mm/min a click", 152, LIGHTGREY, TINY);
            centered_text(inInches ? "File, 10 to 100in/min" : "File, 250 to 2540mm/min", 172, LIGHTGREY, TINY);
            centered_text("File: the file's fastest cut", 192, LIGHTGREY, TINY);
        }
        if (step) {
            std::string range = _item == PierceHeight ? length_range(PIERCE_MIN, PIERCE_MAX)
                                : _item == CutHeight  ? length_range(CUT_MIN, CUT_MAX)
                                                      : std::string("0.1s to 0.5s");
            centered_text("Turn the knob to adjust", 132, LIGHTGREY, TINY);
            centered_text(step, 152, LIGHTGREY, TINY);
            centered_text(range.c_str(), 172, LIGHTGREY, TINY);
            centered_text("loops round at each end", 192, LIGHTGREY, TINY);
        }

        if (next_select()) {
            drawButtonLegends("Back", "Select", "Next");
        } else {
            drawButtonLegends("Back", "Exit", "Enter", GREEN, RED);
        }
        drawError();
        refreshDisplay();
    }
};

PlasmaValueScene pierceHeightScene(PierceHeight);
PlasmaValueScene torchDelayScene(TorchDelay);
PlasmaValueScene torchModeScene(TorchMode);
PlasmaValueScene cutHeightScene(CutHeight);
PlasmaValueScene zAxisScene(ZAxis);
PlasmaValueScene zJogScene(ZJog);
PlasmaValueScene frameSpeedScene(FrameSpeed);
PlasmaValueScene thcEnableScene(THC);

static Scene* const value_scenes[NUM_ITEMS] = { &pierceHeightScene, &torchDelayScene, &torchModeScene, &cutHeightScene,
                                                &zAxisScene, &zJogScene, &frameSpeedScene, &thcEnableScene };

// ── The list ────────────────────────────────────────────────────────────────

class PlasmaSetupScene : public Scene {
    static constexpr int TOP     = 71;  // centre of the first visible line
    static constexpr int PITCH   = 19;  // the highlight's height: all eight settings fit
    static constexpr int VISIBLE = 8;   // lines that fit above the buttons

    int _sel   = 0;
    int _first = 0;  // first visible item, when the list is longer than VISIBLE

public:
    PlasmaSetupScene() : Scene("Plasma Setup", 4) {}

    // Back to Plasma starts the list at the top next time; coming back from
    // a setting's screen keeps the highlight where it was
    void onPurpleButtonPress() override {
        _sel   = 0;
        _first = 0;
        pop_scene();
    }

    // Z Jog and THC are greyed, and skipped, while Z Axis is disabled (they are off then)
    static bool usable(int i) { return (i != ZJog && i != THC) || z_home_enable; }

    // The next usable setting from i, steps of dir (+1 / -1), wrapping round
    static int step(int i, int dir) {
        for (int k = 0; k < NUM_ITEMS; ++k) {
            i = ((i + dir) % NUM_ITEMS + NUM_ITEMS) % NUM_ITEMS;
            if (usable(i)) {
                break;
            }
        }
        return i;
    }

    // Centre: Next, wrapping to the top after the last setting
    void onDialButtonPress() override { select(step(_sel, 1)); }

    // Right: Select, the highlighted setting's screen
    void onGreenButtonPress() override {
        if (usable(_sel)) {
            push_scene(value_scenes[_sel]);
        }
    }

    // Hand wheel: up and down the list, wrapping past either end
    void onEncoder(int delta) override {
        int n = _sel;
        for (int k = 0; k < (delta < 0 ? -delta : delta); ++k) {
            n = step(n, delta < 0 ? -1 : 1);
        }
        select(n);
    }

    // Back from Z Axis set to Disabled with Z Jog next highlighted: move off it
    void onEntry(void* arg) override {
        if (!usable(_sel)) {
            _sel = step(_sel, -1);
        }
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    void select(int n) {
        if (n == _sel) {
            return;
        }
        _sel = n;
        if (_sel < _first) {
            _first = _sel;
        }
        if (_sel >= _first + VISIBLE) {
            _first = _sel - VISIBLE + 1;
        }
        reDisplay();
    }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();

        for (int i = _first; i < NUM_ITEMS && i < _first + VISIBLE; i++) {
            int  y  = TOP + (i - _first) * PITCH;
            bool on = i == _sel;
            if (on) {
                canvas.fillRoundRect(8, y - PITCH / 2, 224, PITCH, 6, BLUE);
            }
            bool grey = !usable(i);  // Z Jog, THC without Z Axis
            text(item_name(i), 12, y, grey ? DARKGREY : on ? WHITE : LIGHTGREY, TINY, middle_left);
            std::string v = item_value(i);
            size_t      u = v.find("mm/min");
            if (u != std::string::npos) {
                v.replace(u, 6, "mm/m");  // "Frame Speed  2500mm/min" is too wide for the row
            }
            text(v.c_str(), 228, y, grey ? DARKGREY : WHITE, TINY, middle_right);
        }

        drawButtonLegends("Back", "Select", "Next");
        drawError();
        refreshDisplay();
    }
};

PlasmaSetupScene plasmaSetupScene;
