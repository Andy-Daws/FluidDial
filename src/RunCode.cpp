// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Running-code display support: see RunCode.h.

#include "RunCode.h"
#include <deque>
#include <vector>
#include <cstring>
#include <esp_system.h>

namespace {
    // One kept (code) line. The byte offset where it ends in the file is
    // cum + (raw + 1) * eol: the content bytes of every line up to and
    // including it, plus one line ending per line (eol is 1 for LF, 2 for
    // CRLF, found from the file size once the scan is finished).
    struct CodeLine {
        uint32_t raw;   // 0-based line number in the file
        uint32_t cum;   // content bytes of lines 0..raw
        uint32_t text;  // start of its text in _text
    };

    // deques grow in small chunks, so a large file never needs one big
    // block of memory (or a copy of everything while growing)
    std::deque<CodeLine> _lines;
    std::deque<char>     _text;

    std::string _path;
    int         _file_size = 0;
    uint32_t    _raw_count = 0;  // lines added
    uint32_t    _cum_all   = 0;  // content bytes of all lines added
    uint32_t    _eol       = 1;
    bool        _ready     = false;
    bool        _truncated = false;
    bool        _job_seen  = false;  // a status report has shown the job running
    bool        _keep      = false;  // runcode_keep(): not dropped when the job ends

    GState              _state;   // the file's G-code state after the lines added
    std::vector<GState> _checks;  // state at the start of raw line c * RUNCODE_CHECK_LINES

    const size_t   MAX_TEXT      = 32;      // characters kept per line (more do not fit the screen)
    const size_t   MAX_BYTES     = 64000;   // memory for the whole scan, at most
    // Stop keeping lines when the free heap, measured before each line, is
    // below this. It is measured while the chunk of lines being added (from
    // $File/ShowSome) is still in memory, so the scan cannot take the heap
    // lower than this; Wi-Fi / ESP-NOW and the screens keep the rest.
    const uint32_t MIN_FREE_HEAP = 28000;

    // The file's header is read for the pierce height (GcodeState.h)
    const uint32_t HEADER_LINES = 200;

    uint32_t _start_free = 0;  // free heap when runcode_begin() ran

    // The code part of a line: comments removed ("; to end" and "( ... )"),
    // runs of spaces / tabs made one space, trimmed, at most MAX_TEXT
    // characters. Empty for a blank or comment-only line.
    std::string code_part(const std::string& raw) {
        std::string out;
        int         depth = 0;  // inside ( ... )
        bool        space = false;
        for (char c : raw) {
            if (depth) {
                if (c == ')') {
                    --depth;
                }
                continue;
            }
            if (c == ';') {
                break;
            }
            if (c == '(') {
                ++depth;
                continue;
            }
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                space = !out.empty();
                continue;
            }
            if ((unsigned char)c < ' ') {
                continue;
            }
            if (space) {
                out += ' ';
                space = false;
            }
            out += c;
            if (out.size() >= MAX_TEXT) {
                break;
            }
        }
        return out;
    }

    const char* base_name(const char* p) {
        const char* s = strrchr(p, '/');
        return s ? s + 1 : p;
    }

    uint32_t end_of(const CodeLine& l) { return l.cum + (l.raw + 1) * _eol; }
}

void runcode_clear() {
    std::deque<CodeLine>().swap(_lines);  // give the memory back
    std::deque<char>().swap(_text);
    _path.clear();
    _file_size = 0;
    _raw_count = _cum_all = 0;
    _eol                  = 1;
    _ready = _truncated = _job_seen = false;
    _keep                          = false;
    _state                         = GState();
    std::vector<GState>().swap(_checks);
}

void runcode_job_status(bool active) {
    if (!_ready) {
        return;  // nothing held, or the file is still being read before Run
    }
    if (active) {
        _job_seen = true;
    } else if (_job_seen && !_keep) {
        runcode_clear();  // the job has ended: give the lines' memory back
    }
}

void runcode_begin(const std::string& path, int file_size) {
    runcode_clear();
    _path      = path;
    _file_size = file_size > 0 ? file_size : 0;
    // Shown on Plasma if no line could be kept (after runcode_clear() gave
    // the last file's lines back)
    _start_free = esp_get_free_heap_size();
    header_begin();
}

void runcode_add_line(const std::string& raw) {
    _cum_all += raw.size();
    uint32_t n = _raw_count++;
    if (n < HEADER_LINES) {
        header_line(raw);
    }
    if (n % RUNCODE_CHECK_LINES == 0) {
        _checks.push_back(_state);
    }
    gstate_line(_state, raw);
    if (_truncated) {
        return;
    }
    std::string code = code_part(raw);
    if (code.empty()) {
        return;  // blank or comment only: not shown
    }
    size_t used = _lines.size() * sizeof(CodeLine) + _text.size();
    // A deque grows in 512-byte blocks, so the next line can take up to 512
    // more bytes from the heap than its own size
    if (used + code.size() + sizeof(CodeLine) > MAX_BYTES || esp_get_free_heap_size() < MIN_FREE_HEAP + 512) {
        _truncated = true;
        return;
    }
    _lines.push_back({ n, _cum_all, (uint32_t)_text.size() });
    _text.insert(_text.end(), code.begin(), code.end());
}

void runcode_finish() {
    header_end();  // pierce height from the header, if it gives one
    // Line-ending size: whatever the file size has beyond the line contents
    if (_raw_count && _file_size > (int)_cum_all) {
        _eol = (uint32_t)((_file_size - _cum_all + _raw_count / 2) / _raw_count);
        if (_eol > 2) {
            _eol = 2;
        }
    } else {
        _eol = 0;
    }
    _ready = true;
}

bool               runcode_ready() { return _ready; }
const std::string& runcode_path() { return _path; }
int                runcode_count() { return (int)_lines.size(); }
bool               runcode_truncated() { return _truncated; }
int                runcode_lines_read() { return (int)_raw_count; }
int                runcode_file_size() { return _file_size; }
int                runcode_start_free() { return (int)_start_free; }

int runcode_index_at(uint32_t pos) {
    // The last code line that ends at or before pos: FluidNC reports the
    // position just after the line it read last
    int lo = 0, hi = (int)_lines.size();  // first line ending after pos, in [lo, hi]
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (end_of(_lines[mid]) <= pos) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo - 1;  // -1 before the first code line
}

std::string runcode_text(int i) {
    if (i < 0 || i >= (int)_lines.size()) {
        return "";
    }
    uint32_t start = _lines[i].text;
    uint32_t end   = (i + 1 < (int)_lines.size()) ? _lines[i + 1].text : (uint32_t)_text.size();
    return std::string(_text.begin() + start, _text.begin() + end);
}

bool runcode_checkpoint(int c, GState& s) {
    if (c < 0 || c >= (int)_checks.size()) {
        return false;
    }
    s = _checks[c];
    return true;
}
uint32_t runcode_raw(int i) {
    return (i >= 0 && i < (int)_lines.size()) ? _lines[i].raw : 0;
}
uint32_t runcode_end_pos(int i) {
    return (i >= 0 && i < (int)_lines.size()) ? end_of(_lines[i]) : 0;
}
void runcode_keep(bool keep) {
    _keep = keep;
}

bool runcode_matches(const char* path) {
    return _ready && path && *path && strcmp(base_name(path), base_name(_path.c_str())) == 0;
}
