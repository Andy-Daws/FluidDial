// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Running-code display support: see RunCode.h.

#include "RunCode.h"
#include "Toolpath.h"  // built from the same scan
#include <deque>
#include <vector>
#include <cstring>
#include <esp_system.h>
#include <SD.h>
#include "PendantSD.h"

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
    // lower than this; ESP-NOW and the screens keep the rest.
    const uint32_t MIN_FREE_HEAP = 28000;

    // The file's header is read for the pierce height (GcodeState.h)
    const uint32_t HEADER_LINES = 200;

    bool     _has_probe  = false;  // a line with G38.x has been read
    uint32_t _start_free = 0;  // free heap when runcode_begin() ran

    // On the pendant's SD card (PendantSD.h), when one is fitted: the scan
    // keeps its lines and G-code state copies in files instead of RAM, so
    // there is no size limit, and writes a copy of the file's code for
    // Simulate and Backup to read from: one line per G-code line, as
    // gcode_clean() gives it (comments, spaces, blank, '$' and '%' lines
    // left out), LF line ends.
    //   job.nc   the copy
    //   job.lin  one SdLine per code line
    //   job.chk  one SdCheck per RUNCODE_CHECK_LINES raw lines
    struct SdLine {
        uint32_t raw;              // as CodeLine
        uint32_t cum;              // as CodeLine
        uint32_t copy;             // where the line (or the next one, if it has no code) starts in job.nc
        char     text[MAX_TEXT];   // code part, 0-padded (not 0-ended when full)
    };
    struct SdCheck {
        GState   s;     // state at the start of raw line c * RUNCODE_CHECK_LINES
        uint32_t copy;  // where that line (or the next code line) starts in job.nc
    };
    const char* SD_COPY  = PSD_DIR "/job.nc";
    const char* SD_LINES = PSD_DIR "/job.lin";
    const char* SD_CHECK = PSD_DIR "/job.chk";

    bool     _on_sd     = false;  // this scan is kept on the card
    uint32_t _copy_pos  = 0;      // bytes in job.nc (written or buffered)
    int      _sd_count  = 0;      // records in job.lin (written or buffered)
    int      _sd_checks = 0;      // records in job.chk (written or buffered)

    // One file open at a time: each file the card may have open costs
    // ~4 KB of RAM while it is mounted, each open one ~3 KB more
    // (PendantSD.h). During the scan the three outputs are gathered in RAM
    // and appended to their files, one at a time, when a buffer fills (and
    // at the end); afterwards job.lin is kept open for reading, and job.chk
    // takes its place while Backup reads a state copy.
    const size_t         COPY_BUF  = 2048;  // bytes
    const size_t         LINE_BUF  = 32;    // SdLine records
    const size_t         CHECK_BUF = 16;    // SdCheck records
    std::string          _copy_buf;
    std::vector<SdLine>  _line_buf;
    std::vector<SdCheck> _check_buf;

    File        _open_f;
    const char* _open_path = nullptr;  // the file _open_f holds, or nullptr

    // job.lin is read in blocks of CACHE records (the code display reads
    // lines next to each other). The raw / cum of the first record of every
    // block is kept in RAM (8 bytes per CACHE lines), so finding the line
    // at a byte position reads one block.
    static const int CACHE = 32;
    std::vector<SdLine> _cache;  // CACHE records while in use (not static: the menu needs the RAM)
    int              _cache_base = -1;  // first record in _cache, or -1
    struct Sparse {
        uint32_t raw, cum;
    };
    std::vector<Sparse> _sparse;

    void sd_close() {
        _open_f.close();
        _open_path  = nullptr;
        _cache_base = -1;
        std::vector<SdLine>().swap(_cache);
    }
    void sd_free_buffers() {
        std::string().swap(_copy_buf);
        std::vector<SdLine>().swap(_line_buf);
        std::vector<SdCheck>().swap(_check_buf);
    }
    // A write or read on the card failed: nothing kept on it can be trusted
    void sd_fail() {
        sd_close();
        sd_free_buffers();
        std::vector<Sparse>().swap(_sparse);
        psd_failed();
        _on_sd     = false;
        _sd_count  = 0;
        _sd_checks = 0;
        _truncated = true;
    }
    // The file at path, open for reading, as the one open file
    File* sd_reader(const char* path) {
        if (_open_path != path) {
            _open_f.close();
            _open_path = nullptr;
            _open_f    = SD.open(path, FILE_READ);
            if (!_open_f) {
                return nullptr;
            }
            _open_path = path;
        }
        return &_open_f;
    }
    bool sd_append(const char* path, const void* p, size_t n) {
        if (n == 0) {
            return true;
        }
        File f  = SD.open(path, FILE_APPEND);
        bool ok = f && f.write((const uint8_t*)p, n) == n;
        f.close();
        return ok;
    }
    bool sd_truncate(const char* path) {
        File f  = SD.open(path, FILE_WRITE);
        bool ok = (bool)f;
        f.close();
        return ok;
    }
    bool flush_copy() {
        bool ok = sd_append(SD_COPY, _copy_buf.data(), _copy_buf.size());
        _copy_buf.clear();
        return ok;
    }
    bool flush_lines() {
        bool ok = sd_append(SD_LINES, _line_buf.data(), _line_buf.size() * sizeof(SdLine));
        _line_buf.clear();
        return ok;
    }
    bool flush_checks() {
        bool ok = sd_append(SD_CHECK, _check_buf.data(), _check_buf.size() * sizeof(SdCheck));
        _check_buf.clear();
        return ok;
    }
    bool sd_line(int i, SdLine& out) {
        if (!_on_sd || !_ready || i < 0 || i >= _sd_count) {
            return false;
        }
        int base = i - i % CACHE;
        if (base != _cache_base) {
            int   n = _sd_count - base < CACHE ? _sd_count - base : CACHE;
            File* f = sd_reader(SD_LINES);
            _cache.resize(CACHE);
            if (!f || !f->seek((uint32_t)base * sizeof(SdLine)) ||
                f->read((uint8_t*)_cache.data(), n * sizeof(SdLine)) != n * sizeof(SdLine)) {
                _cache_base = -1;
                return false;
            }
            _cache_base = base;
        }
        out = _cache[i - base];
        return true;
    }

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
    uint32_t end_of(const SdLine& l) { return l.cum + (l.raw + 1) * _eol; }
    uint32_t end_of(const Sparse& l) { return l.cum + (l.raw + 1) * _eol; }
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
    _has_probe                     = false;
    _state                         = GState();
    std::vector<GState>().swap(_checks);
    sd_close();
    sd_free_buffers();
    std::vector<Sparse>().swap(_sparse);
    toolpath_clear();
    if (_on_sd) {
        psd_release();  // the card's memory back for the screens
    }
    _on_sd    = false;
    _copy_pos = 0;
    _sd_count = _sd_checks = 0;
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
    toolpath_begin(path);
    _path      = path;
    _file_size = file_size > 0 ? file_size : 0;
    // Shown on Plasma if no line could be kept (after runcode_clear() gave
    // the last file's lines back)
    _start_free = esp_get_free_heap_size();
    header_begin();
    if (psd_mount()) {
        // Empty the three files; the scan appends to them
        _on_sd = sd_truncate(SD_COPY) && sd_truncate(SD_LINES) && sd_truncate(SD_CHECK);
        if (!_on_sd) {
            psd_failed();
        } else {
            _copy_buf.reserve(COPY_BUF + 64);
            _line_buf.reserve(LINE_BUF);
            _check_buf.reserve(CHECK_BUF);
        }
    }
}

