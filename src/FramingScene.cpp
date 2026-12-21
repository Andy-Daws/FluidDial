// Copyright (c) 2023 - Barton Dring
// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Framing: trace the outline of a job with the torch off, to check it fits
// the sheet before cutting. The frame icon on the main menu opens its own
// file list (framingFileScene, FileSelectScene.cpp); Open reads the chosen
// file from FluidNC's card here, and Back goes back to the list to try
// another part. Modelled on FigUI's Frame (github.com/figamore/FigUI,
// src/lib/gcodeOutline.ts, GPLv3).
//
// Only cutting moves count (G1 / G2 / G3 that move X or Y; arcs sampled
// every 1.5 mm); rapids and Z-only moves are left out.
//   Rect     the box round all the cutting moves
//   Contour  the outer cut (the run of cutting moves whose box is the whole
//            job's, lead-in included); if there is none, the convex hull of
//            all the cutting moves
// Z never moves: the frame is traced at the torch's present height. Every
// move is a G1 at the frame feed (set with the hand wheel, saved), in the
// file's units and work coordinate system, ending back at the first point.
// No torch command is sent.
//
// Buttons: purple Back (Cancel while reading; a red Stop while tracing:
// feed hold, then a reset once stopped, so no alarm); centre Rect /
// Contour; green Frame (a yellow Pause / Resume while tracing, as is the
// physical yellow button here).

#include "Scene.h"
#include "Drawing.h"
#include "Text.h"
#include "FluidNCModel.h"
#include "FileParser.h"  // request_file_preview()
#include "GcodeState.h"
#include "Framing.h"
#include "NVS.h"
#include <vector>
#include <string>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>

namespace {
    struct Pt {
        float x, y;
    };

    constexpr float TWO_PI_F    = 6.28318531f;
    constexpr float MOVE_TOL    = 0.001f;  // mm: smaller XY moves are not cuts
    constexpr float ARC_STEP_MM = 1.5f;    // arc sampling (as FigUI)
    constexpr int   ARC_MAX     = 96;
    constexpr int   HULL_DIRS   = 96;      // hull support directions (0.1 mm off on a 200 mm radius)
    constexpr float COVER_TOL   = 1.0f;    // mm: the outer cut's box may miss the job's by this
    constexpr int   RUN_PTS_MAX    = 600;     // points kept for a run of cuts (thinned past this)

    // The words a frame needs that GState does not keep
    struct Words {
        bool  xy = false, arc = false, r = false, g53 = false;
        float i = 0, j = 0, rv = 0;
    };
    Words line_words(const std::string& code) {
        Words       w;
        const char* p = code.c_str();
        while (*p) {
            char c = *p++;
            if (!isalpha((unsigned char)c)) {
                continue;
            }
            char* e;
            float v = strtof(p, &e);
            if (e == p) {
                continue;
            }
            p = e;
            switch (c) {
                case 'X':
                case 'Y': w.xy = true; break;
                case 'I': w.arc = true; w.i = v; break;
                case 'J': w.arc = true; w.j = v; break;
                case 'R': w.r = true; w.rv = v; break;
                case 'G':
                    if ((int)(v * 10 + 0.5f) == 530) {
                        w.g53 = true;
                    }
                    break;
                default: break;
            }
        }
        return w;
    }

