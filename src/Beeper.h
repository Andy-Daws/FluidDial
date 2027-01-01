// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Beeps on the speaker: on the CYD its SPEAK connector (GPIO26, Beeper.cpp),
// on the S3 pendant its sound chip (s3/SoundS3.cpp).

#pragma once

// Start a row of beeps and return at once. Does nothing if one is playing.
void beep(int count, int hz, int on_ms, int off_ms);
void beep_stop();
void beep_poll();  // from the main loop: turns the tone on and off
