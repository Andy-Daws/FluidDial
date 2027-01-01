// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Low battery warning: beeps and a strip across the top of the screen. See
// BatteryAlarm.cpp.

#pragma once

#if defined(CYD_BATTERY_ADC) || defined(S3_PENDANT)
#    define BATTERY_ALARM
#endif

void battery_alarm_poll(bool touched);  // from the main loop
void battery_alarm_draw();              // on the canvas, over the scene
