// Copyright (c) 2023 - Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "Menu.h"
#include "System.h"
#include "Drawing.h"

void do_nothing(void* foo) {}

void RoundButton::show(const Point& where) {
    drawOutlinedCircle(where, _radius, _highlighted ? _hl_fill_color : _fill_color, _highlighted ? _hl_outline_color : _outline_color);
    text(name().substr(0, 1), where, _highlighted ? MAROON : WHITE, MEDIUM);
}
// void ImageButton::show(const Point& where) {
//     if (_highlighted) {
//         drawFilledCircle(where, _radius + 3, _disabled ? DARKGREY : _outline_color);
//     } else {
//         drawFilledCircle(where, _radius - 2, _disabled ? DARKGREY : LIGHTGREY);
//     }
//     drawPngFile(_filename, where);
// }

// Optimized v1 (no alpha blending, simpler)
void ImageButton::show(const Point& where) {
    // Selected: an orange ring (white washed out the light blue icons),
    // about 4 px wide round the icon. Only a ring: the black disc inside
    // keeps the icon's own black (transparent) text and lines black.
    if (_highlighted) {
        Point offsetPoint = where;
        offsetPoint.x -= 1;
        offsetPoint.y += 1;
        drawFilledCircle(where, _radius + 4, _disabled ? DARKGREY : HILITE_ORANGE);
        drawFilledCircle(offsetPoint, _radius + 4, _disabled ? DARKGREY : HILITE_ORANGE);
        drawFilledCircle(where, _radius, BLACK);
        drawFilledCircle(offsetPoint, _radius, BLACK);
    }
    //drawFilledCircle(where, _radius - 1, BLACK);

    // A copy is kept while the menu is open (reading the file on every wheel
    // click is too slow) and given back by release() when the menu is left
    // (MenuScene::onExit()). It is filled from the .raw file
    // (tools/png2raw.py), which needs no PNG decoder, as a 16-colour sprite
    // (1.8 KB). Black is transparent.
    // A disabled icon is drawn greyed: its 16 colours turned to dim greys
    // (black stays black, the transparent colour).
    if (_img_cache != nullptr && _cache_grey != _disabled) {
        release();  // enabled or disabled since the copy was made: make it again
    }
    if (_img_cache == nullptr) {
        _img_cache = _no_copy ? nullptr : loadImageSprite(_filename, ICON_WH, ICON_WH);
        if (_img_cache == nullptr) {
            _no_copy = true;  // tried again on the next visit (release())
            // Not enough memory for a copy: draw from the file this time
            drawPngFile(_filename, where);
            return;
        }
        _cache_grey = _disabled;
        if (_disabled && _img_cache->getColorDepth() == 4) {
            auto* pal = _img_cache->getPalette();
            for (int i = 0; pal != nullptr && i < 16; i++) {
                int g = (pal[i].r * 30 + pal[i].g * 59 + pal[i].b * 11) / 100;  // brightness
                g     = g * 45 / 100;                                             // dimmed
                _img_cache->setPaletteColor(i, g, g, g);
            }
        }
    }
    Point tp = where.to_display();
    _img_cache->pushSprite(tp.x - _img_cache->width() / 2, tp.y - _img_cache->height() / 2, (uint32_t)0);
}

void ImageButton::release() {
    _no_copy = false;
    if (_img_cache != nullptr) {
        delete _img_cache;  // frees the sprite buffer too
        _img_cache = nullptr;
    }
}

// v2, with alpha blending, at the cost of 3 sprite buffers, one for each state
// Considering we use a very low color depth (332 or 4 to 8 color per channel...)
// it maybe worth considering a redesign of the dial images to have sharp edges so
// that the v1 approach work and there would be no color innacuracy because of alpha blending
// This approach takes too much memory and causes issues
// void ImageButton::show(const Point& where) {
//     LGFX_Sprite *sprite;
 
//     // We can either do all image cache initially, or dynamically when needed,
//     // doing it initially offer the advantage of constant response time afterward
//     // at the expense of slightly longer initialization time
//     if(_img_cache_highlight == NULL){
//         _img_cache_highlight = new LGFX_Sprite(&canvas);
//         _img_cache_highlight->setColorDepth(canvas.getColorDepth());
//         _img_cache_highlight->createSprite(70,70);
//         _img_cache_highlight->fillCircle(35,35, _radius + 3, _outline_color);
//         drawPngFile(_img_cache_highlight, _filename, 0,0);                
//     }

//     if(_img_cache_disabled == NULL && _highlighted && _disabled){
//         _img_cache_disabled = new LGFX_Sprite(&canvas);
//         _img_cache_disabled->setColorDepth(canvas.getColorDepth());
//         _img_cache_disabled->createSprite(70,70);
//         _img_cache_disabled->fillCircle(35,35, _radius + 3, DARKGREY);
//         drawPngFile(_img_cache_disabled, _filename, 0,0);                
//     }

//     if(_img_cache == NULL)
//     {
//         _img_cache = new LGFX_Sprite(&canvas);
//         _img_cache->setColorDepth(canvas.getColorDepth());
//         _img_cache->createSprite(70,70);
//         drawPngFile(_img_cache, _filename, 0,0);
//     }

//     sprite = _highlighted ? (_disabled ? _img_cache_disabled : _img_cache_highlight) : _img_cache;
//     Point tp = where.to_display();
//     sprite->pushSprite(tp.x-35, tp.y-35, 0);
//     if(_img_cache_disabled != NULL)
//     {
//         delete _img_cache_disabled;
//         _img_cache_disabled = NULL;
//     }

// }


void RectangularButton::show(const Point& where) {
    drawOutlinedRect(where, _width, _height, _highlighted ? BLUE : _outline_color, _bg_color);
    text(_text, where, _text_color, SMALL);
}

void Menu::removeAllItems() {
    for (auto const& item : _items) {
        delete item;
    }
    _items.clear();
    _positions.clear();
    _num_items = 0;
}

void Menu::reDisplay() {
    menuBackground();
    show_items();
    refreshDisplay();
}
void Menu::rotate(int delta) {
    if (_selected != -1) {
        _items[_selected]->unhighlight();
    }

    int previous = _selected;
    do {
        _selected += delta;
        while (_selected < 0) {
            _selected += _num_items;
        }
        while (_selected >= _num_items) {
            _selected -= _num_items;
        }
        if (!_items[_selected]->hidden()) {
            break;
        }
        // If we land on a hidden item, move to the next item in the
        // same direction.
        delta = delta < 0 ? -1 : 1;
    } while (_selected != previous);

    _items[_selected]->highlight();
    reDisplay();
}
