// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "Scene.h"
#include "ConfirmScene.h"

extern Scene menuScene;

class StatusScene : public Scene {
private:
    const char* _entry = nullptr;

    // the fro/sro/rt rotating display state
    typedef enum {
        FRO,
        SRO,
        RT_FEED_SPEED,
    } ovrd_display_t;

    ovrd_display_t overd_display = FRO;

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
    //   orange (dial, centre) = Rst Ovr (reset feed/spindle override) while
    //     running or on hold
    //   green (right) = Enable. The label is always shown; it acts only in
    //     Alarm (unlock; a critical alarm asks to confirm a soft reset first).
    //     Once a status report shows the alarm cleared, it returns to the
    //     main menu.
    // Hold / Resume are on the physical yellow button (dispatch_events() in
    // Scene.cpp).
    // There is no on-screen E-Stop: the physical red button is the stop
    // (Reset) on every screen, see dispatch_events() in Scene.cpp.
    void onDialButtonPress() {
        if (state == Cycle || state == Hold) {
            if (overd_display == FRO)
                fnc_realtime(FeedOvrReset);
            else if (overd_display == SRO)
                fnc_realtime(SpindleOvrReset);
        }
    }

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

    void onTouchClick() {
        if (touchY > 150 && (state == Cycle || state == Hold)) {
            switch (overd_display) {
                case FRO:
                    overd_display = SRO;
                    break;
                case SRO:
                    overd_display = RT_FEED_SPEED;
                    break;
                case RT_FEED_SPEED:
                    overd_display = FRO;
            }
            reDisplay();
        }
        fnc_realtime(StatusReport);  // sometimes you want an extra status
    }

    void onPurpleButtonPress() { pop_scene(); }  // Back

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

    void onEncoder(int delta) {
        if (state == Cycle) {
            switch (overd_display) {
                case FRO:
                    if (delta > 0 && myFro < 200) {
                        fnc_realtime(FeedOvrFinePlus);
                    } else if (delta < 0 && myFro > 10) {
                        fnc_realtime(FeedOvrFineMinus);
                    }
                    break;
                case SRO:
                    if (delta > 0 && mySro < 200) {
                        fnc_realtime(SpindleOvrFinePlus);
                    } else if (delta < 0 && mySro > 10) {
                        fnc_realtime(SpindleOvrFineMinus);
                    }
                    break;
                case RT_FEED_SPEED:
                    overd_display = FRO;
            }

            reDisplay();
        }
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

        int y = 180;
        if (state == Cycle || state == Hold) {
            int width  = 192;
            int height = 10;
            if (myPercent > 0) {
                drawRect(20, y, width, height, 5, LIGHTGREY);
                width = (width * myPercent) / 100;
                if (width > 0) {
                    drawRect(20, y, width, height, 5, GREEN);
                }
            }
            // Feed override
            char legend[50];
            switch (overd_display) {
                case FRO:
                    sprintf(legend, "Feed Rate Ovr:%d%%", myFro);
                    break;
                case SRO:
                    sprintf(legend, "Spindle Ovr:%d%%", mySro);
                    break;
                case RT_FEED_SPEED:
                    sprintf(legend, "Fd:%d Spd:%d", myFeed, mySpeed);
            }
            centered_text(legend, y + 17);
        } else {
            centered_text(mode_string(), y + 17, GREEN, TINY);
        }

        const char* encoder_button_text = "Menu";

        const char* grnLabel    = "Enable";
        const char* yellowLabel = "";

        switch (state) {
            case Cycle:
            case Hold:
                yellowLabel = "Rst Ovr";
                break;
            default:
                break;
        }
        drawButtonLegends("Back", grnLabel, yellowLabel);

        if (round_display) {
            drawWiFiSignalBars(70, 20);
        }
        refreshDisplay();
    }
};
StatusScene statusScene;
