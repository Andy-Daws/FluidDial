// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#pragma once

#include "Config.h"

#include "Scene.h"
#include "ConfirmScene.h"
#include "e4math.h"
#include "ZSafe.h"  // Z step cap, Z never jogs Dynamic
#include "System.h"  // dbg_printf()
#include "Settings.h"  // z_home_enable

//   Jog tracing — enable with -DJOG_TRACE
//   flow: 0=Blocking(UART) 1=Timed(ESP-NOW horizon) 2=Window(Telnet ok-count)
//   o=<outstanding queue ms, Timed>  w=<un-acked $J lines, Window>
//   J s  send   t=<ms> a=<accum> dt=<ms since last send> f=<feed mm/min>
//               e=<estimated exec ms> o=<...> w=<...> b=<send block ms>
//   J rev        direction reversal -> JogCancel issued
//   J DROP       dynamic click skipped: DYN_QUEUE_CAP_MS of motion queued, or window full
//   J P  send   precise-mode send (b=<send block ms>)
//   J WAIT queue precise: holding because flow control says hold (see o / w)
#ifdef JOG_TRACE
#    define JOG_DBG(...) dbg_printf(__VA_ARGS__)
#else
#    define JOG_DBG(...) ((void)0)
#endif


// Version_2: the Jog Help text and the Jog Mode help/settings screen were
// removed. The green button toggles Dynamic/Precise jog mode directly.

// The Jog scene. HomingScene (HomingScene.cpp) derives from it to reuse the
// axis letters, axis selection and hand-wheel jogging.
class MultiJogScene : public Scene {
protected:
    int          _selected_mask = 1 << 0;
    int          num_axes() { return (n_axes > 0 && n_axes <= 6) ? n_axes : 3; }
    bool         _cancelling    = false;
    // Jog behavior: 1 = Dynamic (paced, handwheel-follow), 0 = Precise (exact
    // clicks x step size). Persists in NVS
    int          _dynamic_mode  = 1;
    // Jog rates: the distance moved per handwheel click, set with the pink
    // "Jog Rate" button. Inches and mm (the pendant's units, chosen on the
    // Status screen: inInches) each have their own round choices, and each
    // choice is saved in NVS so it survives a restart.
    //   Inches, in thousandths of an inch, shown as "1.000" over "in":
    //     Dynamic ("JogStepDyn")    1000 ... 5000 = 1" ... 5", in 1" steps
    //     Precise ("JogRatePrec")   1, 10, 100, 1000 = 0.001" ... 1"
    //   mm, in hundredths of a mm, shown as "25.00" over "mm":
    //     Dynamic ("JogStepDynMM")  2500 ... 12500 = 25 ... 125 mm, in 25 mm steps
    //     Precise ("JogStepPrecMM") 1, 10, 100, 1000 = 0.01 ... 10 mm
    // Dynamic: each click moves its full step; the feed follows how fast the
    // wheel turns (service_mpg()). Precise: a fixed feed.
    // Z always moves by the Precise step, at most 0.1" / 2.54 mm (ZSafe.h).
    int _jog_rate_dynamic    = 1000;  // 1"
    int _jog_rate_precise    = 10;    // 0.01"
    int _jog_rate_dynamic_mm = 2500;  // 25 mm
    int _jog_rate_precise_mm = 10;    // 0.1 mm
    static const int JOG_STEP_DYN_MIN    = 1000;   // 1"
    static const int JOG_STEP_DYN_MAX    = 5000;   // 5"
    static const int JOG_STEP_DYN_INC    = 1000;   // 1"
    static const int JOG_STEP_DYN_MIN_MM = 2500;   // 25 mm
    static const int JOG_STEP_DYN_MAX_MM = 12500;  // 125 mm
    static const int JOG_STEP_DYN_INC_MM = 2500;   // 25 mm
    static bool valid_dyn_step(int v, bool inches) {
        int lo = inches ? JOG_STEP_DYN_MIN : JOG_STEP_DYN_MIN_MM;
        int hi = inches ? JOG_STEP_DYN_MAX : JOG_STEP_DYN_MAX_MM;
        int in = inches ? JOG_STEP_DYN_INC : JOG_STEP_DYN_INC_MM;
        return v >= lo && v <= hi && v % in == 0;
    }
    // Precise choices: the same numbers for both units (thousandths of an
    // inch, or hundredths of a mm)
    static bool valid_prec_step(int v) { return v == 1 || v == 10 || v == 100 || v == 1000; }
    // The saved rate for the current mode in the current units
    int& current_rate() {
        if (_dynamic_mode) {
            return inInches ? _jog_rate_dynamic : _jog_rate_dynamic_mm;
        }
        return inInches ? _jog_rate_precise : _jog_rate_precise_mm;
    }
    const char* current_rate_key() {
        if (_dynamic_mode) {
            return inInches ? "JogStepDyn" : "JogStepDynMM";
        }
        return inInches ? "JogRatePrec" : "JogStepPrecMM";
    }
    // Dynamic feed limits. The feed matches the wheel speed, but is never
    // so slow that one step takes longer than DYN_STEP_MAX_MS, nor below
    // JOG_RATE_MIN; and never above JOG_FEED_DYN_MAX (FluidNC also limits
    // each axis to its own max rate).
    static const int      JOG_RATE_MIN     = 1000;   // mm/min
    static const int      JOG_FEED_DYN_MAX = 25400;  // mm/min (1000 in/min)
    static const uint32_t DYN_STEP_MAX_MS  = 500;
    // Dynamic: clicks that arrive while this much motion is already queued
    // are skipped, so the machine stops soon after the wheel stops
    static const uint32_t DYN_QUEUE_CAP_MS = 1000;
    static const int JOG_FEED_PRECISE = 10000;  // feed for Precise moves, mm/min

