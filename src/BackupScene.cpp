// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Backup: step back through a paused job's G-code and restart it from an
// earlier line. Opened by the orange Backup button on the Plasma screen
// while the job is paused (held, or parked by the yellow button: PlasmaSettings.h).
//
// FluidNC accepts no motion while a job is held ($J only when Idle), and
// $SD/Run always starts at the top of the file. So:
//   1. The first turn of the hand wheel ends the held job with a Reset. A
//      Reset in Hold keeps the position (no alarm) and turns the torch off.
//      Until then Back returns to Plasma with the job still held, and the
//      yellow button resumes it as usual.
//   2. The wheel then steps through the code lines (spun quickly, 5 at a
//      time), and the table follows with jog moves to the start of the
//      chosen line, torch off. With a powered Z (Z Home Enabled on the
//      Homing screen) Z first goes to the pierce height (pierce_height_mm).
//      The first click goes to the start of the line that was cutting.
//   3. The physical yellow button restarts from there: the pendant reads
//      the rest of the file from FluidNC, sends the G-code state at that
//      line (units, plane, coordinate system, distance mode, feed, motion
//      mode), lights the torch and waits 0.25 s if it was on at that line,
//      then streams the lines as the Simulate dry run does.
//
// Where the job stopped: FluidNC reports only how far through the file it
// has read, and it reads ahead of the cut; so the line is found by matching
// the table's position against the lines just before that point.
// The G-code state at a line comes from the file scan done before Run
// (RunCode: a copy every 50 lines), followed from there through the lines,
// read again with $File/ShowSome. The rest of the file must fit in memory
// (about 40 KB of code) to be restarted.

#include "Scene.h"
#include "RunCode.h"
#include "GcodeState.h"
#include "FileParser.h"  // request_file_preview()
#include "Backup.h"
#include "Settings.h"    // z_home_enable
#include "PlasmaSettings.h"  // torch_delay_s, cut_height_mm
#include <deque>
#include <vector>
#include <string>
#include <cmath>
#include <cctype>
#include <esp_system.h>
#include "FluidNCModel.h"  // myAxes, inInches, myJobPercent, send_line()

extern "C" void fnc_putchar(uint8_t ch);
extern Scene    menuScene;

class BackupScene : public Scene {
public:
    enum class Phase {
        Held,       // job held, nothing done yet
        Resetting,  // Reset sent, waiting for Idle
        Reading,    // reading lines to follow their positions
        Ready,      // stepping: the table follows the chosen line
        Loading,    // restart: reading the rest of the file
        Streaming,  // restart: sending lines
        Finishing,  // all sent, waiting for the machine to stop
        Done,
        Stopped,
    };

private:
    static constexpr int      CHUNK        = RUNCODE_CHECK_LINES;  // lines per $File/ShowSome
    static constexpr int      FAST_STEP    = 5;      // lines per click when spun quickly
    static constexpr uint32_t FAST_MS      = 60;     // clicks closer than this are "quickly"
    static constexpr int      XY_FEED      = 2000;   // mm/min, stepping moves
    static constexpr int      Z_FEED       = 600;    // mm/min, to the pierce height
    static constexpr uint32_t MOVE_MS      = 350;    // after a jog, before Idle can mean it ended
    static constexpr int      SEARCH_LINES = 40;     // lines before the read point searched for the table
    static constexpr int      WINDOW       = 4;      // lines sent ahead of FluidNC's "ok"
    static constexpr int      RX_BYTES     = 200;    // bytes sent ahead of "ok"
    static constexpr size_t   MAX_BYTES    = 40000;  // the rest of the file, at most
    static constexpr uint32_t MIN_FREE     = 28000;  // heap left free while reading
    static constexpr uint32_t READ_TIMEOUT = 5000;
    static constexpr uint32_t AWAIT_OK_MS  = 1000;
    static constexpr uint32_t ACK_LOST_MS  = 3000;
    static constexpr int      IDLE_REPORTS = 2;
    static constexpr uint32_t DRAW_MS      = 150;

    Phase       _phase = Phase::Held;
    std::string _message;
    std::string _bad_line;

    // Stepping (code-line indices, as RunCode holds them)
    int  _est      = -1;     // where FluidNC had read to when Backup opened
    int  _held     = -1;     // the line that was cutting (found from the table's position)
    int  _sel      = -1;     // the line to restart from: the table goes to its start
    int  _pending  = 0;      // clicks turned before the position was known
    bool _refined  = false;
    uint32_t _last_click = 0;

