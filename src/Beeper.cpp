// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// See Beeper.h. The tone is a sine made by the ESP32's own generator on its
// second DAC, which is GPIO26: it takes no processor time.

#ifndef S3_PENDANT
#include "Beeper.h"
#include <Arduino.h>
#include <driver/dac.h>

static constexpr dac_channel_t SPEAKER = DAC_CHANNEL_2;
static constexpr dac_cw_scale_t LEVEL = DAC_CW_SCALE_1;  // full, chosen by ear: loud and still clean

static int      s_count = 0;  // beeps still to come, with the one playing
static int      s_hz, s_on_ms, s_off_ms;
static bool     s_tone = false;
static uint32_t s_since;  // the tone went on or off

static void tone_on(bool on) {
    if (on) {
        dac_cw_config_t c = {};
        c.en_ch           = SPEAKER;
        c.scale           = LEVEL;
        c.phase           = DAC_CW_PHASE_0;
        c.freq            = s_hz;
        c.offset          = 0;
        dac_cw_generator_config(&c);
        dac_cw_generator_enable();
        dac_output_enable(SPEAKER);
    } else {
        dac_output_disable(SPEAKER);
        dac_cw_generator_disable();
    }
    s_tone  = on;
    s_since = millis();
}

void beep(int count, int hz, int on_ms, int off_ms) {
    if (s_count) {
        return;
    }
    s_count  = count;
    s_hz     = hz;
    s_on_ms  = on_ms;
    s_off_ms = off_ms;
    tone_on(true);
}

void beep_stop() {
    if (s_count) {
        s_count = 0;
        tone_on(false);
    }
}

void beep_poll() {
    if (!s_count) {
        return;
    }
    uint32_t ms = millis() - s_since;
    if (s_tone && ms >= (uint32_t)s_on_ms) {
        tone_on(false);
        s_count--;
    } else if (!s_tone && ms >= (uint32_t)s_off_ms) {
        tone_on(true);
    }
}
#endif