void runcode_add_line(const std::string& raw) {
    // Cleaned once, for the card copy, the G-code state and the toolpath
    std::string clean = gcode_clean(raw);
    _cum_all += raw.size();
    if (clean.find("G38") != std::string::npos) {
        _has_probe = true;
    }
    uint32_t n = _raw_count++;
    if (n < HEADER_LINES) {
        header_line(raw);
    }
    uint32_t copy_at = _copy_pos;  // where this line starts in job.nc
    if (_on_sd) {
        if (n % RUNCODE_CHECK_LINES == 0) {
            _check_buf.push_back({ _state, copy_at });
            ++_sd_checks;
            if (_check_buf.size() >= CHECK_BUF && !flush_checks()) {
                sd_fail();
            }
        }
        if (_on_sd && !clean.empty()) {  // (the card may have failed just above)
            _copy_buf += clean;
            _copy_buf += '\n';
            _copy_pos += clean.size() + 1;
            if (_copy_buf.size() >= COPY_BUF && !flush_copy()) {
                sd_fail();
            }
        }
    } else if (n % RUNCODE_CHECK_LINES == 0 && _checks.size() == n / RUNCODE_CHECK_LINES) {
        // (none after the card failed part-way: the copies must start at line 0)
        _checks.push_back(_state);
    }
    GState before = _state;
    gstate_line_clean(_state, clean);
    toolpath_step(before, _state, clean);  // the whole file, even past a truncation
    if (_truncated) {
        return;
    }
    std::string code = code_part(raw);
    if (code.empty()) {
        return;  // blank or comment only: not shown
    }
    if (_on_sd) {
        SdLine l;
        memset(&l, 0, sizeof(l));
        l.raw  = n;
        l.cum  = _cum_all;
        l.copy = copy_at;
        memcpy(l.text, code.data(), code.size() < MAX_TEXT ? code.size() : MAX_TEXT);
        if (_sd_count % CACHE == 0) {
            _sparse.push_back({ n, _cum_all });
        }
        _line_buf.push_back(l);
        ++_sd_count;
        if (_line_buf.size() >= LINE_BUF && !flush_lines()) {
            sd_fail();
        }
        return;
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
    if (_on_sd) {
        // The rest of the buffers onto the card, and their memory back
        bool ok = flush_copy();
        ok      = flush_lines() && ok;
        ok      = flush_checks() && ok;
        sd_free_buffers();
        if (!ok || !sd_reader(SD_LINES)) {
            sd_fail();
        }
    }
    _ready = true;
}

bool               runcode_ready() { return _ready; }
bool               runcode_has_probe() { return _has_probe; }
const std::string& runcode_path() { return _path; }
int                runcode_count() { return _on_sd ? _sd_count : (int)_lines.size(); }
bool               runcode_truncated() { return _truncated; }
int                runcode_lines_read() { return (int)_raw_count; }
int                runcode_percent_read() {
    if (_file_size <= 0) {
        return 0;
    }
    int p = (int)(((uint64_t)_cum_all + _raw_count) * 100 / (uint32_t)_file_size);  // (LF line ends)
    return p > 100 ? 100 : p;
}
int                runcode_file_size() { return _file_size; }
uint32_t           runcode_copy_size(const std::string& path) {
    return (_ready && _on_sd && path == _path) ? _copy_pos : 0;
}
bool runcode_copy_read(uint32_t pos, char* buf, size_t n) {
    File* f = (_ready && _on_sd) ? sd_reader(SD_COPY) : nullptr;
    return f && f->seek(pos) && f->read((uint8_t*)buf, n) == n;
}
uint32_t runcode_copy_start(int i) {
    SdLine l;
    return (_ready && _on_sd && sd_line(i, l)) ? l.copy : 0;
}
int                runcode_start_free() { return (int)_start_free; }
bool               runcode_on_sd() { return _on_sd; }

int runcode_index_at(uint32_t pos) {
    // The last code line that ends at or before pos: FluidNC reports the
    // position just after the line it read last
    if (_on_sd) {
        // The block: the last whose first line ends at or before pos
        int lo = 0, hi = (int)_sparse.size();
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (end_of(_sparse[mid]) <= pos) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo == 0) {
            return -1;  // before the first code line
        }
        int base = (lo - 1) * CACHE;
        int at   = base;
        for (int i = base + 1; i < base + CACHE && i < _sd_count; i++) {
            SdLine l;
            if (!sd_line(i, l) || end_of(l) > pos) {
                break;
            }
            at = i;
        }
        return at;
    }
    int lo = 0, hi = runcode_count();  // first line ending after pos, in [lo, hi]
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (runcode_end_pos(mid) <= pos) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo - 1;  // -1 before the first code line
}

