// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Beeps on the board's speaker: ES8311 codec on I2S, and an amplifier that is
// switched by the pin expander. Everything is off between sounds.

#pragma once

#include <stdint.h>

// Start a row of beeps and return at once (they play from a task). Does
// nothing if one is playing already. False if the sound chip does not answer.
bool s3_beep(int count, int hz, int on_ms, int off_ms);
void s3_sound_stop();  // now, and everything off; also before power off
void s3_sound_poll();  // from the main loop: switches off after the last beep
bool s3_sound_playing();
extern float s3_sound_drive, s3_sound_level;