    // G-code state at the start of each raw line of the chunk read (one more
    // at the end: the state after its last line)
    int                 _chunk = -1;
    std::vector<GState> _cs;

    // Moves
    bool     _wcs_sent = false;
    bool     _z_done   = false;
    bool     _moved    = false;  // an XY move has been sent
    float    _sent_x = 0, _sent_y = 0;
    uint32_t _jog_ms   = 0;
    uint32_t _req_ms   = 0;
    uint32_t _reset_ms = 0;

    // Restart: the file's lines from the first restart line on (the buffer),
    // and the preamble (the G-code state the chosen line relies on). Lines
    // sent: the preamble, then the buffer from _base.
    std::deque<char>         _text;
    std::deque<uint32_t>     _start;
    std::deque<uint32_t>     _raw_end;  // file bytes up to the end of each (progress)
    std::vector<std::string> _pre;
    int                      _base            = 0;
    GState                   _buf_s0;               // state at buffer line 0
    uint32_t                 _buf_start_bytes = 0;  // file bytes before buffer line 0

    // Backing up a restarted job (paused while the pendant sends it): the
    // lines are the buffer's, their states followed from _buf_s0, with a
    // copy every BCHECK lines
    static constexpr int BCHECK  = 32;
    bool                 _src_buf = false;
    std::vector<GState>  _bcheck;
    int         _next_raw   = 0;
    uint32_t    _raw_bytes  = 0;
    uint32_t    _start_bytes = 0;
    bool        _await_ok   = false;
    int         _sent       = 0;
    int         _outstanding = 0;
    std::deque<uint8_t> _out_len;
    int         _out_bytes  = 0;
    uint32_t    _last_ack   = 0;
    int         _idle_seen  = 0;
    uint32_t    _sent_bytes = 0;
    std::string _motion_prefix;  // G2 / G3 to put on the first line with axis words
    std::string _path;           // the file, for the restart (the scan is given back)
    int         _file_size = 0;
    uint32_t    _last_draw  = 0;

    static BackupScene* _self;

public:
    BackupScene() : Scene("Backup", 4) { _self = this; }

    bool stepping() const { return _phase == Phase::Resetting || _phase == Phase::Reading || _phase == Phase::Ready; }
    bool restarting() const { return _phase == Phase::Loading || _phase == Phase::Streaming || _phase == Phase::Finishing; }
    // Requests of ours under way: other `$` requests wait (see Backup.h)
    bool busy() const { return stepping() || restarting(); }

    // ── Lines held for the restart ──────────────────────────────────────────
    int buf_count() const { return (int)_start.size(); }
    static std::string buf_text(int i) {
        auto& s = *_self;
        if (i < 0 || i >= s.buf_count()) {
            return "";
        }
        uint32_t a = s._start[i];
        uint32_t b = (i + 1 < s.buf_count()) ? s._start[i + 1] : (uint32_t)s._text.size();
        return std::string(s._text.begin() + a, s._text.begin() + b);
    }
    // The lines sent, in order: the preamble, then the buffer from _base
    int count() const { return (int)_pre.size() + buf_count() - _base; }
    static std::string line_text(int i) {
        auto& s = *_self;
        int   p = (int)s._pre.size();
        if (i < 0) {
            return "";
        }
        return i < p ? s._pre[i] : buf_text(s._base + i - p);
    }
    // File bytes up to the end of sent line i (progress)
    uint32_t sent_raw_end(int i) const {
        int p = (int)_pre.size();
        if (i < p) {
            return _base > 0 ? _raw_end[_base - 1] : _buf_start_bytes;
        }
        int b = _base + i - p;
        if (_raw_end.empty()) {
            return _buf_start_bytes;
        }
        return b < buf_count() ? _raw_end[b] : _raw_end.back();
    }
    void add_line(const std::string& d, uint32_t raw_end) {
        _start.push_back((uint32_t)_text.size());
        _text.insert(_text.end(), d.begin(), d.end());
        _raw_end.push_back(raw_end);
    }
    void clear_lines() {
        std::deque<char>().swap(_text);
        std::deque<uint32_t>().swap(_start);
        std::deque<uint32_t>().swap(_raw_end);
        std::vector<std::string>().swap(_pre);
        std::vector<GState>().swap(_bcheck);
        _base    = 0;
        _sent    = 0;
        _src_buf = false;
    }
    void reset_window() {
        _outstanding = 0;
        _out_bytes   = 0;
        _out_len.clear();
        _idle_seen = 0;
    }
    void release() {
        clear_lines();
        reset_window();
        std::vector<GState>().swap(_cs);
        _chunk = -1;
    }

