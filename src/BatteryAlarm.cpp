// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// See BatteryAlarm.h.

#ifdef CYD_BATTERY_ADC
#    include "BatteryAlarm.h"
#    include "Beeper.h"
#    include "Drawing.h"
#    include "Scene.h"
#    include "System.h"

namespace {
    struct Stage {
        int      below;     // battery level, %
        uint32_t every_ms;  // repeated this often
        int      beeps, on_ms, off_ms;
    };
    // Levels as battery_level() gives them: 25 % is 3.60 V and 12 % 3.46 V,
    // where a LiPo cell has little left
    constexpr Stage STAGES[] = {
        { 25, 5 * 60000, 2, 200, 150 },  // low
        { 12, 60000, 4, 120, 80 },       // very low
    };
    constexpr int      N_STAGES = sizeof(STAGES) / sizeof(STAGES[0]);
    constexpr int      BEEP_HZ  = 2700;
    constexpr uint32_t HOLD_MS  = 10000;  // below the level for this long first
    constexpr uint32_t SHOWN_MS = 6000;
    constexpr int      AGAIN    = 5;      // %: back up by this much ends a stage

    int      s_stage = -1;  // of STAGES, -1 = battery fine
    int      s_level = -1;  // %, -1 = none fitted, or charging
    uint32_t s_warned_ms;
    bool     s_shown = false;

    int read_level() {
#    ifdef DEV_ALARM_TEST
        // Pretend, from the start: fine, low (strip at 15 s), very low (at 40 s), fine
        uint32_t t = millis() / 1000;
        return t < 5 ? 100 : t < 30 ? 24 : t < 60 ? 9 : 100;
#    endif
        int mv = battery_millivolts();
        // Outside this: nothing fitted, or the charger's voltage
        return mv < 3000 || mv > 4250 ? -1 : battery_level();
    }
}

// Scenes draw the battery icon only when they redraw: ask for that when it
// should look different. Called once a second; a new look must last 3 s, so
// that a level on the edge of two looks does not redraw all the time.
static void refresh_icon() {
    static int shown = battery_icon(), seen = shown, times = 0;
    int        now = battery_icon();
    times          = now == seen ? times + 1 : 1;
    seen           = now;
    if (now != shown && times >= 3) {
        shown = now;
        request_redisplay();
    }
}

void battery_alarm_poll(bool touched) {
    beep_poll();

    static uint32_t read_ms  = 0;
    static uint32_t above_ms = 0;  // last time the battery was fine for a lower stage
    uint32_t        now      = millis();

    if (s_shown && (touched || s_level < 0 || now - s_warned_ms >= SHOWN_MS)) {
        if (touched || s_level < 0) {
            beep_stop();
        }
        s_shown = false;
        request_redisplay();
    }
    if (now - read_ms < 1000) {
        return;
    }
    read_ms = now;
    refresh_icon();
    s_level = read_level();
    if (s_level < 0) {
        s_stage  = -1;
        above_ms = now;
        return;
    }
    while (s_stage >= 0 && s_level >= STAGES[s_stage].below + AGAIN) {
        s_stage--;
    }

    bool warn = s_stage >= 0 && now - s_warned_ms >= STAGES[s_stage].every_ms;
    int  next = s_stage;  // the lowest stage that the level has reached
    for (int i = s_stage + 1; i < N_STAGES && s_level <= STAGES[i].below; i++) {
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
        beep(s.beeps, BEEP_HZ, s.on_ms, s.off_ms);
        request_redisplay();
    }
}

void battery_alarm_draw() {
    if (!s_shown || s_stage < 0) {
        return;
    }
    bool very = s_stage > 0;
    char buf[32];
    snprintf(buf, sizeof(buf), very ? "Charge now: %d%%" : "Battery low: %d%%", s_level);
    canvas.fillRect(0, 0, display_short_side(), 30, very ? RED : ORANGE);
    centered_text(buf, 16, very ? WHITE : BLACK, SMALL);
}
#endif
