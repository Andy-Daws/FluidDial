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
//   RECTangle  the box round all the cutting moves
//   CONTour    the outer cut (the run of cutting moves whose box is the whole
//              job's, lead-in included); if there is none, the convex hull of
//              all the cutting moves
// Z never moves: the frame is traced at the torch's present height. Every
// move is a G1 at the frame feed, Frame Speed on Plasma Setup, or ("File") the highest feed (F) of the file's cutting
// moves (1000 mm/min if it gives none), in the file's units and work
// coordinate system, ending back at the first point.
// No torch command is sent.
//
// Buttons: purple Back (Cancel while reading); centre Rect / Cont (saved);
// green Run (traces the frame). While tracing they work as on the Simulate screen: a red Stop
// (feed hold, then a reset once stopped, so no alarm), the speed (feed
// override, 25% to 200% of the frame feed) in place of the centre button,
// set with the hand wheel, and a yellow Pause / Resume (as is the physical
// yellow button here).

#include "Scene.h"
#include "Drawing.h"
#include "Text.h"
#include "FluidNCModel.h"
#include "FileParser.h"  // request_file_preview()
#include "GcodeState.h"
#include "GcodeGeom.h"
#include "Framing.h"
#include "PlasmaSettings.h"  // frame_speed_mm_min (Plasma Setup)

extern "C" void fnc_putchar(uint8_t ch);  // a frame line, sent without waiting
#include "NVS.h"
#include <vector>
#include <string>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>

namespace {
    using namespace geom;

    constexpr int   HULL_DIRS   = 96;      // hull support directions (0.1 mm off on a 200 mm radius)
    constexpr float COVER_TOL   = 1.0f;    // mm: the outer cut's box may miss the job's by this
    constexpr int   RUN_PTS_MAX    = 600;     // points kept for a run of cuts (thinned past this)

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

extern const GFXfont* font[];  // Text.cpp

class FramingScene : public Scene {
    enum class Phase { NoFile, Reading, Ready, Tracing, Failed };

    Phase       _phase = Phase::NoFile;
    std::string _message;

    // The file, on FluidNC's card
    std::string _path;
    std::string _name;
    int         _next    = 0;  // next raw line to ask for
    uint32_t    _bytes   = 0;  // file bytes read (lines + 1 per line end), for the bar
    uint32_t    _size    = 0;  // the file's size (from the file list), 0 if not known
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
    bool _dirty        = false;

    // The frame feed (100%): the file's highest cutting feed
    static constexpr float DEFAULT_FEED_MM = 1000;  // mm/min, if the file gives none
    float                  _max_feed_mm    = 0;     // mm/min, 0: none found

    // Tracing
    std::vector<Pt> _trace;

    // The dot while tracing: status reports come about every 200 ms and are
    // already old when they arrive, so between them the dot is moved on
    // along the frame's route at the frame feed x the speed (prediction).
    // Each report puts it back on the reported position.
    static constexpr uint32_t PREDICT_LAG_MS = 100;  // a report's age on arrival (estimate)
    static constexpr uint32_t PREDICT_MAX_MS = 700;  // never predict further ahead than this
    static constexpr uint32_t DOT_FRAME_MS   = 80;   // redraw this often while it moves
    std::vector<Pt> _route;           // where the torch was at Run, then the trace, closed
    int             _seg      = 0;    // route segment the last report was on (only moves forward)
    Pt              _rep      = { 0, 0 };  // last reported work position, mm
    uint32_t        _rep_ms   = 0;    // when it arrived
    uint32_t        _dot_ms   = 0;    // last redraw for the dot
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
    static constexpr uint32_t STATUS_MS    = 1000;  // a backup: FluidNC reports every 200 ms by itself ($RI=200)
    static constexpr uint32_t ACK_LOST_MS  = 5000;
    static constexpr uint32_t STOP_WAIT_MS = 3000;