std::string runcode_text(int i) {
    if (_on_sd) {
        SdLine l;
        return sd_line(i, l) ? std::string(l.text, strnlen(l.text, MAX_TEXT)) : std::string();
    }
    if (i < 0 || i >= (int)_lines.size()) {
        return "";
    }
    uint32_t start = _lines[i].text;
    uint32_t end   = (i + 1 < (int)_lines.size()) ? _lines[i + 1].text : (uint32_t)_text.size();
    return std::string(_text.begin() + start, _text.begin() + end);
}

bool runcode_checkpoint(int c, GState& s, uint32_t* copy_pos) {
    if (_on_sd) {
        SdCheck k;
        File*   f = (_ready && c >= 0 && c < _sd_checks) ? sd_reader(SD_CHECK) : nullptr;
        if (!f || !f->seek((uint32_t)c * sizeof(SdCheck)) || f->read((uint8_t*)&k, sizeof(k)) != sizeof(k)) {
            return false;
        }
        s = k.s;
        if (copy_pos) {
            *copy_pos = k.copy;
        }
        return true;
    }
    if (copy_pos) {
        *copy_pos = 0;
    }
    if (c < 0 || c >= (int)_checks.size()) {
        return false;
    }
    s = _checks[c];
    return true;
}
uint32_t runcode_raw(int i) {
    if (_on_sd) {
        SdLine l;
        return sd_line(i, l) ? l.raw : 0;
    }
    return (i >= 0 && i < (int)_lines.size()) ? _lines[i].raw : 0;
}
uint32_t runcode_end_pos(int i) {
    if (_on_sd) {
        SdLine l;
        return sd_line(i, l) ? end_of(l) : 0;
    }
    return (i >= 0 && i < (int)_lines.size()) ? end_of(_lines[i]) : 0;
}
void runcode_keep(bool keep) {
    _keep = keep;
}

bool runcode_matches(const char* path) {
    return _ready && path && *path && strcmp(base_name(path), base_name(_path.c_str())) == 0;
}