    // Jog Rate editing: the pink button starts a 10 s window in which the
    // handwheel cycles through the choices for the current mode instead of
    // jogging. When the window ends, the shown choice is stored.
    static const uint32_t RATE_EDIT_MS = 10000;
    bool                  _rate_edit       = false;
    uint32_t              _rate_edit_end   = 0;

    // "Zeroed" shown for ZEROED_MS in place of the "Zero All" legend after
    // the Zero All (orange) button is pressed
    static const uint32_t ZEROED_MS     = 1000;
    bool                  _zeroed_shown = false;
    uint32_t              _zeroed_until = 0;

    // "Jog Done" shown for JOG_DONE_MS in place of the Dynamic / Precise
    // label once FluidNC has confirmed a hand-wheel jog is complete: it
    // reports Idle at least JOG_DONE_QUIET_MS after the last jog command was
    // sent (so status-report lag and the Idle/Jog flips between hand-wheel
    // steps do not count), with no jog cancel still waiting for confirmation.
    static const uint32_t JOG_DONE_MS       = 1000;
    static const uint32_t JOG_DONE_QUIET_MS = 300;
    bool                  _jog_session      = false;  // jog sent, not yet confirmed done
    uint32_t              _jog_sent_ms      = 0;      // when the last jog command was sent
    bool                  _jog_done_shown   = false;
    uint32_t              _jog_done_until   = 0;

    // Scenes that have no Dynamic / Precise label (Homing) skip "Jog Done"
    virtual bool shows_jog_done() { return true; }
    int                   _rate_edit_value = 0;  // choice being shown while editing

    // A jog rate in mm/min as a feed in the machine's current units
    e4_t jog_feed(int rate_mm_per_min) {
        return e4_from_int(inInches ? (int)(rate_mm_per_min / 25.4f + 0.5f) : rate_mm_per_min);
    }

    // Precise step per handwheel click in the machine's units, as e4
    // (fixed point x10000): 0.001" = 10, or 0.0254 mm = 254.
    e4_t precise_step() { return inInches ? (e4_t)_jog_rate_precise * 10 : (e4_t)_jog_rate_precise_mm * 100; }

    // Dynamic step per handwheel click in the pendant's units, as e4:
    // 1" = 10000, or 25 mm = 250000
    e4_t dynamic_step() { return inInches ? (e4_t)_jog_rate_dynamic * 10 : (e4_t)_jog_rate_dynamic_mm * 100; }

    // MPG jog rate-limiting: accumulate encoder ticks and send at most one
    // jog command per MPG_INTERVAL_MS to avoid flooding FluidNC's planner queue.
    static const uint32_t MPG_INTERVAL_MS = 30;   // min spacing between jog commands
    static const uint32_t QUEUE_CAP_MS    = 180;  // max motion kept buffered ahead (Timed)

    static const int      JOG_WINDOW = 8;

    static const uint32_t CANCEL_RESEND_MS = 80;
    static const uint32_t CANCEL_MIN_MS    = 250;
    static const uint32_t CANCEL_MAX_MS    = 1500;
    int      _mpg_accum        = 0;
    uint32_t _last_mpg_ms      = 0;
    uint32_t _last_mpg_tick_ms = 0;
    int8_t   _jog_dir          = 0;   // -1/0/+1: direction of the live dial jog
    uint32_t _jog_drain_ms     = 0;   // estimated millis() when the buffer empties
    bool     _mpg_jogging      = false;
    bool     _cancel_pending   = false;
    uint32_t _cancel_req_ms    = 0;
    uint32_t _last_cancel_ms   = 0;

    uint32_t jog_outstanding_ms(uint32_t now) const {
        int32_t remaining = (int32_t)(_jog_drain_ms - now);
        return remaining > 0 ? (uint32_t)remaining : 0;
    }

