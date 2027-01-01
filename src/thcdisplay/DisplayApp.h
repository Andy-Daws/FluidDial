// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// thcdisplay build: a CYD wired to the SmartTHC-ESP32 controller's DISPLAY
// connector, showing only the THC's running and setup screens.

#pragma once

#include "../THC.h"

class Scene;

extern Scene& thcRunSceneRef;    // RunScene.cpp
extern Scene& thcSetupSceneRef;  // THCSetupScene.cpp

int  thc_state_color(ThcState s);
void draw_thc_state();   // the state, large, under the title
bool thc_can_set_up();   // linked, arc off
