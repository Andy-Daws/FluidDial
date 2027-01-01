// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Low battery warning of the S3 pendant: beeps and a strip across the top of
// the screen. See BatteryAlarm.cpp.

#pragma once

void s3_battery_alarm_poll(bool touched);  // from the main loop
void s3_battery_alarm_draw();              // on the canvas, over the scene
