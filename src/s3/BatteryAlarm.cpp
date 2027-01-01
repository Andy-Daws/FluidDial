// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// See BatteryAlarm.h.

#include "BatteryAlarm.h"
#include "HardwareS3.h"
#include "SoundS3.h"
#include "../Drawing.h"
#include "../Scene.h"
#include "../System.h"

namespace {
    struct Stage {
        int      below;     // battery level, %
        uint32_t every_ms;  // repeated this often
        int      beeps, on_ms, off_ms;
    };
    constexpr Stage STAGES[] = {
        { 20, 5 * 60000, 2, 200, 150 },  // low
        { 10, 60000, 4, 120, 80 },       // very low
    };
    constexpr int      BEEP_HZ  = 2700;
    constexpr uint32_t HOLD_MS  = 10000;  // below the level for this long first
    constexpr uint32_t SHOWN_MS = 6000;
    constexpr int      AGAIN    = 5;      // %: back up by this much ends a stage

    int      s_stage = -1;  // of STAGES, -1 = battery fine
    uint32_t s_warned_ms;
    bool     s_shown = false;
}

void s3_battery_alarm_poll(bool touched) {
    s3_sound_poll();

    static uint32_t above_ms = 0;  // last time the battery was fine for a lower stage
    uint32_t        now      = millis();
    int             level    = s3_battery_level();
    bool            usb      = s3_usb_power();

    if (s_shown && (touched || usb || now - s_warned_ms >= SHOWN_MS)) {
        if (touched || usb) {
            s3_sound_stop();
        }
        s_shown = false;
        request_redisplay();
    }
    if (usb || level < 0) {  // also: no battery fitted
        s_stage  = -1;
        above_ms = now;
        return;
    }
    if (s_stage >= 0 && level >= STAGES[s_stage].below + AGAIN) {
        s_stage--;
    }

    bool warn = s_stage >= 0 && now - s_warned_ms >= STAGES[s_stage].every_ms;
    int  next = s_stage;  // the lowest stage that the level has reached
    for (int i = s_stage + 1; i < (int)(sizeof(STAGES) / sizeof(STAGES[0])) && level <= STAGES[i].below; i++) {
        next = i;
    }
    if (next == s_stage) {
        above_ms = now;
    } else if (now - above_ms >= HOLD_MS) {
        s_stage  = next;
        above_ms = now;
        warn     = true;
    }
    if (warn) {
        const Stage& s = STAGES[s_stage];
        s_warned_ms    = now;
        s_shown        = true;
        s3_beep(s.beeps, BEEP_HZ, s.on_ms, s.off_ms);
        request_redisplay();
    }
}

void s3_battery_alarm_draw() {
    if (!s_shown) {
        return;
    }
    bool very = s_stage > 0;
    char buf[32];
    snprintf(buf, sizeof(buf), very ? "Charge now: %d%%" : "Battery low: %d%%", s3_battery_level());
    canvas.fillRect(0, 0, display_short_side(), 30, very ? RED : ORANGE);
    centered_text(buf, 16, very ? WHITE : BLACK, SMALL);
}