    bool jog_send_blocked(uint32_t now) {
        switch (jog_flow_control()) {
            case JogFlowControl::Window:
                return jog_window_outstanding() >= JOG_WINDOW;
            case JogFlowControl::Timed:
                return jog_outstanding_ms(now) >= QUEUE_CAP_MS;
            default:
                return false;
        }
    }

    void reset_jog_runtime() {
        _mpg_jogging      = false;
        _mpg_accum        = 0;
        _last_mpg_ms      = 0;
        _last_mpg_tick_ms = 0;
        _jog_dir          = 0;
        _jog_drain_ms     = 0;
        _cancel_pending   = false;
        _cancelling       = false;
    }

public:
    MultiJogScene(const char* name = "Jog") : Scene(name, 4) {}

    e4_t distance(int axis) {
        if (axis == Z_AXIS) {
            // Z: always the Precise step, at most 0.1" (ZSafe.h)
            return z_safe_step(precise_step(), inInches);
        }
        if (!_dynamic_mode) {
            return precise_step();  // set with the Jog Rate button
        }
        return dynamic_step();
    }
    bool selected(int axis) { return _selected_mask & (1 << axis); }
    bool only(int axis) { return _selected_mask == (1 << axis); }

    int  next(int axis) { return (axis < num_axes() - 1) ? axis + 1 : 0; }
    void select(int axis) { _selected_mask |= 1 << axis; }
    void unselect(int axis) { _selected_mask &= ~(1 << axis); }

    // Axis letters (X Y Z ...) on one horizontal line where the Y position row
    // used to be, each centred in an equal-width column across the screen.
    // The position values that used to follow each letter are no longer shown.
    // Row centre. At 2.5x scale the letters span about y 65-127, below the
    // status / "ESP-NOW Not Paired" box (y 24-60) and above the pink Jog Rate
    // button (y 149-209).
    static constexpr int   AXIS_ROW_Y      = 106;
    static constexpr int   AXIS_ROW_HALF_H = 35;    // touch band half-height (letters are ~62px tall)
    static constexpr float AXIS_TEXT_SCALE = 2.5f;
    // Letters while jogging is not possible: darker than DARKGREY (the
    // unselected-axis colour), RGB565 of about (64, 64, 64)
    static constexpr int AXIS_DISABLED_GREY = 0x4208;  // 150% larger than the old MEDIUM letters (2x, then +25%)

    int axis_column_w() { return display_short_side() / num_axes(); }

    // Axes shown in the letter row: the first shown_axes() axes. The Jog
    // screen hides Z when Z Jog is disabled (Plasma Setup > Z Jog); the
    // Homing screen when Z Axis is disabled (HomingScene.cpp). The column
    // width stays the same (spacing for all axes) and the shown letters are
    // centred.
    virtual bool show_z() { return z_jog_enable; }
    int shown_axes() {
        int n = num_axes();
        return (show_z() || n < 2) ? n : 2;
    }
    // A hidden axis must not stay selected (the hand wheel would jog it).
    // If nothing shown is left selected, select X.
    void drop_hidden_axes() {
        _selected_mask &= (1 << shown_axes()) - 1;
        if (_selected_mask == 0) {
            _selected_mask = 1 << 0;
        }
    }
    int         axis_row_left() { return (display_short_side() - shown_axes() * axis_column_w()) / 2; }
    int         axis_center_x(int axis) { return axis_row_left() + axis_column_w() * axis + axis_column_w() / 2; }
    // Shown axis under a touch at x, or -1
    int axis_at(int x) {
        int dx = x - axis_row_left();
        if (dx < 0) {
            return -1;
        }
        int axis = dx / axis_column_w();
        return axis < shown_axes() ? axis : -1;
    }