    // Stop: reset turns the torch off (always, once lines are being sent)
    void stop(const char* why, bool reset) {
        if (reset) {
            fnc_realtime(Reset);
        }
        release();
        _await_ok = false;
        _phase    = Phase::Stopped;
        _message  = why;
        request_redisplay();
    }

    // Leave Backup once the held job has been ended: the lines go
    void leave() {
        release();
        runcode_keep(false);
        runcode_clear();
        _phase = Phase::Held;
        activate_at_top_level(&menuScene);
    }

    // ── Positions ───────────────────────────────────────────────────────────
    static int chunk_of(int i) { return (int)(runcode_raw(i) / CHUNK); }
    // Line i's state is known: in the buffer (a restarted job), or in the chunk read
    bool loaded(int i) const {
        if (_src_buf) {
            return i >= 0 && i < buf_count();
        }
        return i >= 0 && _chunk >= 0 && (int)(runcode_raw(i) / CHUNK) == _chunk;
    }
    // State at the start of buffer line b
    GState state_at(int b) const {
        GState s = _buf_s0;
        int    k = 0;
        if (!_bcheck.empty()) {
            k = b / BCHECK;
            if (k >= (int)_bcheck.size()) {
                k = (int)_bcheck.size() - 1;
            }
            s = _bcheck[k];
        }
        for (int j = k * BCHECK; j < b && j < buf_count(); ++j) {
            gstate_line(s, buf_text(j));
        }
        return s;
    }
    void build_bcheck() {
        _bcheck.clear();
        GState s = _buf_s0;
        for (int j = 0; j < buf_count(); ++j) {
            if (j % BCHECK == 0) {
                _bcheck.push_back(s);
            }
            gstate_line(s, buf_text(j));
        }
    }
    // State at the start / end of line i (it must be loaded())
    GState start_of(int i) const {
        if (_src_buf) {
            return state_at(i);
        }
        return _cs[runcode_raw(i) - _chunk * CHUNK];
    }
    GState end_of(int i) const {
        if (_src_buf) {
            return state_at(i + 1);
        }
        size_t k = runcode_raw(i) - _chunk * CHUNK + 1;
        return _cs[k < _cs.size() ? k : _cs.size() - 1];
    }

    // The table's work position, mm (myAxes: pendant units, 1/10000)
    static float axis_mm(int axis) {
        float v = myAxes[axis] / 10000.0f;
        return inInches ? v * 25.4f : v;
    }

    static float seg_dist(float px, float py, float ax, float ay, float bx, float by) {
        float dx = bx - ax, dy = by - ay;
        float l2 = dx * dx + dy * dy;
        float t  = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
        t        = t < 0 ? 0 : t > 1 ? 1 : t;
        float ex = ax + t * dx - px, ey = ay + t * dy - py;
        return sqrtf(ex * ex + ey * ey);
    }

    // The line the table stopped on: the one, at or before the read point,
    // whose path passes nearest the table (straight from start to end)
    void find_held() {
        float px = axis_mm(0), py = axis_mm(1);
        int   best = _est;
        float bd   = 1e9f;
        for (int i = _est; i >= 0 && i > _est - SEARCH_LINES && loaded(i); --i) {
            const GState a = start_of(i), b = end_of(i);
            float d = seg_dist(px, py, a.x, a.y, b.x, b.y);
            if (d < bd - 0.01f) {
                bd   = d;
                best = i;
            }
        }
        _held    = best;
        _sel     = clamp_sel(_held + 1 + _pending);
        _pending = 0;
        _refined = true;
    }
    int clamp_sel(int i) const { return i < 0 ? 0 : i > _held ? _held : i; }

    // ── Reading lines ───────────────────────────────────────────────────────
    void read_chunk(int c) {
        GState st;
        if (!runcode_checkpoint(c, st)) {
            stop("No G-code state for this part of the file", false);
            return;
        }
        _cs.clear();
        _cs.push_back(st);
        _chunk  = -1;
        _phase  = Phase::Reading;
        _req_ms = millis();
        request_file_preview(runcode_path().c_str(), c * CHUNK, CHUNK);
        _pending_chunk = c;
    }
    int _pending_chunk = -1;

