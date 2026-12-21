// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Hooks into the Simulate screen's dry run (SimulateScene.cpp), which
// streams a file to FluidNC line by line with the torch commands removed.

#pragma once

// FluidNC answered a line: "ok" (ok true) or "error:N" (ok false, error N).
// Called from show_ok() / show_error() in FluidNCModel.cpp.
void dryrun_ack(bool ok, int error = 0);

// A dry run is under way (reading or sending): other `$` requests (settings
// queries) wait, as their answers would be taken for the dry run's.
bool dryrun_active();

// The pendant sent FluidNC a Reset (the red button): stop sending at once.
void dryrun_abort();

// The next file passed to the Simulate screen is run for real ("Run": the
// torch commands are sent, and the plasma settings first), not dry. Used by
// Strip Z to run its copy from the pendant's SD card. Either way the
// next entry starts at once, with no Run press on the Simulate screen.
void dryrun_set_live(bool live);