    // Pink on-screen "Jog Rate" button (data/pink_button.png, 60x60) above
    // the orange (centre) button: centred horizontally, half way between the
    // Y letter's original row (y=117) and the button legend line (y=228).
    // Fixed position: it did not move when the axis letters were raised.
    static constexpr int PINK_BTN_X      = 120;
    static constexpr int PINK_BTN_Y      = (117 + 228) / 2 + 7;  // 179: moved down 7px
    static constexpr int PINK_BTN_RADIUS = 30;
    void drawPinkButton() {
        // Drawn from its .raw copy (tools/png2raw.py), no copy kept in RAM.
        // Black is transparent, so the corners show the background.
        // drawPngFile() takes the centre as an offset from the canvas
        // centre, +Y up.
        drawPngFile("pink_button.png", PINK_BTN_X - canvas.width() / 2, canvas.height() / 2 - PINK_BTN_Y);
        // "Jog Rate" legend, styled like the button legends (TINY, in the
        // button's colour), centred in the space left of the button.
        int label_x = (PINK_BTN_X - PINK_BTN_RADIUS) / 2;
        text("Jog Rate", label_x, PINK_BTN_Y, PINK, TINY, middle_center);
        // Jog rate value for the current mode, centred in the space right of
        // the button: the step per click in the pendant's units, for Dynamic
        // and Precise. Shown in yellow while it is being changed.
        int  rate    = _rate_edit ? _rate_edit_value : current_rate();
        int  right_l = PINK_BTN_X + PINK_BTN_RADIUS;
        char rate_str[12];
        // Two lines, number over "in" or "mm", the pair centred vertically
        // on the "Jog Rate" label (PINK_BTN_Y)
        const char* units;
        if (inInches) {
            snprintf(rate_str, sizeof(rate_str), "%d.%03d", rate / 1000, rate % 1000);
            units = "in";
        } else {
            snprintf(rate_str, sizeof(rate_str), "%d.%02d", rate / 100, rate % 100);
            units = "mm";
        }
        static constexpr int half_pitch = 9;  // line centres 18 px apart
        int                  rate_x     = right_l + (display_short_side() - right_l) / 2;
        int                  rate_color = _rate_edit ? YELLOW : PINK;
        text(rate_str, rate_x, PINK_BTN_Y - half_pitch, rate_color, TINY, middle_center);
        text(units, rate_x, PINK_BTN_Y + half_pitch, rate_color, TINY, middle_center);
    }
    // A derived scene that does not draw the pink Jog Rate button returns false
    virtual bool has_jog_rate_button() { return true; }
    bool pinkButtonTouched() {
        int dx = touchX - PINK_BTN_X;
        int dy = touchY - PINK_BTN_Y;
        return dx * dx + dy * dy <= PINK_BTN_RADIUS * PINK_BTN_RADIUS;
    }
    // Pink "Jog Rate" button: start the 10 s edit window. Pressed again
    // while editing, it accepts the shown rate at once (as the timer would).
    void onPinkButtonPress() {
        if (_rate_edit) {
            rate_edit_finish();
            reDisplay();
            return;
        }
        cancel_jog();  // the handwheel stops jogging while the rate is edited
        _mpg_accum       = 0;
        _rate_edit_value = current_rate();
        _rate_edit       = true;
        _rate_edit_end   = millis() + RATE_EDIT_MS;
        reDisplay();
    }
    // One handwheel click while editing: next/previous choice, wrapping round
    void rate_edit_step(int delta) {
        if (_dynamic_mode) {
            const int lo  = inInches ? JOG_STEP_DYN_MIN : JOG_STEP_DYN_MIN_MM;
            const int hi  = inInches ? JOG_STEP_DYN_MAX : JOG_STEP_DYN_MAX_MM;
            const int inc = inInches ? JOG_STEP_DYN_INC : JOG_STEP_DYN_INC_MM;
            const int n   = (hi - lo) / inc + 1;  // 5 choices
            int       i   = valid_dyn_step(_rate_edit_value, inInches) ? (_rate_edit_value - lo) / inc : 0;
            i                = ((i + delta) % n + n) % n;
            _rate_edit_value = lo + i * inc;
        } else {
            static const int choices[] = { 1, 10, 100, 1000 };  // thousandths of an inch, or hundredths of a mm
            const int        n         = 4;
            int              i         = 0;
            while (i < n && choices[i] != _rate_edit_value) {
                i++;
            }
            if (i == n) {
                i = 0;
            }
            i                = ((i + delta) % n + n) % n;
            _rate_edit_value = choices[i];
        }
    }
    // Store the shown choice and end editing
    void rate_edit_finish() {
        // Saved in NVS so the rates survive a restart
        current_rate() = _rate_edit_value;
        setPref(current_rate_key(), _rate_edit_value);
        _rate_edit = false;
    }

    void drawAxisLetters() {
        extern const GFXfont* font[];  // Text.cpp
        canvas.setFont(font[MEDIUM]);
        canvas.setTextSize(AXIS_TEXT_SCALE);
        canvas.setTextDatum(middle_center);
        // When jogging is not possible (Run, Hold, Homing, ... : see
        // can_jog()) every letter is drawn dim grey and taps on them are
        // ignored. Alarm shows a message instead (reDisplay()).
        bool enabled = can_jog();
        for (int axis = 0; axis < shown_axes(); axis++) {
            canvas.setTextColor(!enabled ? AXIS_DISABLED_GREY : selected(axis) ? GREEN : DARKGREY);
            canvas.drawString(axisNumToCStr(axis), axis_center_x(axis), AXIS_ROW_Y);
        }
        canvas.setTextSize(1);  // other drawing assumes unscaled text
        drawFocusRing();
    }

    // ── Hand-wheel ring (Scene.cpp) ─────────────────────────────────────────
    // Push the hand-wheel button: the ring goes round X, Y, (Z,) Jog Rate,
    // then the three buttons. A second push picks the ringed one: an axis
    // letter selects that axis only (as a tap); Jog Rate starts or ends a
    // rate change (as a tap). Scenes without the Jog Rate button ring the
    // axes only. While a rate is being changed, a push stores it.
    static constexpr int FOCUS_RING_R = 34;  // round an axis letter

