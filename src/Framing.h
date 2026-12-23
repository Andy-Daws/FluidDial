// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Hooks into the Framing screen (FramingScene.cpp), which traces the outline
// of the loaded job with the torch off.

#pragma once

// FluidNC answered a line: "ok" (ok true) or "error:N". From show_ok() /
// show_error() in FluidNCModel.cpp.
void framing_ack(bool ok, int error = 0);

// A frame is being traced: other `$` requests (settings queries) wait, as
// their answers would be taken for the frame's.
bool framing_active();

// The pendant sent FluidNC a Reset (the red button): stop sending at once.
void framing_abort();