    void request_rest() {
        _req_ms = millis();
        request_file_preview(_path.c_str(), _next_raw, CHUNK);
    }

    void onFileLines(int firstline, const std::vector<std::string>& lines) override {
        if (_phase == Phase::Reading) {
            if (firstline != _pending_chunk * CHUNK) {
                return;
            }
            GState st = _cs.back();
            for (auto const& raw : lines) {
                gstate_line(st, raw);
                _cs.push_back(st);
            }
            _chunk = _pending_chunk;
            _phase = Phase::Ready;
            _message.clear();
            if (!_refined) {
                find_held();
            }
            reDisplay();
            return;
        }
        if (_phase != Phase::Loading || _await_ok || firstline != _next_raw) {
            return;
        }
        for (auto const& raw : lines) {
            std::string d    = gcode_clean(raw);
            size_t      used = _start.size() * 2 * sizeof(uint32_t) + _text.size();
            bool        big  = used + d.size() + 8 > MAX_BYTES;
            if (!d.empty() && (big || esp_get_free_heap_size() < MIN_FREE + 512)) {
                // Not everything fits: send nothing (the scan's lines are
                // already given back, so another line cannot be chosen)
                stop(big ? "Too much code left to restart from the pendant" : "Not enough memory to restart", false);
                return;
            }
            _raw_bytes += raw.size() + 1;
            ++_next_raw;
            if (!d.empty()) {
                add_line(d, _start_bytes + _raw_bytes);
            }
        }
        mem_mark("backup reading");
        if ((int)lines.size() < CHUNK) {
            // The whole rest is read: start once this read's "ok" is in
            _await_ok = true;
            _req_ms   = millis();
            return;
        }
        request_rest();
        reDisplay();
    }

    void onError(const char* errstr) override {
        if (_phase == Phase::Reading || _phase == Phase::Loading) {
            stop("Could not read the file", false);
        }
    }

    // ── Stepping ────────────────────────────────────────────────────────────
    void onEncoder(int delta) override {
        uint32_t now  = millis();
        int      step = (now - _last_click < FAST_MS) ? FAST_STEP : 1;
        _last_click   = now;
        int      n    = delta * step;
        if (_phase == Phase::Held) {
            begin_backup();
            if (_phase != Phase::Resetting) {
                return;
            }
        } else if ((_phase == Phase::Streaming || _phase == Phase::Finishing) && job_paused()) {
            begin_rebackup();  // the restarted job, paused: back up again
        }
        if (!stepping()) {
            return;
        }
        if (!_refined) {
            _pending += n;  // applied once the line the table is on is known
        } else {
            _sel = clamp_sel(_sel + n);
            if (_phase == Phase::Ready) {
                _message.clear();
            }
        }
        request_redisplay();
    }

    void begin_backup() {
        if (!job_paused()) {
            _message = "Pause the job first";
            request_redisplay();
            return;
        }
        if (_est < 0 || !runcode_ready() || runcode_count() == 0) {
            _message = "Code not loaded: cannot back up";
            request_redisplay();
            return;
        }
        runcode_keep(true);  // the lines stay when the job ends
        fnc_realtime(Reset);  // ends the held job; position kept, torch off
        fnc_realtime(StatusReport);
        _reset_ms = millis();
        _phase    = Phase::Resetting;
        _message  = "Ending the paused job...";
        _wcs_sent = _z_done = _moved = false;
        _refined  = false;
        _pending  = 0;
        request_redisplay();
    }

    // Back up a restarted job, paused while the pendant sends it. Its lines
    // are in the buffer, from the first restart line on; the table can go
    // back as far as that line. Lines sent but not yet run are dropped.
    void begin_rebackup() {
        int p    = (int)_pre.size();
        int done = _sent - p;  // file lines sent
        _est     = _base + (done > 0 ? done - 1 : 0);
        fnc_realtime(Reset);  // ends the held run; position kept, torch off
        fnc_realtime(StatusReport);
        reset_window();
        _motion_prefix.clear();
        _src_buf  = true;
        build_bcheck();
        _reset_ms = millis();
        _phase    = Phase::Resetting;
        _message  = "Ending the paused job...";
        _wcs_sent = _z_done = _moved = false;
        _refined  = false;
        _pending  = 0;
        _held = _sel = _est;
        request_redisplay();
    }

    bool moving(uint32_t now) const { return state != Idle || now - _jog_ms < MOVE_MS; }