    // If the line from state a to state b is a cutting move, add the points
    // along it (after a's) and return true
    template <class F>
    bool cut_points(const GState& a, const GState& b, const Words& w, F add) {
        if (w.g53 || b.motion == 0) {
            return false;
        }
        float dx = b.x - a.x, dy = b.y - a.y;
        bool  same = fabsf(dx) < MOVE_TOL && fabsf(dy) < MOVE_TOL;
        if (b.motion == 1 || b.plane != 17) {  // a line (or an arc off the XY plane: its end only)
            if (!w.xy || same) {
                return false;
            }
            add(Pt { b.x, b.y });
            return true;
        }
        if (!w.xy && !w.arc && !w.r) {
            return false;  // G2 / G3 modal with nothing on the line
        }
        float sc = b.inches ? 25.4f : 1.0f;
        float cx, cy;
        if (w.r) {
            if (same) {
                return false;  // an R arc cannot be a full circle
            }
            float r = w.rv * sc;
            float h = 4 * r * r - dx * dx - dy * dy;
            h       = h > 0 ? -sqrtf(h) / hypotf(dx, dy) : 0;
            if (b.motion == 3) {
                h = -h;
            }
            if (r < 0) {
                h = -h;
            }
            cx = a.x + 0.5f * (dx - dy * h);
            cy = a.y + 0.5f * (dy + dx * h);
        } else {
            cx = a.x + w.i * sc;
            cy = a.y + w.j * sc;
        }
        float rad = hypotf(a.x - cx, a.y - cy);
        float a0  = atan2f(a.y - cy, a.x - cx);
        float a1  = atan2f(b.y - cy, b.x - cx);
        float sweep;
        if (same) {
            sweep = TWO_PI_F;  // full circle
        } else {
            sweep = b.motion == 2 ? a0 - a1 : a1 - a0;  // G2 clockwise, G3 anticlockwise
            while (sweep <= 0) {
                sweep += TWO_PI_F;
            }
        }
        int n = (int)ceilf(rad * sweep / ARC_STEP_MM);
        n     = n < 1 ? 1 : n > ARC_MAX ? ARC_MAX : n;
        float dir = b.motion == 2 ? -1.0f : 1.0f;
        for (int k = 1; k < n; ++k) {
            float ang = a0 + dir * sweep * k / n;
            add(Pt { cx + rad * cosf(ang), cy + rad * sinf(ang) });
        }
        add(Pt { b.x, b.y });
        return true;
    }

    struct Box {
        float minx = 0, miny = 0, maxx = 0, maxy = 0;
        bool  any  = false;
        void  add(const Pt& p) {
            if (!any) {
                minx = maxx = p.x;
                miny = maxy = p.y;
                any         = true;
                return;
            }
            minx = p.x < minx ? p.x : minx;
            maxx = p.x > maxx ? p.x : maxx;
            miny = p.y < miny ? p.y : miny;
            maxy = p.y > maxy ? p.y : maxy;
        }
        float area() const { return any ? (maxx - minx) * (maxy - miny) : -1; }
    };

    // The points of a run of cuts, thinned to at most RUN_PTS_MAX
    struct Path {
        std::vector<Pt> pts;
        float           thin = 0.5f;  // mm between kept points
        Box             box;
        void            clear() {
            pts.clear();
            thin = 0.5f;
            box  = Box();
        }
        void add(const Pt& p) {
            box.add(p);
            if (!pts.empty() && hypotf(p.x - pts.back().x, p.y - pts.back().y) < thin) {
                return;
            }
            pts.push_back(p);
            while (pts.size() > RUN_PTS_MAX) {  // keep every other one, wider apart from now on
                thin *= 2;
                size_t k = 0;
                for (size_t i = 0; i < pts.size(); i += 2) {
                    pts[k++] = pts[i];
                }
                pts.resize(k);
            }
        }
    };

    float s_cos[HULL_DIRS], s_sin[HULL_DIRS];
    bool  s_dirs_ready = false;

    nvs_handle_t s_nvs = 0;
}

class FramingScene : public Scene {
    enum class Phase { NoFile, Reading, Ready, Tracing, Failed };

    Phase       _phase = Phase::NoFile;
    std::string _message;

    // The file, on FluidNC's card
    std::string _path;
    std::string _name;
    int         _next    = 0;  // next raw line to ask for
    uint32_t    _req_ms  = 0;
    int         _retries = 0;
    uint32_t    _drawn_ms = 0;

    static constexpr int      CHUNK    = 75;  // lines per $File/ShowSome (as Strip Z)
    static constexpr uint32_t REPLY_MS = 5000;
    static constexpr int      RETRIES  = 3;

    // The job, followed line by line
    GState _g;
    Box    _box;
    float  _hull_d[HULL_DIRS];
    Pt     _hull_p[HULL_DIRS];
    bool   _relative = false;
    bool   _any_cut  = false;
    bool   _inches   = false;  // the file's units at its first cut: the frame is sent in them
    int    _wcs      = 0;      // and its work coordinate system (G54 + _wcs)
    // The run of cutting moves being followed, and the one with the largest box
    bool _in_path = false;
    Path _path_now, _path_best;

