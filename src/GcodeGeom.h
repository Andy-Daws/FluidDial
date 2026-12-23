// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// The XY geometry of G-code cutting moves, for the Framing preview and the
// toolpath shown on Simulate and Run. After FigUI (github.com/figamore/FigUI,
// src/lib/gcodeOutline.ts, GPLv3): only cutting moves (G1 / G2 / G3 that move
// X or Y) count, arcs are sampled every 1.5 mm.

#pragma once
#include "GcodeState.h"
#include <string>
#include <cctype>
#include <cmath>
#include <cstdlib>

namespace geom {
    struct Pt {
        float x, y;
    };

    constexpr float TWO_PI_F    = 6.28318531f;
    constexpr float MOVE_TOL    = 0.001f;  // mm: smaller XY moves are not cuts
    constexpr float ARC_STEP_MM = 1.5f;    // arc sampling (as FigUI)
    constexpr int   ARC_MAX     = 96;

    // The words a frame needs that GState does not keep
    struct Words {
        bool  xy = false, arc = false, r = false, g53 = false;
        float i = 0, j = 0, rv = 0;
    };
    inline Words line_words(const std::string& code) {
        Words       w;
        const char* p = code.c_str();
        while (*p) {
            char c = *p++;
            if (!isalpha((unsigned char)c)) {
                continue;
            }
            const char* e;
            float       v = gcode_num(p, &e);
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
}