    // Positioned at the start of the chosen line, nothing moving
    bool positioned(uint32_t now) const {
        if (_phase != Phase::Ready || !loaded(_sel) || moving(now)) {
            return false;
        }
        const GState s = start_of(_sel);
        return _moved && (!z_home_enable || _z_done) && fabsf(s.x - _sent_x) < 0.001f && fabsf(s.y - _sent_y) < 0.001f;
    }

    void step_poll(uint32_t now) {
        if (_phase == Phase::Resetting) {
            if (state == Idle && now - _reset_ms > MOVE_MS) {
                if (_src_buf) {
                    // The lines are held: find the table's line at once
                    _phase = Phase::Ready;
                    _message.clear();
                    find_held();
                    request_redisplay();
                } else {
                    read_chunk(chunk_of(_est));
                }
            } else if (state == Alarm) {
                stop("Alarm after the reset: unlock, then run the file again", false);
            }
            return;
        }
        if (_phase == Phase::Reading) {
            if (now - _req_ms > READ_TIMEOUT) {
                stop("No reply reading the file", false);
            }
            return;
        }
        if (_phase != Phase::Ready || moving(now)) {
            return;
        }
        if (!loaded(_sel)) {
            read_chunk(chunk_of(_sel));
            return;
        }
        const GState s = start_of(_sel);
        if (!_wcs_sent) {
            send_line(("G" + std::to_string(54 + s.wcs)).c_str());  // jogs are in its coordinates
            _wcs_sent = true;
            return;
        }
        if (z_home_enable && !_z_done) {
            send_linef("$J=G90G21Z%.3fF%d", pierce_height_mm, Z_FEED);
            _z_done = true;
            _jog_ms = now;
            return;
        }
        if (!_moved || fabsf(s.x - _sent_x) >= 0.001f || fabsf(s.y - _sent_y) >= 0.001f) {
            send_linef("$J=G90G21X%.3fY%.3fF%d", s.x, s.y, XY_FEED);
            _sent_x = s.x;
            _sent_y = s.y;
            _moved  = true;
            _jog_ms = now;
            request_redisplay();
        }
    }

    // ── Restart ─────────────────────────────────────────────────────────────
    // The physical yellow button (Scene.cpp asks the scene first)
    bool onPauseButton() override {
        if (_phase == Phase::Held || restarting()) {
            return false;  // usual Hold / Resume
        }
        if (_phase == Phase::Ready && positioned(millis())) {
            ackBeep();
            begin_restart();
        }
        return true;
    }

    // The G-code state the chosen line relies on, sent before it
    // The G-code state the chosen line relies on, sent before it. The table
    // is at the start of the line, Z at the pierce height (powered Z).
    //   cutting at this line: torch on, the torch delay, then (powered Z)
    //   down to the height it was cutting at; then the line's modes
    void build_preamble(const GState& s) {
        char buf[48];
        _pre.clear();
        _motion_prefix.clear();
        _pre.push_back("G21");  // mm for the moves below; the file's units after
        _pre.push_back("G" + std::to_string(s.plane));
        _pre.push_back("G" + std::to_string(54 + s.wcs));
        _pre.push_back("G90");
        if (s.torch != 5) {
            std::string m = "M" + std::to_string(s.torch);
            if (s.speed > 0) {
                snprintf(buf, sizeof(buf), "S%.4g", s.speed);
                m += buf;
            }
            _pre.push_back(m);
            snprintf(buf, sizeof(buf), "G4P%.3f", torch_delay_s);
            _pre.push_back(buf);
            if (z_home_enable) {
                snprintf(buf, sizeof(buf), "G1Z%.3fF%d", cut_height_mm, Z_FEED);
                _pre.push_back(buf);
            }
        }
        _pre.push_back(s.inches ? "G20" : "G21");
        if (!s.absolute) {
            _pre.push_back("G91");
        }
        if (s.feed > 0) {
            snprintf(buf, sizeof(buf), "F%.4g", s.feed);
            _pre.push_back(buf);
        }
        if (s.motion <= 1) {
            _pre.push_back(s.motion ? "G1" : "G0");
        } else {
            _motion_prefix = s.motion == 2 ? "G2" : "G3";  // an arc mode needs axis words: see send_next()
        }
    }