    // The frames
    std::vector<Pt> _rect;
    std::vector<Pt> _contour;
    bool            _contour_is_cut = false;  // false: the convex hull

    // Settings, saved
    bool _contour_mode = false;
    int  _feed_mm      = 1000;  // mm/min
    bool _dirty        = false;

    // Tracing
    std::vector<Pt> _trace;
    int             _send        = 0;  // next line to send: 0 the modes, then each point, then the first again
    int             _total       = 0;
    int             _outstanding = 0;
    int             _out_bytes   = 0;
    int             _line_bytes[8];
    int             _acked       = 0;
    uint32_t        _last_ack    = 0;
    uint32_t        _status_req  = 0;
    int             _idle_seen   = 0;
    bool            _stopping    = false;
    uint32_t        _stop_ms     = 0;

    static constexpr int      WINDOW       = 4;
    static constexpr int      RX_BYTES     = 200;
    static constexpr uint32_t STATUS_MS    = 300;
    static constexpr uint32_t ACK_LOST_MS  = 5000;
    static constexpr uint32_t STOP_WAIT_MS = 3000;
    static constexpr int      FEED_MIN = 100, FEED_MAX = 10000, FEED_STEP = 50;

public:
    FramingScene() : Scene("Framing", 4) {}

    bool tracing() { return _phase == Phase::Tracing; }

private:
    // ── Settings ────────────────────────────────────────────────────────────
    void load_settings() {
        if (!s_nvs) {
            s_nvs = nvs_init("framing");
        }
        if (s_nvs) {
            int32_t v;
            if (nvs_get_i32(s_nvs, "feedMm", &v) == ESP_OK && v >= FEED_MIN && v <= FEED_MAX) {
                _feed_mm = v;
            }
            if (nvs_get_i32(s_nvs, "contour", &v) == ESP_OK) {
                _contour_mode = v != 0;
            }
        }
    }
    void save_settings() {
        if (_dirty && s_nvs) {
            nvs_set_i32(s_nvs, "feedMm", _feed_mm);
            nvs_set_i32(s_nvs, "contour", _contour_mode ? 1 : 0);
            nvs_commit(s_nvs);
        }
        _dirty = false;
    }

    // ── Reading the job ─────────────────────────────────────────────────────
    void begin_read(const char* path) {
        _path    = path;
        size_t s = _path.rfind('/');
        _name    = s == std::string::npos ? _path : _path.substr(s + 1);
        _next = _retries = 0;
        _g               = GState();
        _box             = Box();
        for (int k = 0; k < HULL_DIRS; ++k) {
            _hull_d[k] = -1e30f;
        }
        _relative = _any_cut = _in_path = false;
        _path_now.clear();
        _path_best.clear();
        _rect.clear();
        _contour.clear();
        _message.clear();
        if (state != Idle) {
            fail("FluidNC must be Idle\nto read the file");
            return;
        }
        _phase = Phase::Reading;
        request();
    }

    void request() {
        _req_ms = millis();
        request_file_preview(_path.c_str(), _next, CHUNK);
    }

    void fail(const char* why) {
        _phase   = Phase::Failed;
        _message = why;
        _rect.clear();
        _contour.clear();
        _path_now.clear();
        _path_best.clear();
        _path_now.pts.shrink_to_fit();
        _path_best.pts.shrink_to_fit();
    }

    void onFileLines(int firstline, const std::vector<std::string>& lines) override {
        if (_phase != Phase::Reading || firstline != _next) {
            return;
        }
        for (auto const& raw : lines) {
            line(raw);
        }
        _next += lines.size();
        _retries = 0;
        if ((int)lines.size() < CHUNK) {
            read_done();
            reDisplay();
            return;
        }
        request();
        if (millis() - _drawn_ms > 250) {
            reDisplay();  // progress
        }
    }

    void onError(const char* errstr) override {
        if (_phase == Phase::Reading) {
            fail("Could not read the file");
            reDisplay();
        }
    }

