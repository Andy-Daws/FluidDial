// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// See Toolpath.h

#include "Toolpath.h"
#include "GcodeGeom.h"
#include "Drawing.h"
#include "FluidNCModel.h"
#include <vector>
#include <cstdint>
#include <climits>

using namespace geom;

namespace {
    struct P16 {
        int16_t x, y;
    };
    constexpr int16_t PEN_UP = INT16_MIN;  // x of a marker: the next point starts a new run of cuts
    constexpr float   UNIT   = 0.25f;      // mm per step

    std::string      s_path;
    std::vector<P16> s_pts;
    GState           s_g;
    Box              s_box;  // of the cutting moves, mm
    float            s_thin   = 0.5f;  // mm between kept points
    bool             s_in_run = false;
    bool             s_full   = false;  // could not be thinned further: no more points

    int16_t q(float v) {
        float s = v / UNIT;
        s       = s > 32767 ? 32767 : s < -32767 ? -32767 : s;
        return (int16_t)lroundf(s);
    }

    // Every other point of each run dropped (a run's first and last kept)
    void thin_out() {
        size_t k = 0, n = s_pts.size();
        int    run_i = 0;
        for (size_t i = 0; i < n; ++i) {
            const P16& p    = s_pts[i];
            bool       mark = p.x == PEN_UP;
            bool       last = i + 1 == n || s_pts[i + 1].x == PEN_UP;
            if (mark || run_i % 2 == 0 || last) {
                s_pts[k++] = p;
            }
            run_i = mark ? 0 : run_i + 1;
        }
        if (k >= n) {
            s_full = true;  // only markers and run ends left
        }
        s_pts.resize(k);
        s_thin *= 2;
    }

    void push(const P16& p) {
        if (s_full) {
            return;
        }
        if (s_pts.capacity() == 0) {
            s_pts.reserve(256);
        }
        s_pts.push_back(p);
        if ((int)s_pts.size() > TOOLPATH_MAX) {
            thin_out();
        }
    }

    void add_point(const Pt& p, bool new_run) {
        s_box.add(p);
        P16 v { q(p.x), q(p.y) };
        if (new_run) {
            push(P16 { PEN_UP, 0 });
            push(v);
            return;
        }
        const P16& b = s_pts.back();
        if (b.x != PEN_UP && hypotf((v.x - b.x) * UNIT, (v.y - b.y) * UNIT) < s_thin) {
            return;
        }
        push(v);
    }
}

void toolpath_clear() {
    std::vector<P16>().swap(s_pts);
    s_path.clear();
    s_g      = GState();
    s_box    = Box();
    s_thin   = 0.5f;
    s_in_run = false;
    s_full   = false;
}

void toolpath_begin(const std::string& path) {
    toolpath_clear();
    s_path = path;
}

bool toolpath_matches(const std::string& path) {
    return !s_path.empty() && s_path == path;
}

bool toolpath_any() {
    return s_box.any;
}

void toolpath_add(const std::string& raw) {
    if (s_path.empty()) {
        return;
    }
    std::string code = gcode_clean(raw);
    if (code.empty()) {
        return;
    }
    GState a = s_g;
    gstate_line_clean(s_g, code);
    toolpath_step(a, s_g, code);
}

void toolpath_step(const GState& a, const GState& b, const std::string& code) {
    if (s_path.empty() || code.empty()) {
        return;
    }
    Words w   = line_words(code);
    Pt    pts[ARC_MAX + 1];
    int   n   = 0;
    bool  cut = cut_points(a, b, w, [&](const Pt& p) {
        if (n <= ARC_MAX) {
            pts[n++] = p;
        }
    });
    if (!cut) {
        if (fabsf(b.x - a.x) > MOVE_TOL || fabsf(b.y - a.y) > MOVE_TOL) {
            s_in_run = false;  // moved without cutting
        }
        return;
    }
    if (!s_in_run) {
        add_point(Pt { a.x, a.y }, true);  // where the cut starts
        s_in_run = true;
    }
    for (int k = 0; k < n; ++k) {
        add_point(pts[k], false);
    }
}

void drawToolpath(int x, int y, int w, int h, int colour, bool dot) {
    canvas.drawRoundRect(x, y, w, h, 4, DARKGREY);
    if (!s_box.any) {
        return;
    }
    float bw = s_box.maxx - s_box.minx, bh = s_box.maxy - s_box.miny;
    float sx = bw > 0 ? (w - 16) / bw : 1e9f;
    float sy = bh > 0 ? (h - 16) / bh : 1e9f;
    float s  = sx < sy ? sx : sy;
    if (s > 1e8f) {
        s = 1;
    }
    int   ox = x + w / 2, oy = y + h / 2;
    float cx = (s_box.minx + s_box.maxx) / 2, cy = (s_box.miny + s_box.maxy) / 2;
    auto  X  = [&](float mx) { return ox + (int)lroundf((mx - cx) * s); };
    auto  Y  = [&](float my) { return oy - (int)lroundf((my - cy) * s); };  // Y up
    bool  have = false;
    int   px = 0, py = 0;
    for (const P16& p : s_pts) {
        if (p.x == PEN_UP) {
            have = false;
            continue;
        }
        int nx = X(p.x * UNIT), ny = Y(p.y * UNIT);
        if (have) {
            canvas.drawLine(px, py, nx, ny, colour);
        }
        px = nx, py = ny, have = true;
    }
    if (!dot) {
        return;
    }
    // The torch: the work position from the status reports (myAxes: e4, in
    // the pendant's units), kept inside the box
    float mx = myAxes[0] / 10000.0f, my = myAxes[1] / 10000.0f;
    if (inInches) {
        mx *= 25.4f;
        my *= 25.4f;
    }
    int dx = X(mx), dy = Y(my);
    dx     = dx < x + 4 ? x + 4 : dx > x + w - 5 ? x + w - 5 : dx;
    dy     = dy < y + 4 ? y + 4 : dy > y + h - 5 ? y + h - 5 : dy;
    canvas.fillCircle(dx, dy, 3, GREEN);
}