    int focusTargets() override { return shown_axes() + (has_jog_rate_button() ? 1 : 0); }
    bool focusTargetUsable(int k) override {
        if (k < shown_axes()) {
            return can_jog() && state != Alarm && !_cancelling;
        }
        return true;  // Jog Rate
    }
    void onFocusTargetPress(int k) override {
        if (k < shown_axes()) {
            if (can_jog() && state != Jog && !_cancelling) {
                _selected_mask = 1 << k;
                reDisplay();
            }
            return;
        }
        if (state != Jog && !_cancelling) {
            onPinkButtonPress();
        }
    }
    bool onRotaryButtonCapture() override {
        if (_rate_edit) {
            onPinkButtonPress();  // store the shown rate
            return true;
        }
        return false;
    }
    void drawFocusRing() {
        int k = scene_focus();
        if (k < 0 || state == Alarm) {
            return;
        }
        if (k < shown_axes()) {
            int x = axis_center_x(k);
            canvas.drawCircle(x, AXIS_ROW_Y, FOCUS_RING_R, WHITE);
            canvas.drawCircle(x, AXIS_ROW_Y, FOCUS_RING_R - 1, WHITE);
        }
    }

    void reDisplay() {
        background();
        drawMenuTitle("Jog");
        // Idle and Jog draw the same, so hand-wheel jogging (which flips the
        // state between Idle and Jog) does not make the screen flicker
        if (state == Idle || state == Jog) {
            if (_jog_done_shown) {
                centered_text("Jog Done", 36, GREEN, TINY);
            } else {
                centered_text(_dynamic_mode ? "Dynamic" : "Precise", 36, 65535, TINY);
            }
        } else {
            drawStatus();
        }

        if (state != Jog && _cancelling) {
            _cancelling = false;
        }
        // No "Jog Canceled" message: the screen stays as it is while a jog
        // cancel is in flight (_cancelling still blocks taps meanwhile)
        if (state == Alarm) {
            drawAlarmJogMessage();  // the hand wheel cannot jog in Alarm
        } else {
            drawAxisLetters();
        }
        drawPinkButton();
        if (scene_focus() == shown_axes()) {  // Jog Rate ringed (hand wheel)
            canvas.drawCircle(PINK_BTN_X, PINK_BTN_Y, PINK_BTN_RADIUS + 3, WHITE);
            canvas.drawCircle(PINK_BTN_X, PINK_BTN_Y, PINK_BTN_RADIUS + 2, WHITE);
        }
        // Purple "Back", green "Toggle" (Dynamic/Precise jog mode),
        // orange (centre) "Zero All" (zeros X, Y and Z)
        drawButtonLegends("Back", "Toggle", _zeroed_shown ? "Zeroed" : "Zero All");
        refreshDisplay();
    }
    // Zero X, Y and Z together in the current work coordinate system,
    // whatever axes are selected. Axes beyond Z (if configured) are untouched.
    void zero_all_axes() {
        std::string cmd = "G10L20P0";
        int         n   = num_axes() < 3 ? num_axes() : 3;
        for (int axis = 0; axis < n; axis++) {
            cmd += axisNumToChar(axis);
            cmd += "0";
        }
        send_line(cmd.c_str());
    }
    // Read the jog settings saved in NVS (namespace "Jog"). Called on every
    // entry so settings changed elsewhere are picked up.
    void load_settings() {
        initPrefs();  // opens the namespace once; the handle stays open
        getPref("JogMode", &_dynamic_mode);
        // Jog rates saved by the Jog Rate button; ignore bad values (an
        // older choice that is no longer offered falls back to the default)
        int v = _jog_rate_dynamic;
        getPref("JogStepDyn", &v);
        if (valid_dyn_step(v, true)) {
            _jog_rate_dynamic = v;
        }
        v = _jog_rate_precise;
        getPref("JogRatePrec", &v);
        if (valid_prec_step(v)) {
            _jog_rate_precise = v;
        }
        v = _jog_rate_dynamic_mm;
        getPref("JogStepDynMM", &v);
        if (valid_dyn_step(v, false)) {
            _jog_rate_dynamic_mm = v;
        }
        v = _jog_rate_precise_mm;
        getPref("JogStepPrecMM", &v);
        if (valid_prec_step(v)) {
            _jog_rate_precise_mm = v;
        }
    }
    // Use another jog scene's mode, rates and step sizes (the Homing scene
    // jogs with the settings made on the Jog scene).
    void copy_jog_settings_from(const MultiJogScene& other) {
        _dynamic_mode     = other._dynamic_mode;
        _jog_rate_dynamic    = other._jog_rate_dynamic;
        _jog_rate_precise    = other._jog_rate_precise;
        _jog_rate_dynamic_mm = other._jog_rate_dynamic_mm;
        _jog_rate_precise_mm = other._jog_rate_precise_mm;
    }
    // Ask FluidNC for its G-code modes ($G). The reply sets fncInches
    // (FluidNC's G20 / G21), used by Pause Home. The pendant's own units
    // (inInches: jog distances, rates and their display) are not affected;
    // jog commands carry their own G20/G21. Refreshed on entry because
    // FluidNC's units can change after connecting.
    void refresh_units() {
        if (state != Disconnected) {
            send_line("$G");
        }
    }