    void line(const std::string& raw) {
        std::string code = gcode_clean(raw);
        if (code.empty()) {
            return;
        }
        Words  w = line_words(code);
        GState a = _g;
        gstate_line(_g, code);
        Pt   pts[ARC_MAX + 1];
        int  n   = 0;
        bool cut = cut_points(a, _g, w, [&](const Pt& p) {
            if (n <= ARC_MAX) {
                pts[n++] = p;
            }
        });
        if (!cut) {
            if (fabsf(_g.x - a.x) > MOVE_TOL || fabsf(_g.y - a.y) > MOVE_TOL) {
                end_path();  // moved without cutting: the run of cuts is over
            }
            return;
        }
        if (!_g.absolute) {
            _relative = true;
        }
        if (!_any_cut) {
            _any_cut = true;
            _inches  = _g.inches;
            _wcs     = _g.wcs;
        }
        if (!_in_path) {
            _in_path = true;
            _path_now.clear();
            _path_now.add(Pt { a.x, a.y });
            point(Pt { a.x, a.y });
        }
        for (int k = 0; k < n; ++k) {
            _path_now.add(pts[k]);
            point(pts[k]);
        }
    }

    // A point on a cut: the job's box and hull
    void point(const Pt& p) {
        _box.add(p);
        for (int k = 0; k < HULL_DIRS; ++k) {
            float d = p.x * s_cos[k] + p.y * s_sin[k];
            if (d > _hull_d[k]) {
                _hull_d[k] = d;
                _hull_p[k] = p;
            }
        }
    }

    // A run of cuts is over: keep it if its box is the largest yet
    void end_path() {
        if (_in_path && _path_now.box.area() > _path_best.box.area()) {
            std::swap(_path_now, _path_best);
        }
        _path_now.clear();
        _in_path = false;
    }

    // The whole file read: the rectangle, and the outer cut or the hull
    void read_done() {
        end_path();
        _path_now.pts.shrink_to_fit();
        if (!_any_cut) {
            fail("No cutting moves in the file");
            return;
        }
        if (_relative) {
            fail("The file cuts in G91 (relative)\nFraming needs G90");
            return;
        }
        _rect = { { _box.minx, _box.miny }, { _box.maxx, _box.miny }, { _box.maxx, _box.maxy }, { _box.minx, _box.maxy } };
        const Box& b      = _path_best.box;
        bool       covers = b.any && b.minx <= _box.minx + COVER_TOL && b.miny <= _box.miny + COVER_TOL &&
                      b.maxx >= _box.maxx - COVER_TOL && b.maxy >= _box.maxy - COVER_TOL;
        if (covers && _path_best.pts.size() >= 3) {
            _contour        = _path_best.pts;
            _contour_is_cut = true;
            if (hypotf(_contour.front().x - _contour.back().x, _contour.front().y - _contour.back().y) < 0.01f) {
                _contour.pop_back();  // closed: the frame closes it again
            }
        } else {
            hull();
        }
        _path_best.clear();
        _path_best.pts.shrink_to_fit();
        if (_contour.size() < 3) {
            _contour        = _rect;  // a line or a point: frame its box
            _contour_is_cut = false;
        }
        _phase = Phase::Ready;
        _message.clear();
    }

    // The convex hull from the support points, in direction order
    void hull() {
        _contour.clear();
        _contour_is_cut = false;
        for (int k = 0; k < HULL_DIRS; ++k) {
            const Pt& p = _hull_p[k];
            if (!_contour.empty() && fabsf(p.x - _contour.back().x) < 0.01f && fabsf(p.y - _contour.back().y) < 0.01f) {
                continue;
            }
            _contour.push_back(p);
        }
        while (_contour.size() > 1 && fabsf(_contour.front().x - _contour.back().x) < 0.01f &&
               fabsf(_contour.front().y - _contour.back().y) < 0.01f) {
            _contour.pop_back();
        }
    }

    // ── Tracing ─────────────────────────────────────────────────────────────
    bool can_frame() { return _phase == Phase::Ready && state == Idle && !myJobActive; }

