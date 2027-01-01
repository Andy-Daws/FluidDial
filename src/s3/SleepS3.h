// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Power off and on for the S3 pendant: shake to wake, with the red button as
// a backup. See SleepS3.cpp.

#pragma once

#include <stdint.h>

// Call first thing after a start. If it was a wake from power off that turns
// out to be neither a shake nor the red button, goes back to sleep (the
// screen stays dark) and does not return.
void s3_check_wake();

// Power off. wake_after_s > 0: also start again after that many seconds.
// The display and radio must be off already. Never returns.
void s3_power_off(uint32_t wake_after_s);

// True if a shake started the pendant this time
bool s3_woken_by_shake();

// For the Shake to Wake screen (touch does not work in between): call s3_shake_try() all the time between begin
// and end. It reports whether the movement would have woken the pendant at the
// present setting (shake_effort, Settings.h).
enum class ShakeTry { Nothing, Moving, TooGentle, Wakes };
bool     s3_shake_try_begin();  // false: the motion sensor does not answer
ShakeTry s3_shake_try();
float    s3_shake_try_strongest();  // g, in the last movement
float    s3_shake_needed();         // g, at the present setting
void     s3_shake_try_end();

#ifdef DEV_SCREEN_SERIAL
// For testing without touching the board: 1 = the slightest movement (sensor
// noise) wakes the processor, which must then reject it; 2 = the red button
// reads as pressed; 3 = the timed start counts as a shake; 0 = normal. Forgotten after the next full start.
void s3_sleep_test(int mode);
void s3_sleep_report();
extern const char* s3_kept_on;  // what ended the watch for nobody being there
extern uint32_t    s3_kept_on_ms;
// Send the accelerometer readings, "ms x y z" in 1/100 g, for s seconds
void s3_motion_record(int s);
void s3_bus_test(int s);
#endif