    void begin_restart() {
        const GState s = start_of(_sel);
        reset_window();
        if (_src_buf) {
            // A restarted job backed up: its lines are held, send from _sel
            build_preamble(s);
            _base       = _sel;
            _sent_bytes = sent_raw_end(0);
            _src_buf    = false;
            std::vector<GState>().swap(_bcheck);
            begin_streaming();
            return;
        }
        clear_lines();
        _start_bytes     = _sel > 0 ? runcode_end_pos(_sel - 1) : 0;
        _buf_start_bytes = _start_bytes;
        _buf_s0          = s;
        _raw_bytes       = 0;
        _sent_bytes      = _start_bytes;
        _next_raw        = (int)runcode_raw(_sel);
        build_preamble(s);
        // The scan's lines (for the stepping display) are not needed any
        // more: give their memory back for the lines to send. Their file
        // and size are kept for reading and for the progress bar.
        _path      = runcode_path();
        _file_size = runcode_file_size();
        std::vector<GState>().swap(_cs);
        _chunk = -1;
        runcode_keep(false);
        runcode_clear();
        _phase    = Phase::Loading;
        _await_ok = false;
        _message  = "Reading the rest of the file...";
        request_rest();
        reDisplay();
    }

    void begin_streaming() {
        _await_ok = false;
        _phase    = Phase::Streaming;
        _sent     = 0;
        reset_window();
        _last_ack = millis();
        _message.clear();
        reDisplay();
    }

    // Has a G0..G3 word (not G17, G20, ...)
    static bool has_motion_word(const std::string& s) {
        for (size_t i = 0; i + 1 < s.size(); ++i) {
            if (s[i] == 'G' && s[i + 1] >= '0' && s[i + 1] <= '3') {
                size_t j = i + 1;
                while (j < s.size() && s[j] == '0') {
                    ++j;  // G01
                }
                if (j < s.size() && s[j] >= '1' && s[j] <= '3') {
                    ++j;
                }
                if (j >= s.size() || !isdigit((unsigned char)s[j])) {
                    return true;
                }
            }
        }
        return false;
    }
    static bool has_axis_word(const std::string& s) { return s.find_first_of("XYZIJKR") != std::string::npos; }

    bool send_next() {
        std::string s = line_text(_sent);
        if (!_motion_prefix.empty() && has_axis_word(s)) {
            if (!has_motion_word(s)) {
                s = _motion_prefix + s;
            }
            _motion_prefix.clear();
        }
        int len = (int)s.size() + 1;
        if (_outstanding && (_outstanding >= WINDOW || _out_bytes + len > RX_BYTES)) {
            return false;
        }
        for (char c : s) {
            fnc_putchar((uint8_t)c);
        }
        fnc_putchar('\n');
        _sent_bytes = sent_raw_end(_sent);
        ++_sent;
        ++_outstanding;
        _out_bytes += len;
        _out_len.push_back((uint8_t)(len > 255 ? 255 : len));
        _idle_seen = 0;
        return true;
    }

public:
    void ack(bool ok, int error) {
        if (_phase == Phase::Loading && _await_ok) {
            if (ok) {
                begin_streaming();
            } else {
                stop(("Could not read the file: error:" + std::to_string(error)).c_str(), false);
            }
            return;
        }
        if ((_phase != Phase::Streaming && _phase != Phase::Finishing) || _outstanding == 0) {
            return;
        }
        int answered = _sent - _outstanding;
        --_outstanding;
        if (!_out_len.empty()) {
            _out_bytes -= _out_len.front();
            _out_len.pop_front();
        }
        _idle_seen = 0;
        _last_ack  = millis();
        if (!ok) {
            _bad_line = line_text(answered);
            stop(("Stopped: error:" + std::to_string(error)).c_str(), true);  // torch off
        }
    }

    void abort() {
        if (busy()) {
            stop("Stopped: Reset", false);  // the Reset itself was just sent
        }
    }