    void start() {
        _trace       = _contour_mode ? _contour : _rect;
        _send        = 0;
        _total       = (int)_trace.size() + 2;  // the modes, each point, back to the first
        _outstanding = 0;
        _out_bytes   = 0;
        _acked       = 0;
        _idle_seen   = 0;
        _stopping    = false;
        _last_ack    = millis();
        _status_req  = millis();
        _phase       = Phase::Tracing;
        _message.clear();
        save_settings();
        send_some();
    }

    std::string line_text(int i) {
        char buf[64];
        if (i == 0) {
            snprintf(buf, sizeof(buf), "%s G90 G94 G%d", _inches ? "G20" : "G21", 54 + _wcs);
            return buf;
        }
        const Pt& p  = _trace[(i - 1) % _trace.size()];
        float     sc = _inches ? 1 / 25.4f : 1.0f;
        int       dp = _inches ? 4 : 3;
        if (i == 1) {
            snprintf(buf, sizeof(buf), "G1 X%.*f Y%.*f F%.1f", dp, p.x * sc, dp, p.y * sc, _feed_mm * sc);
        } else {
            snprintf(buf, sizeof(buf), "G1 X%.*f Y%.*f", dp, p.x * sc, dp, p.y * sc);
        }
        return buf;
    }

    void send_some() {
        while (tracing() && !_stopping && _send < _total && _outstanding < WINDOW) {
            std::string s   = line_text(_send);
            int         len = (int)s.size() + 1;
            if (_outstanding && _out_bytes + len > RX_BYTES) {
                break;
            }
            send_line(s.c_str());
            _line_bytes[(_acked + _outstanding) % 8] = len;
            _out_bytes += len;
            ++_outstanding;
            ++_send;
        }
    }

    // Stop sending; the message says why
    void finish(const char* why) {
        _phase       = Phase::Ready;
        _message     = why;
        _outstanding = 0;
        _out_bytes   = 0;
        _stopping    = false;
        request_redisplay();
    }

public:
    void ack(bool ok, int error) {
        if (!tracing() || _outstanding == 0) {
            return;
        }
        _out_bytes -= _line_bytes[_acked % 8];
        if (_out_bytes < 0) {
            _out_bytes = 0;
        }
        --_outstanding;
        ++_acked;
        _last_ack = millis();
        if (!ok) {
            char buf[48];
            snprintf(buf, sizeof(buf), "FluidNC refused a move: error %d", error);
            finish(buf);
            return;
        }
        send_some();
        request_redisplay();
    }

    void abort_reset() {
        if (tracing()) {
            finish("Stopped: Reset");
        }
    }

private:
    // ── Polling ─────────────────────────────────────────────────────────────
    void onPoll() override {
        uint32_t now = millis();
        if (_phase == Phase::Reading && now - _req_ms > REPLY_MS) {
            if (++_retries > RETRIES) {
                fail("No reply reading the file");
                reDisplay();
            } else {
                request();  // ask again
            }
            return;
        }
        if (!tracing()) {
            return;
        }
        if (now - _status_req >= STATUS_MS) {
            _status_req = now;
            fnc_realtime(StatusReport);
        }
        if (_stopping) {
            // Held to a stop (or waited long enough): reset, so no alarm
            if ((state == Hold && hold_complete) || now - _stop_ms > STOP_WAIT_MS) {
                fnc_realtime(Reset);
                finish("Stopped");
            }
            return;
        }
        if (_outstanding && state == Idle && now - _last_ack > ACK_LOST_MS) {
            _outstanding = 0;  // an "ok" went missing: carry on
            _out_bytes   = 0;
            send_some();
        }
        if (_send >= _total && _outstanding == 0 && _idle_seen >= 2) {
            finish("Frame done");
        }
    }