    void onEntry(void* arg) override {
        refresh_units();
        load_settings();
        drop_hidden_axes();  // Z Jog may have been disabled on Plasma Setup
        _jog_session    = false;
        _jog_done_shown = false;
    }

    void cancel_jog() {
        bool was_jogging = _mpg_jogging || (state == Jog);
        reset_jog_runtime();
        if (was_jogging) {
            send_jog_cancel();
            _cancel_pending = true;
            _cancelling     = true;
            _cancel_req_ms  = millis();
            _last_cancel_ms = _cancel_req_ms;
        }
    }
    void toggleMode() {
        _rate_edit = false;  // an unfinished Jog Rate edit is dropped
        cancel_jog();  // never leave motion running across a behavior change
        _dynamic_mode = !_dynamic_mode;
        setPref("JogMode", _dynamic_mode);
    }
    // Version_2: tap-to-pick-axis (top/bottom) and tap-to-set-digit
    // (left/right) were removed. Tap an axis letter to select only that axis;
    // touch and hold a letter to add/remove it from a multi-axis selection.
    void onTouchClick() {
        if (state == Jog || _cancelling) {
            return;
        }
        if (has_jog_rate_button() && pinkButtonTouched()) {
            onPinkButtonPress();
            return;
        }
        if (can_jog() && std::abs(touchY - AXIS_ROW_Y) <= AXIS_ROW_HALF_H && touchX >= 0) {
            int axis = axis_at(touchX);
            if (axis < 0) {
                return;
            }
            _selected_mask = 1 << axis;
            reDisplay();
        }
    }
    void onTouchHold() {
        // Select multiple axes: touch and hold an axis letter in the row
        // (not while the letters are greyed out: see can_jog()). Ignored
        // while a jog runs or is being cancelled, like a tap: adding Z would
        // switch a moving Dynamic jog to Precise without stopping it.
        if (state == Jog || _cancelling) {
            return;
        }
        if (can_jog() && std::abs(touchY - AXIS_ROW_Y) <= AXIS_ROW_HALF_H && touchX >= 0) {
            int axis = axis_at(touchX);
            if (axis < 0) {
                return;
            }
            if (selected(axis) && !only(axis)) {
                unselect(axis);
            } else {
                select(axis);
            }
            reDisplay();
            return;
        }
    }

    e4_t mpg_move_distance(int delta) {
        e4_t move = 0;
        for (int axis = 0; axis < num_axes(); ++axis) {
            if (selected(axis)) {
                move = e4_magnitude(move, delta * distance(axis));
            }
        }
        return move;
    }

    void send_mpg_jog(int delta, e4_t feed) {
        std::string cmd("$J=G91");
        cmd += inInches ? "G20" : "G21";
        cmd += "F";
        cmd += e4_to_cstr(feed, 0);
        for (int axis = 0; axis < num_axes(); ++axis) {
            if (selected(axis)) {
                cmd += axisNumToChar(axis);
                // Precise steps need 4 decimals (0.001" = 0.0254 mm); so
                // does Z, which always moves by the Precise step
                cmd += e4_to_cstr(delta * distance(axis), dynamic_jog_active() ? (inInches ? 3 : 2) : 4);
            }
        }
        send_jog_line(cmd.c_str());
        _mpg_jogging = true;
        _jog_session = true;
        _jog_sent_ms = millis();
        if (_jog_done_shown) {
            _jog_done_shown = false;  // a new jog started: back to Dynamic / Precise
            request_redisplay();
        }
    }
    // Button layout (Version_2): purple (left) = Back,
    // green = Toggle jog mode (Dynamic/Precise), orange = Zero All
    // (X, Y and Z).
    // The hold-to-jog Jog-/Jog+ buttons were removed; jog with the hand wheel.
    void onGreenButtonPress() {
        toggleMode();
        reDisplay();
    }
    // Zero All, then "Zeroed" in place of its legend for a second. FluidNC
    // only accepts the G10 in Idle (it rejects G-code in Alarm, and the
    // zero would be wrong mid-move), so the press does nothing otherwise.
    void onDialButtonPress() override {
        if (state != Idle) {
            return;
        }
        zero_all_axes();
        _zeroed_shown = true;
        _zeroed_until = millis() + ZEROED_MS;
        reDisplay();
    }
    // Any jog in progress is cancelled by onExit().
    void onPurpleButtonPress() { pop_scene(); }

