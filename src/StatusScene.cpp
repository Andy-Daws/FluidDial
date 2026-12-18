// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "Scene.h"
#include "ConfirmScene.h"
#include "Settings.h"  // set_pendant_inches()
#include "e4math.h"

extern Scene menuScene;

class StatusScene : public Scene {
private:
    const char* _entry = nullptr;

    // Set when Enable has sent the unlock; cleared when the alarm clears
    // (then back to the main menu), on an error reply, or on a fresh entry.
    bool _enable_pending = false;

public:
    StatusScene() : Scene("Status") {}

    void onExit() override {}

    void onEntry(void* arg) override {
        // Returned from ConfirmScene after Enable on a critical alarm:
        // soft reset, then unlock.
        if (arg && strcmp((const char*)arg, "Confirmed") == 0) {
            dbg_printf("StatusScene: sending Ctrl-X soft reset\r\n");
            fnc_realtime(Reset);
            schedule_action([]() { send_line("$X"); });
            _enable_pending = true;
        } else {
            _enable_pending = false;
            dbg_printf("StatusScene: onEntry arg=%s\r\n", arg ? (const char*)arg : "null");
        }
    }

    // Button layout:
    //   purple (left) = Back, in every state
    //   orange (centre) = "mm/in": switch the pendant's units between mm
    //     and inches and save them. Pendant only: FluidNC's G20/G21 is
    //     not changed.
    //   green (right) = Enable. The label is always shown; it acts only in
    //     Alarm (unlock; a critical alarm asks to confirm a soft reset first).
    //     Once a status report shows the alarm cleared, it returns to the
    //     main menu.
    // Hold / Resume are on the physical yellow button (dispatch_events() in
    // Scene.cpp).
    // There is no on-screen E-Stop: the physical red button is the stop
    // (Reset) on every screen, see dispatch_events() in Scene.cpp.
    void onStateChange(state_t old_state) {
        // Enable worked: the status report shows the machine out of Alarm.
        // Go back to the main menu.
        if (_enable_pending && old_state == Alarm && state != Alarm) {
            _enable_pending = false;
            activate_at_top_level(&menuScene);
            return;
        }
        if (old_state == Cycle && state == Idle && parent_scene() != &menuScene) {
            pop_scene();
        }
    }

    void onPurpleButtonPress() { pop_scene(); }  // Back

    // Orange "mm/in": toggle the pendant units. The positions shown are
    // converted at once; the next status report refreshes them anyway.
    void onDialButtonPress() override {
        bool to_inches = !inInches;
        for (int axis = 0; axis < 6; axis++) {
            myAxes[axis] = to_inches ? e4_mm_to_inch(myAxes[axis]) : e4_inch_to_mm(myAxes[axis]);
        }
        set_pendant_inches(to_inches);
        reDisplay();
        fnc_realtime(StatusReport);
    }

    // The unlock was refused: stay here and stop waiting for the alarm to clear.
    void onError(const char* errstr) override { _enable_pending = false; }

    void onGreenButtonPress() {
        switch (state) {
            case Alarm:
                // Enable: clear the alarm
                if (alarm_is_critical()) {
                    // Soft reset loses work offsets — ask the user to confirm first.
                    push_scene(&confirmScene, (void*)"Soft Reset?\nOffsets will be lost");
                } else {
                    send_line("$X");  // unlock
                    _enable_pending = true;
                }
                break;
        }
        fnc_realtime(StatusReport);
    }

    void onDROChange() { reDisplay(); }
    void onLimitsChange() { reDisplay(); }

    void reDisplay() {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();

        int active_axes = (n_axes > 0 && n_axes <= 6) ? n_axes : 3;
        int dro_height  = (active_axes <= 3) ? 32 : (active_axes == 4 ? 22 : (active_axes == 5 ? 16 : 14));
        int dro_gap     = (active_axes <= 3) ? 33 : (active_axes == 4 ? 25 : 20);
        int start_y     = 68;
        if (active_axes > 3) {
            static constexpr int list_top    = 64;
            static constexpr int list_bottom = 178;
            int list_height = dro_height + (active_axes - 1) * dro_gap;
            start_y         = list_top + (list_bottom - list_top - list_height) / 2;
        }
        fontnum_t font  = (active_axes <= 4) ? MEDIUM : SMALL;
        DRO dro(16, start_y, 210, dro_height, font, dro_gap);
        for (int i = 0; i < active_axes; ++i) {
            dro.draw(i, -1, true);
        }

        // Job progress bar, shown in every state: grey track, green fill for
        // the percentage FluidNC last reported (empty until it reports one).
        // "0%" is left-justified at the left screen edge and "100%"
        // right-justified at the right edge; the bar fills the space between
        // with the same gap to each label. Bar and labels are 1.5x the old height (labels
        // stretched vertically only). The G-code modes line that used to sit
        // here was removed.
        {
            static constexpr int   y       = 182;   // top of the bar
            static constexpr int   height  = 15;    // was 10
            static constexpr int   margin  = 4;     // screen edge to label
            static constexpr int   gap     = 6;     // label to bar
            static constexpr float label_v = 1.5f;  // label height scale
            extern const GFXfont* font[];           // Text.cpp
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
            int pct   = myPercent < 0 ? 0 : (myPercent > 100 ? 100 : myPercent);
            int width = (bar_width * pct) / 100;
            if (width > 0) {
                drawRect(bar_left, y, width, height, height / 2, GREEN);
            }
        }

        drawButtonLegends("Back", "Enable", "");
        drawCentreChoiceLegend("mm", "in", inInches);  // current units boxed

        if (round_display) {
            drawWiFiSignalBars(70, 20);
        }
        refreshDisplay();
    }
};
StatusScene statusScene;
