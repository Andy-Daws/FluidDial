// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Running-code display support.
//
// FluidNC does not report which line of an SD file is running; its status
// report only carries how far through the file it has read, as a percentage
// of the file's bytes ("SD:37.52,/sd/part.nc"). So before a job is started
// from the file Preview, the pendant reads the whole file once ($File/ShowSome
// in chunks) and keeps, for every line that holds G-code, its text (comments
// removed) and the byte offset where it ends. Blank lines and lines that are
// only comments are left out. While the job runs, the reported byte position
// picks the line FluidNC read last, and the Plasma scene shows the code
// around it.

#pragma once
#include <string>
#include <cstdint>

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
int                runcode_count();       // code lines held
bool               runcode_truncated();   // file too big: only its start is held
int                runcode_lines_read();  // raw lines added so far (scan progress)
int                runcode_file_size();   // bytes, as given to runcode_begin()
int                runcode_start_free();  // free heap (bytes) when runcode_begin() ran

// Index of the code line containing byte position pos (0-based), or -1
int runcode_index_at(uint32_t pos);
// Text of code line i
std::string runcode_text(int i);

// True if path names the same file as the scan (compared by name after the
// last '/', since FluidNC may report the path in another form)
bool runcode_matches(const char* path);
