// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Factors for drawing parts of the pendant display

#pragma once
#include "FluidNCModel.h"
#include "Text.h"

class Stripe {
private:
    int       _x;
    int       _width;
    int       _height;
    int       _gap;
protected:
    int       _y;
    fontnum_t _font;
    const int _text_inset = 5;

    int text_left_x() { return _x + _text_inset; }
    int text_center_x() { return _x + _width / 2; }
    int text_right_x() { return _x + _width - _text_inset; }
    int text_middle_y() { return _y + _height / 2 + 2; }
    int widget_left_x() { return _x; }

public:
    Stripe(int x, int y, int width, int height, fontnum_t font, int gap = -1);
    void draw(const char* left, const char* right, bool highlighted, int left_color = WHITE);
    void draw(char left, const char* right, bool highlighted, int left_color = WHITE);
    void draw(const char* center, bool highlighted);
    int  y() { return _y; }
    int  gap() { return _gap > 0 ? _gap : _height + 1; }
    void advance() { _y += gap(); }
};
class LED {
private:
    int _x;
    int _y;
    int _radius;
    int _gap;

public:
    LED(int x, int y, int radius, int gap) : _x(x), _y(y), _radius(radius), _gap(gap) {}
    void draw(bool highlighted);
};

class DRO : public Stripe {
public:
    DRO(int x, int y, int width, int height, fontnum_t font = MEDIUM_MONO, int gap = -1)
        : Stripe(x, y, width, height, font, gap) {}
    void draw(int axis, bool highlight);
    void draw(int axis, int hl_digit, bool highlight);
    void drawHoming(int axis, bool highlight, bool homed);
};

// draw stuff
// Routines that take Point as an argument work in a coordinate
// space where 0,0 is at the center of the display and +Y is up

LGFX_Sprite* createPngBackground(const char* filename);

void drawBackground(LGFX_Sprite* sprite);
void drawBackground(int color);
// jog_as_idle: draw the Jog state as Idle, so hand-wheel jogging (which flips
// the state between Idle and Jog) does not make the status box flicker
void drawStatus(bool jog_as_idle = false);
void drawStatusTiny(int y);
void drawStatusSmall(int y);
// Job % bar across the screen, y = top; percent < 0: FluidNC's SD job %
void drawProgressBar(int y, int percent = -1);
void drawRunningCode(int y);  // 5 rows of the running G-code, current one highlighted, y = top
// The 5 code rows from any source: line(i) gives line i of n, cur is the
// current one (highlighted); after_last, if not null, is shown after line n-1
void drawCodeRows(int y, int cur, int n, std::string (*line)(int), const char* after_last);
void drawStatusBox(LGFX_Sprite& dst, int x, int y, int width, int height, fontnum_t stateFont, fontnum_t linkFont);

void drawFilledCircle(int x, int y, int radius, int fillcolor);
void drawFilledCircle(Point xy, int radius, int fillcolor);

void drawCircle(int x, int y, int radius, int thickness, int outlinecolor);
void drawCircle(Point xy, int radius, int thickness, int outlinecolor);

void drawOutlinedCircle(int x, int y, int radius, int fillcolor, int outlinecolor);
void drawOutlinedCircle(Point xy, int radius, int fillcolor, int outlinecolor);

void drawRect(int x, int y, int width, int height, int radius, int bgcolor);
void drawRect(Point xy, int width, int height, int radius, int bgcolor);
void drawRect(Point xy, Point wh, int radius, int bgcolor);

void drawOutlinedRect(int x, int y, int width, int height, int bgcolor, int outlinecolor);
void drawOutlinedRect(Point xy, int width, int height, int bgcolor, int outlinecolor);

// centreColor: colour of the centre legend (ORANGE, or BUTTON_BLUE where the
// centre button is drawn blue)
void drawButtonLegends(const char* purple, const char* green, const char* orange, int centreColor = ORANGE, int greenColor = GREEN, int purpleColor = PURPLE);
// Legends as last drawn by the current scene, for the hand-wheel button mode:
// button_has_legend(i) is true when on-screen button i (0 purple, 1 orange,
// 2 green) has a label, or when the scene draws no legends at all.
void reset_button_legends();
bool button_has_legend(int i);
// Centre (orange) legend made of two choices, "left / right", with a box
// drawn around the selected one (e.g. "mm / in" with the current units boxed).
// Call after drawButtonLegends() with an empty centre legend.
void drawCentreChoiceLegend(const char* left, const char* right, bool right_selected, int color = ORANGE);
void drawMenuTitle(const char* name);

void drawPngFile(const char* filename, Point xy);
void drawPngBackground(const char* filename);

void drawSignalBars(int x0, int y_bot);

void drawBatteryLevel(int x0, int y_bot);
int  battery_icon();  // which look the battery icon has now; -1 = not shown

void refreshDisplay();

void drawError();

extern Point sprite_offset;