    void onDROChange() override {
        if (tracing() && _send >= _total && _outstanding == 0) {
            _idle_seen = state == Idle ? _idle_seen + 1 : 0;
        }
        request_redisplay();
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    // ── Buttons ─────────────────────────────────────────────────────────────
    // Purple: Back to the file list (Cancel while reading); a red Stop while
    // tracing
    void onPurpleButtonPress() override {
        if (tracing()) {
            if (!_stopping) {
                ackBeep();
                fnc_realtime(FeedHold);  // stop first; the reset follows (onPoll())
                fnc_realtime(StatusReport);
                _stopping = true;
                _stop_ms  = millis();
                request_redisplay();
            }
            return;
        }
        if (_phase == Phase::Reading) {
            fail("Cancelled");  // later lines are ignored
        }
        save_settings();
        pop_scene();
    }

    // Centre: Rect / Contour
    void onDialButtonPress() override {
        if (_phase == Phase::Ready) {
            ackBeep();
            _contour_mode = !_contour_mode;
            _dirty        = true;
            reDisplay();
        }
    }

    void pause_resume() {
        if (job_paused()) {
            fnc_realtime(CycleStart);
        } else if (state == Cycle) {
            fnc_realtime(FeedHold);  // a plain hold: parking would lift Z
        } else {
            return;
        }
        fnc_realtime(StatusReport);
        ackBeep();
    }

    // Green: Frame; a yellow Pause / Resume while tracing
    void onGreenButtonPress() override {
        if (tracing()) {
            if (!_stopping) {
                pause_resume();
            }
            return;
        }
        if (can_frame()) {
            ackBeep();
            start();
            reDisplay();
        }
    }

    // The physical yellow button pauses the frame with a feed hold, not the
    // safety-door command (which parks, moving Z)
    bool onPauseButton() override {
        if (!tracing()) {
            return false;
        }
        if (!_stopping) {
            pause_resume();
        }
        return true;
    }

    // The hand wheel sets the frame feed
    void onEncoder(int delta) override {
        if (tracing()) {
            return;
        }
        int f = _feed_mm + delta * FEED_STEP;
        f     = f < FEED_MIN ? FEED_MIN : f > FEED_MAX ? FEED_MAX : f;
        if (f != _feed_mm) {
            _feed_mm = f;
            _dirty   = true;
            request_redisplay();
        }
    }

    ButtonLook buttonLook(int i) override {
        if (i == 0 && tracing()) {
            return ButtonLook::Red;
        }
        if (i == 2 && tracing()) {
            return ButtonLook::Yellow;
        }
        return ButtonLook::Normal;
    }

    // arg: the file chosen on the Framing file list (read it); none when
    // coming back from another screen
    void onEntry(void* arg) override {
        if (!s_dirs_ready) {
            for (int k = 0; k < HULL_DIRS; ++k) {
                float a  = TWO_PI_F * k / HULL_DIRS;
                s_cos[k] = cosf(a);
                s_sin[k] = sinf(a);
            }
            s_dirs_ready = true;
        }
        load_settings();
        if (arg && !tracing()) {
            begin_read((const char*)arg);
        }
    }

    void onExit() override {
        if (tracing()) {
            finish("Left the screen");  // send nothing more; what was sent finishes
        }
        if (_phase == Phase::Reading) {
            fail("Cancelled");
        }
        save_settings();
    }

    // ── Display ─────────────────────────────────────────────────────────────
    static constexpr int BOX_X = 20, BOX_Y = 64, BOX_W = 200, BOX_H = 96;

    std::string length(float mm) {
        char buf[16];
        if (inInches) {
            snprintf(buf, sizeof(buf), "%.2f\"", mm / 25.4f);
        } else {
            snprintf(buf, sizeof(buf), "%.1fmm", mm);
        }
        return buf;
    }

    std::string feed_text() {
        char buf[32];
        if (inInches) {
            snprintf(buf, sizeof(buf), "Feed %.1f\"/min (wheel)", _feed_mm / 25.4f);
        } else {
            snprintf(buf, sizeof(buf), "Feed %dmm/min (wheel)", _feed_mm);
        }
        return buf;
    }

    // The frame drawn in the box, the job's shape to scale
    void draw_preview() {
        canvas.drawRoundRect(BOX_X, BOX_Y, BOX_W, BOX_H, 4, DARKGREY);
        const std::vector<Pt>& f = _contour_mode ? _contour : _rect;
        if (f.size() < 2 || !_box.any) {
            return;
        }
        float w  = _box.maxx - _box.minx, h = _box.maxy - _box.miny;
        float sx = w > 0 ? (BOX_W - 16) / w : 1e9f;
        float sy = h > 0 ? (BOX_H - 16) / h : 1e9f;
        float s  = sx < sy ? sx : sy;
        if (s > 1e8f) {
            s = 1;
        }
        int   ox = BOX_X + BOX_W / 2, oy = BOX_Y + BOX_H / 2;
        float cx = (_box.minx + _box.maxx) / 2, cy = (_box.miny + _box.maxy) / 2;
        auto  X  = [&](const Pt& p) { return ox + (int)lroundf((p.x - cx) * s); };
        auto  Y  = [&](const Pt& p) { return oy - (int)lroundf((p.y - cy) * s); };  // Y up
        int   colour = tracing() ? YELLOW : ORANGE;
        for (size_t k = 0; k < f.size(); ++k) {
            const Pt& a = f[k];
            const Pt& b = f[(k + 1) % f.size()];
            canvas.drawLine(X(a), Y(a), X(b), Y(b), colour);
        }
        canvas.fillCircle(X(f[0]), Y(f[0]), 3, GREEN);  // where the frame starts and ends
    }

    void two_lines(const std::string& m, int y, int colour) {
        size_t nl = m.find('\n');
        if (nl == std::string::npos) {
            centered_text(m.c_str(), y, colour, TINY);
        } else {
            centered_text(m.substr(0, nl).c_str(), y - 11, colour, TINY);
            centered_text(m.substr(nl + 1).c_str(), y + 11, colour, TINY);
        }
    }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        int mid  = BOX_Y + BOX_H / 2;
        int row1 = BOX_Y + BOX_H + 12, row2 = row1 + 17, row3 = row2 + 17;
        switch (_phase) {
            case Phase::NoFile:
                centered_text("No file chosen", mid, LIGHTGREY, SMALL);
                break;
            case Phase::Reading: {
                centered_text("Reading the file...", mid - 10, WHITE, TINY);
                centered_text((std::to_string(_next) + " lines").c_str(), mid + 12, LIGHTGREY, TINY);
                centered_text(_name.c_str(), row1, LIGHTGREY, TINY);
                break;
            }
            case Phase::Failed:
                two_lines(_message, mid, RED);
                centered_text(_name.c_str(), row1, LIGHTGREY, TINY);
                break;
            default: {
                draw_preview();
                centered_text(_name.c_str(), row1, WHITE, TINY);
                std::string size = length(_box.maxx - _box.minx) + " x " + length(_box.maxy - _box.miny);
                if (_contour_mode && !_contour_is_cut) {
                    size += " (hull)";
                }
                centered_text(size.c_str(), row2, WHITE, TINY);
                std::string m;
                if (tracing()) {
                    int done = _acked > 1 ? _acked - 1 : 0;
                    int n    = _total - 1;
                    m        = std::string(_stopping ? "Stopping" : job_paused() ? "Paused" : "Framing") + " " +
                        std::to_string(done > n ? n : done) + "/" + std::to_string(n);
                } else {
                    m = _message.empty() ? feed_text() : _message;
                }
                centered_text(m.c_str(), row3, LIGHTGREY, TINY);
                break;
            }
        }

        const char* left  = tracing() ? "Stop" : _phase == Phase::Reading ? "Cancel" : "Back";
        const char* right = tracing() ? (_stopping ? "" : job_paused() ? "Resume" : "Pause") : can_frame() ? "Frame" : "";
        drawButtonLegends(left, right, "", ORANGE, tracing() ? YELLOW : GREEN, tracing() ? RED : PURPLE);
        if (_phase == Phase::Ready) {
            drawCentreChoiceLegend("Rect", "Cont", _contour_mode);
        }
        drawError();
        refreshDisplay();
        update_button_states();
        _drawn_ms = millis();
    }
};

FramingScene framingScene;

void framing_ack(bool ok, int error) {
    framingScene.ack(ok, error);
}
bool framing_active() {
    return framingScene.tracing();
}
void framing_abort() {
    framingScene.abort_reset();
}
