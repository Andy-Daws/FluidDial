// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// G-code modal state and the pierce-height header reader: see GcodeState.h.

#include "GcodeState.h"
#include "PlasmaSettings.h"
#include <cctype>
#include <cstdlib>
#include <cstring>

float pierce_height_mm = 3.8f;  // 0.15"

float gcode_num(const char* p, const char** end) {
    const char* q   = p;
    bool        neg = false;
    if (*q == '+' || *q == '-') {
        neg = *q == '-';
        ++q;
    }
    double v = 0, scale = 1;
    bool   digits = false, point = false;
    for (;; ++q) {
        if (*q >= '0' && *q <= '9') {
            digits = true;
            if (point) {
                scale /= 10;
                v += (*q - '0') * scale;
            } else {
                v = v * 10 + (*q - '0');
            }
        } else if (*q == '.' && !point) {
            point = true;
        } else {
            break;
        }
    }
    if (!digits) {
        *end = p;
        return 0;
    }
    *end = q;
    return (float)(neg ? -v : v);
}

std::string gcode_clean(const std::string& raw) {
    std::string out;
    int         depth = 0;  // inside ( ... )
    for (char c : raw) {
        if (depth) {
            if (c == ')') {
                --depth;
            }
            continue;
        }
        if (c == '(') {
            ++depth;
            continue;
        }
        if (c == ';') {
            break;
        }
        if ((unsigned char)c <= ' ') {
            continue;  // white space, control characters
        }
        out += (char)toupper((unsigned char)c);
    }
    if (!out.empty() && out[0] == '/') {
        out.erase(0, 1);
    }
    if (!out.empty() && (out[0] == '$' || out[0] == '%')) {
        out.clear();
    }
    return out;
}

void gstate_line(GState& s, const std::string& raw) {
    gstate_line_clean(s, gcode_clean(raw));
}

void gstate_line_clean(GState& s, const std::string& code) {
    if (code.empty()) {
        return;
    }
    bool  has[3] = { false, false, false };  // X, Y, Z words
    float val[3] = { 0, 0, 0 };
    bool  g53    = false;
    // Modes set on this line apply to its own axis words, so read them first
    bool  inches = s.inches, absolute = s.absolute;
    const char* p = code.c_str();
    while (*p) {
        char letter = *p++;
        if (!isalpha((unsigned char)letter)) {
            continue;
        }
        const char* end;
        float       v = gcode_num(p, &end);
        if (end == p) {
            continue;  // a letter without a number
        }
        p = end;
        switch (letter) {
            case 'G': {
                int g = (int)(v * 10 + 0.5f);  // G38.2 -> 382
                switch (g) {
                    case 0: s.motion = 0; break;
                    case 10: s.motion = 1; break;
                    case 20: s.motion = 2; break;
                    case 30: s.motion = 3; break;
                    case 170: s.plane = 17; break;
                    case 180: s.plane = 18; break;
                    case 190: s.plane = 19; break;
                    case 200: inches = true; break;
                    case 210: inches = false; break;
                    case 530: g53 = true; break;
                    case 540: case 550: case 560: case 570: case 580: case 590:
                        s.wcs = (uint8_t)(g / 10 - 54);
                        break;
                    case 900: absolute = true; break;
                    case 910: absolute = false; break;
                    default: break;
                }
                break;
            }
            case 'M': {
                int m = (int)(v + 0.5f);
                if (m == 3 || m == 4) {
                    s.torch = (uint8_t)m;
                } else if (m == 5 || m == 2 || m == 30) {
                    s.torch = 5;
                }
                break;
            }
            case 'F': s.feed = v; break;
            case 'S': s.speed = v; break;
            case 'X': has[0] = true; val[0] = v; break;
            case 'Y': has[1] = true; val[1] = v; break;
            case 'Z': has[2] = true; val[2] = v; break;
            default: break;
        }
    }
    s.inches   = inches;
    s.absolute = absolute;
    if (g53) {
        return;  // machine coordinates: not followed
    }
    float  scale  = inches ? 25.4f : 1.0f;
    float* pos[3] = { &s.x, &s.y, &s.z };
    for (int i = 0; i < 3; i++) {
        if (has[i]) {
            *pos[i] = absolute ? val[i] * scale : *pos[i] + val[i] * scale;
        }
    }
}

// ── Header: plasma settings ─────────────────────────────────────────────────
namespace {
    bool h_inches = false;

    // A number setting found in the header
    struct HNum {
        bool  found;
        float value;
        bool  ms;  // followed by "ms"
    };
    HNum h_pierce, h_cut, h_delay;
    int  h_mode = -1;  // TorchSpindle, -1 = none

    // After the key: spaces, '=', ':' or tabs
    const char* skip_sep(const char* p) {
        while (*p == ' ' || *p == '=' || *p == ':' || *p == '\t') {
            ++p;
        }
        return p;
    }

    // "<key> <number>" in the lower-case line: the first one found is kept
    void find_num(const std::string& l, const char* key, HNum& out) {
        size_t at = l.find(key);
        if (at == std::string::npos || out.found) {
            return;
        }
        const char* p = skip_sep(l.c_str() + at + strlen(key));
        char*       end;
        float       v = strtof(p, &end);
        if (end != p && v > 0) {
            out.found = true;
            out.value = v;
            while (*end == ' ') {
                ++end;
            }
            out.ms = end[0] == 'm' && end[1] == 's';
        }
    }

    // Lower-case copy, for matching comments
    std::string lower(const std::string& s) {
        std::string out(s);
        for (auto& c : out) {
            c = (char)tolower((unsigned char)c);
        }
        return out;
    }
}

void header_begin() {
    h_inches = false;
    h_pierce = h_cut = h_delay = HNum { false, 0, false };
    h_mode                     = -1;
    use_saved_plasma_settings();  // a previous program's values don't carry over
}

void header_line(const std::string& raw) {
    std::string l = lower(raw);
    // Units: a comment such as "(Units = inch)", or G20 in the code
    if (l.find("units") != std::string::npos && l.find("inch") != std::string::npos) {
        h_inches = true;
    }
    std::string code = gcode_clean(raw);
    if (code.find("G20") != std::string::npos) {
        h_inches = true;
    }
    find_num(l, "pierce height", h_pierce);
    find_num(l, "cut height", h_cut);
    find_num(l, "torch delay", h_delay);
    find_num(l, "pierce delay", h_delay);
    // "torch mode" followed by a type's name
    size_t at = l.find("torch mode");
    if (at != std::string::npos && h_mode < 0) {
        std::string rest(skip_sep(l.c_str() + at + strlen("torch mode")));
        for (int i = NUM_TORCH_SPINDLES - 1; i >= 0; i--) {  // PlasmaSpindle before the shorter names
            if (rest.rfind(lower(torch_spindle_name((TorchSpindle)i)), 0) == 0) {
                h_mode = i;
                break;
            }
        }
    }
}

void header_apply() {
    use_saved_plasma_settings();
    header_end();
}

void header_end() {
    float scale = h_inches ? 25.4f : 1.0f;
    if (h_pierce.found) {
        pierce_height_mm = h_pierce.value * scale;
    }
    if (h_cut.found) {
        cut_height_mm = h_cut.value * scale;
    }
    if (h_delay.found) {
        torch_delay_s = h_delay.ms ? h_delay.value / 1000.0f : h_delay.value;
    }
    if (h_mode >= 0) {
        torch_spindle = (TorchSpindle)h_mode;
    }
}