    // Speed (FluidNC's feed override) while tracing, as on the Simulate screen
    static constexpr int      SPEED_STEP    = 25;
    static constexpr int      SPEED_MIN     = 25;
    static constexpr int      SPEED_MAX     = 200;
    static constexpr uint32_t SPEED_SYNC_MS = 1500;  // after a wheel change, trust our figure this long
    int                       _speed         = 100;
    uint32_t                  _speed_changed = 0;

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
            if (nvs_get_i32(s_nvs, "contour", &v) == ESP_OK) {
                _contour_mode = v != 0;
            }
        }
    }
    void save_settings() {
        if (_dirty && s_nvs) {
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
        _bytes           = 0;
        _size            = fileInfo.fileSize > 0 ? (uint32_t)fileInfo.fileSize : 0;  // the file chosen on the list
        _g               = GState();
        _box             = Box();
        for (int k = 0; k < HULL_DIRS; ++k) {
            _hull_d[k] = -1e30f;
        }
        _relative = _any_cut = _in_path = false;
        _max_feed_mm                    = 0;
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
            _bytes += raw.size() + 1;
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
        gstate_line_clean(_g, code);  // (already cleaned)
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
        float feed_mm = _g.feed * (_g.inches ? 25.4f : 1.0f);  // F is in the line's units per minute
        if (feed_mm > _max_feed_mm) {
            _max_feed_mm = feed_mm;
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
        speed_reset();  // start at 100%
        route_begin();
        send_some();
    }

    // ── The dot's prediction ───────────────────────────────────────────────
    static Pt work_pos() {
        // myAxes: work position, e4, in the pendant's units
        Pt p { myAxes[0] / 10000.0f, myAxes[1] / 10000.0f };
        if (inInches) {
            p.x *= 25.4f;
            p.y *= 25.4f;
        }
        return p;
    }

    // p projected onto segment a-b: t (0..1) along it; returns the squared distance
    static float project(const Pt& a, const Pt& b, const Pt& p, float& t) {
        float dx = b.x - a.x, dy = b.y - a.y;
        float l2 = dx * dx + dy * dy;
        t        = l2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / l2 : 0;
        t        = t < 0 ? 0 : t > 1 ? 1 : t;
        float qx = a.x + t * dx - p.x, qy = a.y + t * dy - p.y;
        return qx * qx + qy * qy;
    }

    void route_begin() {
        _route.clear();
        _route.reserve(_trace.size() + 2);
        _route.push_back(work_pos());  // the move to the first point starts here
        _route.insert(_route.end(), _trace.begin(), _trace.end());
        _route.push_back(_trace.front());  // closed
        _seg    = 0;
        _rep    = _route.front();
        _rep_ms = millis();
    }

    // A status report: the segment it is on. Searched forward only (so a
    // frame that passes near itself does not jump back), and only as far
    // as the torch could have gone since the last report, plus 5 mm, counted
    // from where it was then (not from the start of its segment: a RECTangle
    // side is longer than that, so the dot never got past the first move)
    void route_report() {
        Pt       p     = work_pos();
        int      n     = (int)_route.size() - 1;  // segments
        int      best  = _seg;
        float    bd    = 1e30f, t;
        uint32_t since = millis() - _rep_ms + PREDICT_LAG_MS;
        float    reach = frame_feed_mm() * SPEED_MAX / 100.0f / 60000.0f * since * 1.5f + 5.0f;  // mm
        float    along = 0;  // route length from the last report's point
        if (_seg < n) {
            float t0;
            project(_route[_seg], _route[_seg + 1], _rep, t0);
            along = -t0 * hypotf(_route[_seg + 1].x - _route[_seg].x, _route[_seg + 1].y - _route[_seg].y);
        }
        for (int k = _seg; k < n && along <= reach; ++k) {
            float d = project(_route[k], _route[k + 1], p, t);
            if (d < bd - 1e-6f) {
                bd   = d;
                best = k;
            }
            along += hypotf(_route[k + 1].x - _route[k].x, _route[k + 1].y - _route[k].y);
        }
        _seg    = best;
        _rep    = p;
        _rep_ms = millis();
    }

    // Where the torch is now, as far as can be told: the last report moved on
    // along the route (while it runs)
    Pt dot_pos() {
        int n = (int)_route.size() - 1;
        if (state != Cycle || _stopping || n < 1 || _seg >= n) {
            return _rep;  // held, stopping or done: as reported
        }
        uint32_t age = millis() - _rep_ms + PREDICT_LAG_MS;
        age          = age > PREDICT_MAX_MS ? PREDICT_MAX_MS : age;
        float d      = frame_feed_mm() * _speed / 100.0f / 60000.0f * age;  // mm
        float t;
        project(_route[_seg], _route[_seg + 1], _rep, t);
        Pt a { _route[_seg].x + t * (_route[_seg + 1].x - _route[_seg].x),
               _route[_seg].y + t * (_route[_seg + 1].y - _route[_seg].y) };
        for (int k = _seg; k < n; ++k) {
            const Pt& b   = _route[k + 1];
            float     rem = hypotf(b.x - a.x, b.y - a.y);
            if (d <= rem) {
                float f = rem > 0 ? d / rem : 0;
                return Pt { a.x + f * (b.x - a.x), a.y + f * (b.y - a.y) };
            }
            d -= rem;
            a = b;
        }
        return a;  // the end of the route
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
            snprintf(buf, sizeof(buf), "G1 X%.*f Y%.*f F%.1f", dp, p.x * sc, dp, p.y * sc, frame_feed_mm() * sc);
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
            // Straight out, as Simulate and Backup do: send_line() first waits
            // for the "ok" to the line before (one line at a time), and from
            // inside ack() it held the whole frame in one call, so the screen
            // was not redrawn until the trace was nearly done
            for (char c : s) {
                fnc_putchar((uint8_t)c);
            }
            fnc_putchar('\n');
            _line_bytes[(_acked + _outstanding) % 8] = len;
            _out_bytes += len;
            ++_outstanding;
            ++_send;
        }
    }

    // Stop sending; the message says why
    void finish(const char* why) {
        speed_reset();  // so a later job is not left at the frame's speed
        _phase       = Phase::Ready;
        _message     = why;
        _outstanding = 0;
        _out_bytes   = 0;
        _stopping    = false;
        request_redisplay();
    }

    // Back to 100%
    void speed_reset() {
        fnc_realtime(FeedOvrReset);
        _speed         = 100;
        _speed_changed = millis();
    }

    // The hand wheel sets the speed while tracing (as on the Simulate screen)
    void change_speed(int delta) {
        int target = _speed + delta * SPEED_STEP;
        target     = target < SPEED_MIN ? SPEED_MIN : target > SPEED_MAX ? SPEED_MAX : target;
        if (target == _speed) {
            return;  // at the end of the range: no effect
        }
        int change = target - _speed;
        int sign   = change < 0 ? -1 : 1;
        int coarse = (change * sign) / 10;
        int fine   = (change * sign) % 10;
        for (int i = 0; i < coarse; ++i) {
            fnc_realtime(sign > 0 ? FeedOvrCoarsePlus : FeedOvrCoarseMinus);
        }
        for (int i = 0; i < fine; ++i) {
            fnc_realtime(sign > 0 ? FeedOvrFinePlus : FeedOvrFineMinus);
        }
        _speed         = target;
        _speed_changed = millis();
        update_button_states();  // the figure in place of the centre button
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
        if (state == Cycle && now - _dot_ms >= DOT_FRAME_MS) {
            _dot_ms = now;
            request_redisplay();  // the dot moves on between reports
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
            finish("");  // done: the feed line again
        }
    }

    void onDROChange() override {
        if (tracing()) {
            route_report();
        }
        if (tracing() && _send >= _total && _outstanding == 0) {
            _idle_seen = state == Idle ? _idle_seen + 1 : 0;
        }
        // FluidNC's own figure, once the wheel has been still a while
        if (tracing() && myFro != _speed && millis() - _speed_changed > SPEED_SYNC_MS) {
            _speed = myFro;
            update_button_states();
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

    // Centre: Rect / Cont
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

    // The hand wheel sets the speed while tracing (nothing otherwise)
    void onEncoder(int delta) override {
        if (tracing()) {
            change_speed(delta);
        }
    }

    ButtonLook buttonLook(int i) override {
        if (i == 0 && tracing()) {
            return ButtonLook::Red;
        }
        if (i == 1 && tracing()) {
            return ButtonLook::Hidden;  // the speed in its place
        }
        if (i == 2 && tracing()) {
            return ButtonLook::Yellow;
        }
        return ButtonLook::Normal;
    }

    // Shown in place of the centre button while it is Hidden
    std::string buttonValue(int i) override { return i == 1 ? std::to_string(_speed) + "%" : ""; }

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
    static constexpr int BOX_X = 8, BOX_Y = 64, BOX_W = 224, BOX_H = 132;  // down to the size line

    std::string length(float mm) {
        char buf[16];
        if (inInches) {
            snprintf(buf, sizeof(buf), "%.2f\"", mm / 25.4f);
        } else {
            snprintf(buf, sizeof(buf), "%.1fmm", mm);
        }
        return buf;
    }

    // The frame feed (100%), mm/min: Frame Speed on Plasma Setup, or with
    // "File" there, the file's highest cutting feed (DEFAULT_FEED_MM if none),
    // at most FRAME_SPEED_MAX_MM (100 in/min) as Frame Speed itself
    float frame_feed_mm() {
        if (frame_speed_mm_min > 0) {
            return (float)frame_speed_mm_min;
        }
        float f = _max_feed_mm > 0 ? _max_feed_mm : DEFAULT_FEED_MM;
        return f > FRAME_SPEED_MAX_MM ? (float)FRAME_SPEED_MAX_MM : f;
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
        if (!tracing()) {
            canvas.fillCircle(X(f[0]), Y(f[0]), 3, GREEN);  // where the frame starts and ends
            return;
        }
        // While tracing the dot follows the torch: the reported position,
        // moved on along the route between reports (dot_pos()), kept inside
        // the box
        Pt  at = dot_pos();
        int dx = X(at), dy = Y(at);
        dx     = dx < BOX_X + 4 ? BOX_X + 4 : dx > BOX_X + BOX_W - 5 ? BOX_X + BOX_W - 5 : dx;
        dy     = dy < BOX_Y + 4 ? BOX_Y + 4 : dy > BOX_Y + BOX_H - 5 ? BOX_Y + BOX_H - 5 : dy;
        canvas.fillCircle(dx, dy, 3, GREEN);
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
        hold_labels = true;  // Hold:0 "Paused", Hold:1 "Stopped" (as Simulate)
        drawStatus();
        hold_labels = false;
        int mid  = BOX_Y + BOX_H / 2;
        int row2 = BOX_Y + BOX_H + 11;  // the size (or a message: Stopped, ...)
        switch (_phase) {
            case Phase::NoFile:
                centered_text("No file chosen", mid, LIGHTGREY, SMALL);
                break;
            case Phase::Reading: {
                // The loading bar, as on the Preview
                canvas.setFont(font[SMALL]);
                auto_text(_name, 120, 96, 224, WHITE, SMALL, middle_center);
                uint32_t pct = _size ? (uint32_t)((uint64_t)_bytes * 100 / _size) : 0;
                drawProgressBar(118, pct > 100 ? 100 : (int)pct);
                centered_text(("Loading: " + std::to_string(_next) + " lines").c_str(), 152, LIGHTGREY, TINY);
                break;
            }
            case Phase::Failed:
                two_lines(_message, mid, RED);
                break;
            default: {
                draw_preview();
                std::string size = length(_box.maxx - _box.minx) + " x " + length(_box.maxy - _box.miny);
                if (_contour_mode && !_contour_is_cut) {
                    size += " (hull)";
                }
                if (!tracing() && !_message.empty()) {
                    centered_text(_message.c_str(), row2, LIGHTGREY, TINY);  // until the next Frame
                } else {
                    centered_text(size.c_str(), row2, WHITE, TINY);
                }
                break;
            }
        }

        const char* left  = tracing() ? "Abort" : _phase == Phase::Reading ? "Cancel" : "Back";
        const char* right = tracing() ? (_stopping ? "" : job_paused() ? "Resume" : "Pause") : can_frame() ? "Run" : "";
        drawButtonLegends(left, right, tracing() ? "Speed" : "", tracing() ? WHITE : ORANGE, tracing() ? YELLOW : GREEN,
                          tracing() ? RED : PURPLE);
        if (_phase == Phase::Ready) {
            drawCentreChoiceLegend("Rect", "Cont", _contour_mode);  // the chosen one boxed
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