    void service_mpg(bool force = false) {
        if (state == Disconnected) {
            reset_jog_runtime();
            return;
        }
        if (_cancel_pending) {
            return;
        }
        if (_mpg_accum == 0) {
            return;
        }
        uint32_t now = millis();
        if (!force && (now - _last_mpg_ms) < MPG_INTERVAL_MS) {
            return;
        }

        int dir = (_mpg_accum > 0) ? 1 : -1;
        JogFlowControl flow = jog_flow_control();

        if (_jog_dir != 0 && dir != _jog_dir) {
            JOG_DBG("J rev t=%u %d->%d\n", (unsigned)now, _jog_dir, dir);
            send_jog_cancel();
            _cancel_pending = true;
            _cancelling     = true;
            _cancel_req_ms  = now;
            _last_cancel_ms = now;
            _jog_dir        = 0;
            _jog_drain_ms = now;
            return;
        }

        _cancel_pending = false;
        _cancelling     = false;

        e4_t move = mpg_move_distance(_mpg_accum);
        if (move == 0) {
            _mpg_accum   = 0;
            _last_mpg_ms = now;
            return;
        }

        // Velocity-matched feed: feed[units/min] = move / dt * 60000ms,
        // at least fast enough to finish one step in DYN_STEP_MAX_MS (and
        // JOG_RATE_MIN), at most JOG_FEED_DYN_MAX
        uint32_t dt       = (_last_mpg_ms == 0) ? MPG_INTERVAL_MS : (now - _last_mpg_ms);
        int64_t  feed64   = (int64_t)move * 60000 / (int64_t)dt;
        int      clicks   = _mpg_accum > 0 ? _mpg_accum : -_mpg_accum;
        e4_t     per_step = move / clicks;
        e4_t     f_max    = jog_feed(JOG_FEED_DYN_MAX);
        int64_t  f_step   = (int64_t)per_step * 60000 / DYN_STEP_MAX_MS;
        e4_t     f_min    = jog_feed(JOG_RATE_MIN);
        if (f_step > f_min) {
            f_min = (f_step > f_max) ? f_max : (e4_t)f_step;
        }
        e4_t     feed   = (feed64 > f_max) ? f_max : (feed64 < f_min ? f_min : (e4_t)feed64);

        // Queued motion is estimated for every flow-control type here (not
        // only Timed), so clicks are skipped once DYN_QUEUE_CAP_MS of motion
        // is waiting: the machine then stops soon after the wheel stops
        uint32_t outstanding = jog_outstanding_ms(now);
        bool     blocked     = outstanding >= DYN_QUEUE_CAP_MS ||
                           (flow == JogFlowControl::Window && jog_window_outstanding() >= JOG_WINDOW);
        if (blocked) {
            JOG_DBG("J DROP t=%u a=%d w=%d o=%u\n", (unsigned)now, _mpg_accum,
                    jog_window_outstanding(), (unsigned)outstanding);
            _mpg_accum   = 0;
            _last_mpg_ms = now;
            return;
        }

        int      acc = _mpg_accum;  // captured for trace
        uint32_t t0  = millis();
        send_mpg_jog(_mpg_accum, feed);
        uint32_t blk = millis() - t0;
        _jog_dir = dir;

        // Track the estimated buffer drain time
        uint32_t exec_ms = (uint32_t)((int64_t)move * 60000 / feed);
        _jog_drain_ms    = now + outstanding + exec_ms;

        JOG_DBG("J s t=%u a=%d dt=%u f=%ld e=%u o=%u w=%d b=%u flow=%d\n",
                (unsigned)now, acc, (unsigned)dt, (long)(feed / 10000),
                (unsigned)exec_ms, (unsigned)outstanding,
                jog_window_outstanding(), (unsigned)blk, (int)flow);

        _mpg_accum   = 0;
        _last_mpg_ms = now;
    }

