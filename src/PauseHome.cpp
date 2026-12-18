// "Pause Home" position. See PauseHome.h.

#include "PauseHome.h"
#include "e4math.h"
#include "ZSafe.h"  // Z_SAFE_FEED: Z moves at a set feed, not a rapid
#include <string>

pos_t pause_home_x     = 0;
pos_t pause_home_y     = 0;
pos_t pause_home_z     = 0;
bool  pause_home_saved = false;
bool  home_pressed     = false;

static bool pause_home_inches = false;  // units the values were saved in (pendant units)

// Convert a value between mm and inches
static pos_t convert_units(pos_t v, bool from_inches, bool to_inches) {
    if (from_inches == to_inches) {
        return v;
    }
    return to_inches ? e4_mm_to_inch(v) : e4_inch_to_mm(v);
}

void save_pause_home() {
    pause_home_x      = myAxes[0];
    pause_home_y      = myAxes[1];
    pause_home_z      = myAxes[2];
    pause_home_inches = inInches;
    pause_home_saved  = true;
}

// A saved value in FluidNC's current units: the G0 lines have no G20/G21,
// so FluidNC reads them in its own modal units
static pos_t in_current_units(pos_t v) {
    return convert_units(v, pause_home_inches, fncInches);
}

void goto_pause_home() {
    if (!pause_home_saved && !home_pressed) {
        return;
    }
    if (!pause_home_saved) {
        // Home pressed but nothing saved: X 0, Y 0 only, Z untouched
        send_line("G90G0X0Y0");
        return;
    }
    int   decimals = fncInches ? 4 : 3;
    pos_t x        = in_current_units(pause_home_x);
    pos_t y        = in_current_units(pause_home_y);
    pos_t z        = in_current_units(pause_home_z);

    // e4_to_cstr() returns a shared buffer: append each value before the next call
    std::string xy("G90G0X");
    xy += e4_to_cstr(x, decimals);
    xy += "Y";
    xy += e4_to_cstr(y, decimals);
    // Z at the safe feed (G1 ... F), not a G0 rapid. The feed is in
    // FluidNC's current units, like the Z value.
    std::string zl("G90G1Z");
    zl += e4_to_cstr(z, decimals);
    zl += "F";
    zl += e4_to_cstr(z_safe_feed(fncInches), 0);

    // Compare heights in the pendant's units (those of myAxes[])
    if (convert_units(pause_home_z, pause_home_inches, inInches) > myAxes[2]) {  // going up: lift Z first
        send_line(zl.c_str());
        send_line(xy.c_str());
    } else {  // going down (or level): move X/Y first
        send_line(xy.c_str());
        send_line(zl.c_str());
    }
}