    void onPoll() override {
        uint32_t now = millis();
        if (_abort_pending) {
            abort_poll(now);
            return;
        }
        if (busy() && (state == Alarm || state == Disconnected) && _phase != Phase::Resetting) {
            stop(state == Alarm ? "Stopped: Alarm" : "Stopped: disconnected", false);
            return;
        }
        if (stepping()) {
            step_poll(now);
            return;
        }
        if (_phase == Phase::Loading) {
            if (_await_ok) {
                if (now - _req_ms > AWAIT_OK_MS) {
                    begin_streaming();
                }
            } else if (now - _req_ms > READ_TIMEOUT) {
                stop("No reply reading the file", false);
            }
            return;
        }
        if (_phase != Phase::Streaming && _phase != Phase::Finishing) {
            return;
        }
        if (_outstanding && state == Idle && now - _last_ack > ACK_LOST_MS) {
            reset_window();  // the answers were lost
        }
        bool redraw = false;
        while (_phase == Phase::Streaming && _sent < count() && send_next()) {
            redraw = true;
        }
        if (_phase == Phase::Streaming && _sent >= count()) {
            _phase = Phase::Finishing;
        }
        if (_phase == Phase::Finishing && _outstanding == 0 && _idle_seen >= IDLE_REPORTS) {
            release();
            runcode_keep(false);
            runcode_clear();
            _phase   = Phase::Done;
            _message = "Job finished";
            reDisplay();
            return;
        }
        if (redraw && now - _last_draw >= DRAW_MS) {
            reDisplay();
        }
    }

    // ── Buttons ─────────────────────────────────────────────────────────────
    // Purple: Back. Before the wheel is turned: to Plasma, the job still
    // held. After: the held job has ended, so to the main menu. Disabled
    // while the restart runs (the red button stops it).
    void onPurpleButtonPress() override {
        if (restarting()) {
            return;
        }
        if (_phase == Phase::Held) {
            pop_scene();
            return;
        }
        leave();
    }

    // Orange (centre) "Test": no action yet
    void onDialButtonPress() override {}

    // Right button, red "Abort", as on Plasma: stop whatever is running and
    // go to the main menu. A running cut (the restart) stops sending at once
    // and is feed-held so it decelerates under control, then reset (torch
    // off) once held, at most ABORT_TIMEOUT_MS after the press. Held (the
    // paused job, not backed up yet) or homing: reset at once. Jogging (a
    // stepping move): jog cancel. Idle: nothing to stop, so just the menu
    // (the paused job has already ended). Done / Stopped: nothing to abort.
    static const uint32_t ABORT_HOLD_MS    = 300;   // in Hold this long, then reset
    static const uint32_t ABORT_TIMEOUT_MS = 2000;  // reset anyway after this
    bool     _abort_pending = false;
    uint32_t _abort_start   = 0;
    uint32_t _hold_seen     = 0;

    void abortReset() {
        _abort_pending = false;
        fnc_realtime(Reset);
        fnc_realtime(StatusReport);
        leave();  // the scan's lines go too, before the menu makes its icon copies
    }

    void onGreenButtonPress() override {
        if (_phase == Phase::Done || (_phase == Phase::Stopped && state != Cycle && !job_paused() && state != DoorOpen)) {
            return;  // nothing running
        }
        if (restarting()) {
            stop("Aborting...", false);  // send nothing more
        }
        switch (state) {
            case Cycle:
                fnc_realtime(FeedHold);
                fnc_realtime(StatusReport);
                _abort_pending = true;
                _abort_start   = millis();
                _hold_seen     = 0;
                break;
            case DoorOpen:
                // Parking (Z lifting or returning): reset once it has stopped
                _abort_pending = true;
                _abort_start   = millis();
                _hold_seen     = 0;
                break;
            case Hold:
            case DoorClosed:
            case Homing:
                abortReset();
                break;
            case Jog:
                fnc_realtime(JogCancel);
                ackBeep();
                leave();
                return;
            default:
                if (_phase == Phase::Held) {
                    return;  // not held (yet): nothing to abort
                }
                ackBeep();
                leave();  // stepping, Idle: the paused job has already ended
                return;
        }
        ackBeep();
    }

    void abort_poll(uint32_t now) {
        if (state == Hold || state == DoorClosed) {
            if (_hold_seen == 0) {
                _hold_seen = now ? now : 1;
            } else if (now - _hold_seen >= ABORT_HOLD_MS) {
                abortReset();
                return;
            }
        } else if (state != Cycle && state != DoorOpen) {
            _abort_pending = false;  // stopped some other way (reset, alarm)
            leave();
            return;
        }
        if (now - _abort_start >= ABORT_TIMEOUT_MS) {
            abortReset();
        }
    }

    ButtonLook buttonLook(int i) override {
        if (i == 0 && restarting()) {
            return ButtonLook::Blanked;
        }
        if (i == 2) {
            return ButtonLook::Red;  // Abort
        }
        return ButtonLook::Normal;
    }