    // Precise mode: move by exactly (detents x step size). Each finite $J
    // completes on its own, so the final position always equals the dialed-in count
    void precise_flush() {
        if (state == Disconnected) {
            reset_jog_runtime();
            return;
        }
        if (_mpg_accum == 0) {
            return;
        }
        uint32_t now = millis();
        if ((now - _last_mpg_ms) >= MPG_INTERVAL_MS) {
            JogFlowControl flow = jog_flow_control();
            e4_t     move = mpg_move_distance(_mpg_accum);
            e4_t     feed = jog_feed(JOG_FEED_PRECISE);
            uint32_t outstanding =
                flow == JogFlowControl::Timed ? jog_outstanding_ms(now) : 0;
            if (jog_send_blocked(now)) {
                JOG_DBG("J WAIT queue t=%u a=%d w=%d o=%u\n",
                        (unsigned)now, _mpg_accum,
                        jog_window_outstanding(), (unsigned)outstanding);
                return;
            }

            _cancel_pending = false;
            _cancelling     = false;
            int      acc = _mpg_accum;
            uint32_t t0  = millis();
            send_mpg_jog(_mpg_accum, feed);

            uint32_t exec_ms = (uint32_t)((int64_t)move * 60000 / feed);
            if (flow == JogFlowControl::Timed) {
                _jog_drain_ms = now + outstanding + exec_ms;
            }

            JOG_DBG("J P t=%u a=%d e=%u o=%u w=%d b=%u flow=%d\n",
                    (unsigned)now, acc, (unsigned)exec_ms,
                    (unsigned)outstanding, jog_window_outstanding(),
                    (unsigned)(millis() - t0), (int)flow);
            _mpg_accum   = 0;
            _last_mpg_ms = now;
        }
    }

    // Dynamic mode follows the hand wheel's speed (service_mpg()); Precise
    // mode moves exactly clicks x step (precise_flush()). A jog that
    // includes Z is always Precise (ZSafe.h), whatever the mode.
    bool dynamic_jog_active() { return _dynamic_mode && !selected(Z_AXIS); }

    // FluidNC accepts jogs only in Idle (or while already jogging); in Alarm
    // (e.g. Unhomed after a restart with must_home), Run, Hold etc. it rejects
    // every $J with an error. So the hand wheel jogs only then; at other
    // times it is ignored (Jog Rate editing still works).
    bool can_jog() { return state == Idle || state == Jog; }

    // Shown in place of the axis letters while in Alarm
    void drawAlarmJogMessage() {
        centered_text("Home or", AXIS_ROW_Y - 12, YELLOW, SMALL);
        centered_text("Enable first", AXIS_ROW_Y + 14, YELLOW, SMALL);
    }

    // Redraw on a state change, e.g. Alarm -> Idle brings the letters back
    void onStateChange(state_t old_state) override { request_redisplay(); }

    void onEncoder(int delta) {
        if (_rate_edit) {
            rate_edit_step(delta);
            reDisplay();
            return;
        }
        if (!can_jog()) {
            return;
        }
        _mpg_accum += delta;
        _last_mpg_tick_ms = millis();
        if (dynamic_jog_active()) {
            service_mpg();
        } else {
            precise_flush();
        }
    }

    void onPoll() override {
        if (_zeroed_shown && (int32_t)(millis() - _zeroed_until) >= 0) {
            _zeroed_shown = false;  // back to "Zero All"
            reDisplay();
        }
        if (_jog_done_shown && (int32_t)(millis() - _jog_done_until) >= 0) {
            _jog_done_shown = false;  // back to Dynamic / Precise
            reDisplay();
        }
        if (_jog_session && !can_jog()) {
            _jog_session = false;  // Alarm, Disconnected, ...: not a completed jog
        }
        if (_jog_session && state == Idle && !_cancel_pending && _mpg_accum == 0 &&
            (millis() - _jog_sent_ms) >= JOG_DONE_QUIET_MS) {
            _jog_session = false;  // FluidNC is Idle: the jog is complete
            if (shows_jog_done()) {
                _jog_done_shown = true;
                _jog_done_until = millis() + JOG_DONE_MS;
                reDisplay();
            }
        }
        if (_rate_edit && (int32_t)(millis() - _rate_edit_end) >= 0) {
            rate_edit_finish();  // 10 s are up: store the shown choice
            reDisplay();
        }
        if (state == Disconnected) {
            reset_jog_runtime();
            return;
        }
        if (dynamic_jog_active()) {
            // No stop-cancel when the wheel stops: each click finishes its
            // full step. Run-on is limited by DYN_QUEUE_CAP_MS (service_mpg()).
            service_mpg();
        } else {
            precise_flush();
        }
        // Resend the cancel until the controller confirms it has left the Jog state
        if (_cancel_pending) {
            uint32_t now   = millis();
            uint32_t since = now - _cancel_req_ms;
            if ((state != Jog && since >= CANCEL_MIN_MS) || since >= CANCEL_MAX_MS) {
                _cancel_pending = false;
            } else if ((now - _last_cancel_ms) >= CANCEL_RESEND_MS) {
                send_jog_cancel();
                _last_cancel_ms = now;
            }
        }
    }

    // No onDROChange(): positions are no longer shown, so a position change
    // needs no redraw.
    void onLimitsChange() {
        request_redisplay();
    }
    void onAlarm() {
        request_redisplay();
    }
    void onExit() {
        _rate_edit = false;  // an unfinished Jog Rate edit is dropped
        cancel_jog();
    }
};

extern MultiJogScene multiJogScene;
