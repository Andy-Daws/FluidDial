// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Running-code display support.
//
// FluidNC does not report which line of an SD file is running; its status
// report only carries how far through the file it has read, as a percentage
// of the file's bytes ("SD:37.52,/sd/part.nc"). So before a job is started
// from the file Preview, the pendant reads the whole file once ($File/ShowSome
// in chunks) and keeps (in RAM, or on the pendant's SD card when one is
// fitted), for every line that holds G-code, its text (comments
// removed) and the byte offset where it ends. Blank lines and lines that are
// only comments are left out. While the job runs, the reported byte position
// picks the line FluidNC read last, and the Plasma scene shows the code
// around it.

#pragma once
#include <string>
#include <cstdint>
#include "GcodeState.h"

// Start a new scan of path (as used for $SD/Run), file_size in bytes.
void runcode_begin(const std::string& path, int file_size);
// Add the next raw line of the file, in order.
void runcode_add_line(const std::string& raw);
// All lines added: work out the line-end size from the file size.
void runcode_finish();
// Drop the scanned file (cancelled, or memory wanted back).
void runcode_clear();
// Called after each status report with whether it showed an SD job. Once
// the job has been seen running and a report shows it no longer is
// (finished or aborted), the lines are dropped to give their memory back.
void runcode_job_status(bool active);

bool               runcode_ready();       // a finished scan is held
const std::string& runcode_path();        // the file it is for
bool               runcode_has_probe();   // a line read so far probes (G38.x)
int                runcode_count();       // code lines held
bool               runcode_truncated();   // file too big: only its start is held
int                runcode_lines_read();  // raw lines added so far (scan progress)
int                runcode_percent_read();  // about how much of the file is read, 0..100
int                runcode_file_size();   // bytes, as given to runcode_begin()
int                runcode_start_free();  // free heap (bytes) when runcode_begin() ran
// The scan is kept on the pendant's SD card (PendantSD.h) instead of RAM:
// no size limit, and a copy of the file's code is at RUNCODE_COPY (one
// gcode_clean() line per G-code line, LF line ends). Preview starts the
// scan as soon as it opens a file when there is a card.
bool               runcode_on_sd();
#define RUNCODE_COPY "/pendant/job.nc"
// The card copy of path, once the scan is finished: its size in bytes, or 0
// if there is none (no card, another file, or still being read)
uint32_t runcode_copy_size(const std::string& path);
// Read n bytes of the copy from byte pos (made the card's one open file)
bool runcode_copy_read(uint32_t pos, char* buf, size_t n);
// Where code line i starts in the copy (0 if there is no copy)
uint32_t runcode_copy_start(int i);

// Index of the code line containing byte position pos (0-based), or -1
int runcode_index_at(uint32_t pos);
// Text of code line i
std::string runcode_text(int i);

// For the Backup screen. The scan also follows the G-code state through the
// whole file (even past a truncation) and keeps a copy every
// RUNCODE_CHECK_LINES raw lines: the state at the start of raw line
// c * RUNCODE_CHECK_LINES.
static const int RUNCODE_CHECK_LINES = 50;
// false if there is none; copy_pos: where that line starts in RUNCODE_COPY
bool     runcode_checkpoint(int c, GState& s, uint32_t* copy_pos = nullptr);
uint32_t runcode_raw(int i);                    // raw (file) line number of code line i
uint32_t runcode_end_pos(int i);                // byte offset where code line i ends
// Keep the lines after the job ends (Backup restarts it from the pendant)
void runcode_keep(bool keep);

// True if path names the same file as the scan (compared by name after the
// last '/', since FluidNC may report the path in another form)
bool runcode_matches(const char* path);
