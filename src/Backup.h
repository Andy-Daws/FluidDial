// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Hooks into the Backup screen (BackupScene.cpp), which steps a paused job
// back and restarts it from the pendant, as the Simulate dry run does.

#pragma once

// FluidNC answered a line: "ok" (ok true) or "error:N". From show_ok() /
// show_error() in FluidNCModel.cpp.
void backup_ack(bool ok, int error = 0);

// Backup is moving the table, reading the file or restarting the job: other
// `$` requests (settings queries) wait, as their answers would be taken for
// Backup's.
bool backup_active();

// The pendant sent FluidNC a Reset (the red button): stop sending at once.
void backup_abort();