    void onEntry(void* arg) override {
        if (busy()) {
            return;
        }
        _abort_pending = false;
        _src_buf       = false;
        _phase = Phase::Held;
        _message.clear();
        _bad_line.clear();
        _refined = false;
        _pending = 0;
        // Where FluidNC had read to (it reads ahead of the cut)
        _est = -1;
        if (myJobActive && runcode_matches(myJobFile) && runcode_count() > 0) {
            uint32_t pos = (uint32_t)(myJobPercent * runcode_file_size() / 100.0f + 0.5f);
            _est         = runcode_index_at(pos);
            if (_est < 0) {
                _est = 0;
            }
        }
        _sel = _held = _est;
    }

    void onExit() override {
        if (restarting()) {
            stop("Stopped", true);  // left the screen while cutting: torch off
        }
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }
    void onDROChange() override {
        if (_phase == Phase::Finishing && _outstanding == 0) {
            _idle_seen = state == Idle ? _idle_seen + 1 : 0;
        }
        reDisplay();
    }

    // ── Display ─────────────────────────────────────────────────────────────
    static const int BAR_Y  = 66;
    static const int CODE_Y = 90;
    static const int MSG_Y  = 211;

    int percent() {
        int size = (restarting() || _src_buf) ? _file_size : runcode_file_size();
        if (_phase == Phase::Done) {
            return 100;
        }
        if (size <= 0) {
            return 0;
        }
        uint32_t b = restarting() ? _sent_bytes
                     : _src_buf   ? (_sel > 0 ? _raw_end[_sel - 1] : _buf_start_bytes)
                                  : (_sel > 0 ? runcode_end_pos(_sel - 1) : 0);
        uint32_t p = (uint32_t)((uint64_t)b * 100 / (uint32_t)size);
        return p > 100 ? 100 : (int)p;
    }

    std::string hint() {
        uint32_t now = millis();
        if ((_phase == Phase::Streaming || _phase == Phase::Finishing) && job_paused()) {
            return "Turn the wheel to step back";
        }
        switch (_phase) {
            case Phase::Held: return _message.empty() ? "Turn the wheel to step back" : _message;
            case Phase::Resetting:
            case Phase::Reading: return _message.empty() ? "Reading..." : _message;
            case Phase::Ready:
                if (!_message.empty()) {
                    return _message;
                }
                if (positioned(now)) {
                    return loaded(_sel) && start_of(_sel).torch != 5 ? "Yellow: restart here (torch on)" : "Yellow: restart here (torch off)";
                }
                return "Moving...";
            default: return _message;
        }
    }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        drawProgressBar(BAR_Y, percent());

        int mid = CODE_Y + 55;
        if (restarting() && count()) {
            drawCodeRows(CODE_Y, _sent - 1, count(), line_text, nullptr);
        } else if (_phase == Phase::Loading) {
            centered_text(_message.c_str(), mid - 10, WHITE, SMALL);
            centered_text((std::to_string(_next_raw) + " lines").c_str(), mid + 14, LIGHTGREY, TINY);
        } else if (_phase == Phase::Stopped && !_bad_line.empty()) {
            centered_text("FluidNC rejected the line:", mid - 12, LIGHTGREY, TINY);
            extern const GFXfont* font[];
            canvas.setFont(font[TINY]);
            auto_text(_bad_line, 120, mid + 12, 224, WHITE, TINY, middle_center);
        } else if (_phase == Phase::Done || _phase == Phase::Stopped || _sel < 0) {
            if (_sel < 0) {
                drawRunningCode(CODE_Y);
            }
        } else if (_src_buf) {
            drawCodeRows(CODE_Y, _sel, buf_count(), buf_text, nullptr);
        } else {
            drawCodeRows(CODE_Y, _sel, runcode_count(), runcode_text, runcode_truncated() ? "(rest of file not loaded)" : nullptr);
        }
        std::string msg = hint();
        if (!msg.empty() && _phase != Phase::Loading) {
            centered_text(msg.c_str(), MSG_Y, _phase == Phase::Stopped ? RED : LIGHTGREY, TINY);
        }

        drawButtonLegends(restarting() ? "" : "Back", "Abort", "Test", ORANGE, RED);  // right legend in red
        drawError();
        refreshDisplay();
        update_button_states();
        _last_draw = millis();
    }
};

BackupScene* BackupScene::_self = nullptr;

BackupScene backupScene;

void backup_ack(bool ok, int error) {
    backupScene.ack(ok, error);
}
bool backup_active() {
    return backupScene.busy();
}
void backup_abort() {
    backupScene.abort();
}
