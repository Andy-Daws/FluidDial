// "Pause Home" position. See PauseHome.h.

#include "PauseHome.h"
#include "e4math.h"
#include <string>

pos_t pause_home_x     = 0;
pos_t pause_home_y     = 0;
pos_t pause_home_z     = 0;
bool  pause_home_saved = false;
bool  home_pressed     = false;

static bool pause_home_inches = false;  // units the values were saved in

void save_pause_home() {
    pause_home_x      = myAxes[0];
    pause_home_y      = myAxes[1];
    pause_home_z      = myAxes[2];
    pause_home_inches = inInches;
    pause_home_saved  = true;
}

// A saved value in the machine's current units
static pos_t in_current_units(pos_t v) {
    if (pause_home_inches == inInches) {
        return v;
    }
    return inInches ? e4_mm_to_inch(v) : e4_inch_to_mm(v);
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
    int   decimals = inInches ? 4 : 3;
    pos_t x        = in_current_units(pause_home_x);
    pos_t y        = in_current_units(pause_home_y);
    pos_t z        = in_current_units(pause_home_z);

    // e4_to_cstr() returns a shared buffer: append each value before the next call
    std::string xy("G90G0X");
    xy += e4_to_cstr(x, decimals);
    xy += "Y";
    xy += e4_to_cstr(y, decimals);
    std::string zl("G90G0Z");
    zl += e4_to_cstr(z, decimals);

    if (z > myAxes[2]) {  // going up: lift Z first
        send_line(zl.c_str());
        send_line(xy.c_str());
    } else {  // going down (or level): move X/Y first
        send_line(xy.c_str());
        send_line(zl.c_str());
    }
}
