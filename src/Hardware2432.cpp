// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// System interface routines for the Arduino framework

#include "System.h"

#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#include <driver/i2c.h>
#include <driver/rtc_io.h>  // red-button wake from deep sleep

#include "Hardware2432.hpp"
#include "Drawing.h"
#include "BatteryAlarm.h"
#include "NVS.h"
#include "Scene.h"
#ifdef S3_PENDANT
#    include "Backup.h"
#    include "BrightnessScene.h"
#    include "DryRun.h"
#    include "FluidNCModel.h"
#    include "Framing.h"
#    include "Settings.h"
#endif

#include <driver/uart.h>
#include "hal/uart_hal.h"

#include "Transport.h"

#ifdef S3_PENDANT
#    include "s3/SleepS3.h"
#    include "FluidNCModel.h"
#    include "s3/HardwareS3.h"  // this file's CYD set-up is replaced by src/s3/
#    include <esp_wifi.h>
#endif

#ifndef CYD_BATTERY_ADC_PIN
#    define CYD_BATTERY_ADC_PIN GPIO_NUM_39
#endif
#ifndef CYD_BATTERY_ADC_MULTIPLIER_NUM
#    define CYD_BATTERY_ADC_MULTIPLIER_NUM 1534
#endif
#ifndef CYD_BATTERY_ADC_MULTIPLIER_DEN
#    define CYD_BATTERY_ADC_MULTIPLIER_DEN 1000
#endif

m5::Touch_Class  xtouch;
m5::Touch_Class& touch = xtouch;

#ifndef S3_PENDANT
static uint32_t read_panel_reg(lgfx::IBus* bus, int32_t pin_cs, uint_fast16_t cmd, uint8_t dummy_bits, uint8_t real_reads) {
    size_t        dlen     = 8;
    uint_fast16_t read_cmd = cmd;

    lgfx::pinMode(pin_cs, lgfx::pin_mode_t::output);

    bus->beginTransaction();

    // Dummy clocks with CS- high in hopes of clearing out any junk
    // It is unclear whether this is necessary, but it probably doesn't hurt
    lgfx::gpio_hi(pin_cs);
    bus->writeCommand(0, dlen);
    bus->wait();

    // printf("cmd:%02x", read_cmd);
    lgfx::gpio_lo(pin_cs);
    bus->writeCommand(read_cmd, dlen);
    bus->beginRead(dummy_bits);
    uint32_t res = 0;
    for (size_t i = 0; i < real_reads; ++i) {
        auto data = bus->readData(dlen);
        // printf(" %02x", data);
        res += ((data >> (dlen - 8)) & 0xFF) << (i * 8);
    }
    bus->endTransaction();
    lgfx::gpio_hi(pin_cs);

    // printf(" res %08x\n", (unsigned int)res);
    return res;
}

#endif  // !S3_PENDANT

// xdisplay is an instance of the concrete wrapper class "LGFX" with knowledge
// of various details of the panel and touch
LGFX_Device  xdisplay;
LGFX_Device& display = xdisplay;

LGFX_Sprite canvas(&display);

#ifndef S3_PENDANT
uint8_t base_rotation = 2;

// Turn the whole screen (display and touch together) 180 degrees, to suit
// how the CYD is mounted in the pendant. Applied on top of the per-panel
// base rotation below, so it works whatever layout is saved in NVS.
// LovyanGFX already turns touch with the panel, so the touch configs XOR
// rotate_180 back out of base_rotation (flipping both rotates taps twice).
// TO REVERSE: set this to 0, or add -DDISPLAY_ROTATE_180=0 to build_flags.
#ifndef DISPLAY_ROTATE_180
#    define DISPLAY_ROTATE_180 1
#endif
static constexpr uint8_t rotate_180 = DISPLAY_ROTATE_180 ? 2 : 0;

lgfx::Bus_SPI bus;
static void   init_bus() {
      auto cfg       = bus.config();
      cfg.freq_write = 55000000;
      cfg.freq_read  = 16000000;
      cfg.use_lock   = true;

      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.spi_host    = HSPI_HOST;
      cfg.pin_mosi    = GPIO_NUM_13;
      cfg.pin_miso    = GPIO_NUM_12;
      cfg.pin_sclk    = GPIO_NUM_14;
      cfg.pin_dc      = GPIO_NUM_2;
      cfg.spi_mode    = 0;
      cfg.spi_3wire   = false;

      bus.config(cfg);
      bus.init();
}

lgfx::Light_PWM light;

void init_light() {
    auto cfg        = light.config();
    cfg.pin_bl      = GPIO_NUM_21;
    cfg.freq        = 12000;
    cfg.pwm_channel = 7;
    cfg.offset      = 0;
    cfg.invert      = false;
    light.config(cfg);
}

void setBacklightPin(uint8_t pinnum) {
    auto cfg   = light.config();
    cfg.pin_bl = pinnum;
    light.config(cfg);
    light.init(255);
}

lgfx::Panel_ST7789  _panel_st7789;
lgfx::Panel_ILI9341 _panel_ili9341;

static void init_panel_st7789() {
    base_rotation = 0 ^ rotate_180;

    auto& p = _panel_st7789;
    p.bus(&bus);

    auto cfg            = p.config();
    cfg.pin_cs          = GPIO_NUM_15;
    cfg.offset_rotation = base_rotation;
    cfg.bus_shared      = false;
    p.config(cfg);

    p.light(&light);

    display.setPanel(&p);
}

static void init_panel_ili9341() {
    base_rotation = 2 ^ rotate_180;

    auto& p = _panel_ili9341;
    p.bus(&bus);

    auto cfg            = p.config();
    cfg.pin_cs          = GPIO_NUM_15;
    cfg.offset_rotation = base_rotation;
    cfg.bus_shared      = false;
    p.config(cfg);

    p.light(&light);

    display.setPanel(&p);
}
#endif  // !S3_PENDANT

// Hard-wired push buttons, named by their physical cap colour:
// red = left, blue = centre, yellow = right. (The on-screen buttons are
// purple / orange / green: onPurpleButtonPress = left, onDialButtonPress =
// centre, onGreenButtonPress = right.)
int red_button_pin    = -1;  // red, left
int centre_button_pin = -1;  // blue, centre
int yellow_button_pin = -1;  // yellow, right
// Rotary (hand wheel) push button. Set up on capacitive CYDs with
// CYD_BUTTONS only; not read anywhere yet. GPIO35 has no internal pull-up:
// wire the switch to GND with an external ~10k pull-up to 3.3V.
int rotary_button_pin = -1;

int enc_a, enc_b;

#ifndef S3_PENDANT

lgfx::Touch_CST816S _touch_cst816s;

void init_capacitive_cyd() {
    {
        auto cfg            = _touch_cst816s.config();
        cfg.i2c_port        = I2C_NUM_0;
        cfg.pin_sda         = GPIO_NUM_33;
        cfg.pin_scl         = GPIO_NUM_32;
        cfg.pin_rst         = GPIO_NUM_25;
        cfg.pin_int         = -1;
        cfg.offset_rotation = base_rotation ^ rotate_180;  // touch follows the panel already: undo the 180 here
        cfg.freq            = 400000;
        cfg.x_max           = 240;
        cfg.y_max           = 320;
        _touch_cst816s.config(cfg);
        display.getPanel()->setTouch(&_touch_cst816s);
        display.getPanel()->initTouch();
    }
    setBacklightPin(GPIO_NUM_27);

    analogSetPinAttenuation(CYD_BATTERY_ADC_PIN, ADC_11db);

    enc_a = GPIO_NUM_22;
    enc_b = GPIO_NUM_21;
    rotary_button_pin = GPIO_NUM_35;
    pinMode(rotary_button_pin, INPUT);  // Pullup does not work on GPIO35

    red_button_pin    = GPIO_NUM_4;   // red, left: RGB LED Red
    centre_button_pin = GPIO_NUM_17;  // blue, centre: RGB LED Blue
    yellow_button_pin = GPIO_NUM_16;  // yellow, right: RGB LED Green
    // deep_sleep() hands GPIO4 to the RTC controller as the wake source and
    // nothing hands it back: release it so pinMode works after a wake.
    rtc_gpio_deinit(GPIO_NUM_4);
    pinMode(red_button_pin, INPUT_PULLUP);
    pinMode(centre_button_pin, INPUT_PULLUP);
    pinMode(yellow_button_pin, INPUT_PULLUP);
}

lgfx::Touch_XPT2046 _touch_xpt2046;

void init_resistive_cyd() {
    {
        auto cfg            = _touch_xpt2046.config();
        cfg.x_min           = 300;
        cfg.x_max           = 3900;
        cfg.y_min           = 3700;
        cfg.y_max           = 200;
        cfg.pin_int         = -1;
        cfg.bus_shared      = false;
        cfg.spi_host        = -1;  // -1:use software SPI for XPT2046
        cfg.pin_sclk        = GPIO_NUM_25;
        cfg.pin_mosi        = GPIO_NUM_32;
        cfg.pin_miso        = GPIO_NUM_39;
        cfg.pin_cs          = GPIO_NUM_33;
        cfg.offset_rotation = base_rotation ^ 2 ^ rotate_180;  // touch follows the panel already: undo the 180 here
        _touch_xpt2046.config(cfg);
        display.getPanel()->setTouch(&_touch_xpt2046);
        display.getPanel()->initTouch();
    }

    setBacklightPin(GPIO_NUM_21);

    enc_a = GPIO_NUM_22;
    enc_b = GPIO_NUM_27;
    red_button_pin    = GPIO_NUM_4;   // red, left: RGB LED Red
    centre_button_pin = GPIO_NUM_17;  // blue, centre: RGB LED Blue
    yellow_button_pin = GPIO_NUM_16;  // yellow, right: RGB LED Green
    // deep_sleep() hands GPIO4 to the RTC controller as the wake source and
    // nothing hands it back: release it so pinMode works after a wake.
    rtc_gpio_deinit(GPIO_NUM_4);
    pinMode(red_button_pin, INPUT_PULLUP);
    pinMode(centre_button_pin, INPUT_PULLUP);
    pinMode(yellow_button_pin, INPUT_PULLUP);
}

#endif  // !S3_PENDANT

bool round_display = false;

const int n_buttons      = 3;
const int button_w       = 80;
const int button_h       = 80;
const int button_half_wh = button_w / 2;
const int sprite_wh      = 240;
Point     button_wh(button_w, button_h);

int button_colors[] = { PURPLE, YELLOW, GREEN };
class Layout {
private:
    int _rotation;

public:
    Point buttonsXY;
    Point buttonsWidth;
    Point buttonsHeight;
    Point buttonsWH;
    Point spritePosition;
    Layout(int rotation, Point spritePosition, Point firstButtonPosition) :
        _rotation(rotation), spritePosition(spritePosition), buttonsXY(firstButtonPosition) {
        if (_rotation & 1) {  // Vertical
            buttonsWH = { button_w, sprite_wh };
        } else {
            buttonsWH = { sprite_wh, button_h };
        }
    }
    Point buttonOffset(int n) { return (_rotation & 1) ? Point(0, n * button_h) : Point(n * button_w, 0); }

    int rotation() { return _rotation; }
};

// clang-format off
Layout layouts[] = {
// rotation  sprite_XY        button0_XY
    { 0,      { 0, 0 },        { 0, sprite_wh } }, // Buttons below
    { 0,      { 0, button_h }, { 0, 0 }         }, // Buttons above
    { 1,      { 0, 0 },        { sprite_wh, 0 } }, // Buttons right
    { 1,      { button_w, 0 }, { 0, 0 }         }, // Buttons left
    { 2,      { 0, 0 },        { 0, sprite_wh } }, // Buttons below
    { 2,      { 0, button_h }, { 0, 0 }         }, // Buttons above
    { 3,      { button_w, 0 }, { 0, 0 }         }, // Buttons left
    { 3,      { 0, 0 },        { sprite_wh, 0 } }, // Buttons right
};
int num_layouts = sizeof(layouts)/sizeof(layouts[0]);
// clang-format on

Layout* layout;
int32_t layout_num = 0;

Point sprite_offset;
void  set_layout(int n) {
     layout = &layouts[n];
     display.setRotation(layout->rotation());
     sprite_offset = layout->spritePosition;
}

nvs_handle_t hw_nvs;

int32_t display_num = 0;

#ifndef S3_PENDANT
bool try_touch(const char* message) {
    dbg_printf("Trying %s\n", message);
    display.fillRect(0, 0, display.width(), display.height(), WHITE);
    display.setFont(&fonts::FreeSansBold18pt7b);
    display.setTextDatum(middle_center);
    display.setTextColor(BLACK);
    display.drawString(message, display.width() / 2, 30);
    display.drawString("Tap", display.width() / 2, 100);
    display.drawString("the", display.width() / 2, 140);
    display.drawString("Screen", display.width() / 2, 180);
    uint32_t timeout = millis() + 2000;
    touch.begin(&display);
    while (millis() < timeout) {
        lgfx::touch_point_t t;
        if (display.getTouch(&t, 1)) {
            dbg_printf("Touched\n");
            return true;
        }
        delay(50);
    }
    return false;
}

int try_touch_chips() {
    // Initially turn on both backlight possibilities to light up the screen
    pinMode(21, OUTPUT);
    digitalWrite(21, 1);
    pinMode(27, OUTPUT);
    digitalWrite(27, 1);

    while (true) {
        init_capacitive_cyd();
        if (try_touch("Capacitive -")) {
            return 2;
        }
        init_resistive_cyd();
        if (try_touch("Resistive -")) {
            return 1;
        }
    }
}
void choose_board() {
    uint32_t timeout = millis() + 1000;
    pinMode(0, INPUT);
    while (millis() < timeout) {
        if (digitalRead(0) == 0) {
            nvs_set_i32(hw_nvs, "display", 0);
            nvs_set_i32(hw_nvs, "layout", 0);
            break;
        }
        delay(50);
    }

    nvs_get_i32(hw_nvs, "display", &display_num);

    switch (display_num) {
        case 0:
            display_num = try_touch_chips();
            nvs_set_i32(hw_nvs, "display", display_num);
            esp_restart();
            break;
        case 1:
            init_resistive_cyd();
            break;
        case 2:
            init_capacitive_cyd();
            break;
    }
}

#endif  // !S3_PENDANT

void initButton(int n) {
    (void)n;
}

void initLockedButton() {
}

static void initButtons() {
    // On-screen buttons
    for (int i = 0; i < 3; i++) {
        initButton(i);
    }
    // Greyed-out button (ButtonLook::Blanked)
    initLockedButton();
}

void init_hardware() {
    hw_nvs = nvs_init("hardware");

#ifdef S3_PENDANT
    Serial.begin(115200);
    // Debug output must not wait for a computer. Not 0: the core then counts
    // its tries down past 0 and waits for ever once the buffer is full
    Serial.setTxTimeoutMs(1);
    s3_check_wake();           // may go straight back to sleep
    if (!s3_init_display(display)) {
        dbg_println("No display");
    }
    enc_a             = S3_ENC_A;
    enc_b             = S3_ENC_B;
    red_button_pin    = S3_RED_BTN;
    centre_button_pin = S3_BLUE_BTN;
    yellow_button_pin = S3_YELLOW_BTN;
    rotary_button_pin = S3_ROTARY_BTN;
    for (int pin : { red_button_pin, centre_button_pin, yellow_button_pin, rotary_button_pin, S3_BOOT_BTN }) {
        pinMode(pin, INPUT_PULLUP);
    }
#else
    init_light();
    init_bus();
    // or ... 0x04, 1, 3) == 0x0
    if (read_panel_reg(&bus, GPIO_NUM_15, 0xda, 0, 1) == 0x0) {
        dbg_printf("ILI9341 panel\n");
        init_panel_ili9341();
    } else {
        dbg_printf("ST7789 panel\n");
        init_panel_st7789();
    }
    display.init();

    choose_board();
#endif

    nvs_get_i32(hw_nvs, "layout", &layout_num);

    set_layout(layout_num);

    touch.begin(&display);

    init_encoder(enc_a, enc_b);
    if (transport_is_uart()) {
        init_fnc_uart(FNC_UART_NUM, PND_TX_FNC_RX_PIN, PND_RX_FNC_TX_PIN);
    }

    touch.setFlickThresh(10);

#ifdef LED_DEBUG
    // RGB LED pins
    pinMode(4, OUTPUT);   // Red
    pinMode(16, OUTPUT);  // Green
    pinMode(17, OUTPUT);  // Blue
#endif
}

void reinit_fnc_uart() {
    init_fnc_uart(FNC_UART_NUM, PND_TX_FNC_RX_PIN, PND_RX_FNC_TX_PIN);
}

// How button i is drawn: as the scene asks; a button the scene leaves
// unlabelled does nothing, so it is blanked (greyed, no image), the same on
// every screen
static Scene::ButtonLook button_look(int i) {
    Scene::ButtonLook look = current_scene ? current_scene->buttonLook(i) : Scene::ButtonLook::Normal;
    if (look != Scene::ButtonLook::Hidden && !button_has_legend(i)) {
        return Scene::ButtonLook::Blanked;
    }
    return look;
}
static int         drawn_looks[n_buttons] = { -1, -1, -1 };  // as last drawn; -1 = not drawn yet
static std::string drawn_values[n_buttons];                 // Hidden buttons' text as last drawn
static int drawn_focus             = -1;                // button_focus() as last drawn

// Draws button i with its top left corner at (at) of dst
static void draw_button(LovyanGFX& dst, Point at, int i, Scene::ButtonLook look, bool focused) {
    bool show = !current_scene || current_scene->showButtons();
    dst.fillRect(at.x, at.y, button_w, button_h, BLACK);
    drawn_values[i].clear();
    if (show && look == Scene::ButtonLook::Hidden) {
        // No button: the scene's value in its place
        drawn_values[i] = current_scene ? current_scene->buttonValue(i) : "";
        extern const GFXfont* font[];  // Text.cpp
        // Largest font that fits the button's space: MEDIUM is too wide
        // for "100%", whose "%" was cut off by the next button's box
        static constexpr int VALUE_MARGIN = 4;
        fontnum_t            fn           = MEDIUM;
        dst.setFont(font[fn]);
        for (fontnum_t smaller : { SMALL, TINY }) {
            if (dst.textWidth(drawn_values[i].c_str()) <= button_w - VALUE_MARGIN) {
                break;
            }
            fn = smaller;
            dst.setFont(font[fn]);
        }
        dst.setTextColor(WHITE, BLACK);
        dst.setTextDatum(middle_center);
        dst.drawString(drawn_values[i].c_str(), at.x + button_half_wh, at.y + button_half_wh);
        return;
    }
    if (show) {
        int fill = look == Scene::ButtonLook::Blanked  ? DARKGREY
                   : look == Scene::ButtonLook::Blue   ? BUTTON_BLUE
                   : look == Scene::ButtonLook::Red    ? RED
                   : look == Scene::ButtonLook::Green  ? GREEN
                   : look == Scene::ButtonLook::Yellow ? YELLOW
                   : look == Scene::ButtonLook::Orange ? ORANGE
                                                       : button_colors[i];
        dst.fillCircle(at.x + button_half_wh, at.y + button_half_wh, 28, fill);
        if (look != Scene::ButtonLook::Blanked) {
            const char* filename = look == Scene::ButtonLook::Blue     ? "/blue_button.png"
                                   : look == Scene::ButtonLook::Red    ? "/red_button.png"
                                   : look == Scene::ButtonLook::Green  ? "/green_button.png"
                                   : look == Scene::ButtonLook::Yellow ? "/yellow_button.png"
                                   : look == Scene::ButtonLook::Orange ? "/orange_button.png"
                                   : (i == 0)                          ? "/purple_button.png"
                                   : (i == 1)                          ? "/orange_button.png"
                                                                       : "/green_button.png";
            // The .raw copy (tools/png2raw.py) needs no PNG decoder and
            // its ~43 KB of heap; opaque, as the image covers the fill
            // circle and its soft edge lies on the black outside it
            mem_mark("other");
            if (!drawRawFile(&dst, filename, at.x + 10, at.y + 10, false, false)) {
                dst.drawPngFile(LittleFS, filename, at.x + 10, at.y + 10, 60, 60, 0, 0, 0.0f, 0.0f, datum_t::top_left);
            }
            mem_mark(filename);
        }
        // Hand-wheel button mode: white ring around the button a push will press
        if (focused && look != Scene::ButtonLook::Blanked) {
            for (int r = 34; r <= 37; r++) {
                dst.drawCircle(at.x + button_half_wh, at.y + button_half_wh, r, WHITE);
            }
        }
    }
}

// Draws the buttons whose bit is set in mask. Each is made up in a sprite and
// copied to the screen in one go: drawn directly, the blanked square and then
// the image coming in from LittleFS a few rows at a time are seen as a flicker.
static void draw_buttons(uint32_t mask) {
    // 12.8 KB, only while drawing; not when that would leave the radio short
    static constexpr size_t MIN_FREE_BLOCK = 24 * 1024;
    LGFX_Sprite             box(&display);
    box.setColorDepth(16);
    bool buffered = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) >= MIN_FREE_BLOCK && box.createSprite(button_w, button_h);

    drawn_focus = button_focus();
    for (int i = 0; i < n_buttons; i++) {
        if (!(mask & (1u << i))) {
            continue;
        }
        Point             position = layout->buttonsXY + layout->buttonOffset(i);
        Scene::ButtonLook look     = button_look(i);
        drawn_looks[i]             = (int)look;
        if (buffered) {
            draw_button(box, Point(0, 0), i, look, i == drawn_focus);
        }
        display.startWrite();
        if (buffered) {
            box.pushSprite(position.x, position.y);
        } else {
            draw_button(display, position, i, look, i == drawn_focus);
        }
        display.endWrite();
    }
}

void redrawButtons() {
    draw_buttons((1u << n_buttons) - 1);
}

void invalidateButtons() {
    for (int& look : drawn_looks) {
        look = -1;
    }
}

void update_button_states() {
    if (!current_scene || !current_scene->showButtons()) {
        return;
    }
    int      focus = button_focus();
    uint32_t mask  = 0;
    for (int i = 0; i < n_buttons; i++) {
        Scene::ButtonLook look = button_look(i);
        if ((int)look != drawn_looks[i] || (i == focus) != (i == drawn_focus) ||
            (look == Scene::ButtonLook::Hidden && current_scene->buttonValue(i) != drawn_values[i])) {
            mask |= 1u << i;
        }
    }
    if (mask) {
        draw_buttons(mask);
    }
}

// Home screen status: the state box sits in the blank button strip, centred
// both ways, 1.5x the size of the in-menu box (90x25 -> 135x38, SMALL ->
// MEDIUM font). Drawn into its own small sprite so it updates without flicker.
bool drawStatusInButtonStrip() {
    if (!current_scene || current_scene->showButtons()) {
        return false;  // strip is in use by the on-screen buttons
    }
    static constexpr int box_w = 135;
    static constexpr int box_h = 38;
    static LGFX_Sprite   box(&display);
    if (box.width() != box_w) {
        box.setColorDepth(canvas.getColorDepth());
        box.createSprite(box_w, box_h);
    }
    box.fillSprite(BLACK);
    drawStatusBox(box, 0, 0, box_w, box_h, MEDIUM, SMALL);
    Point xy = layout->buttonsXY + Point((layout->buttonsWH.x - box_w) / 2, (layout->buttonsWH.y - box_h) / 2);
    display.startWrite();
    box.pushSprite(xy.x, xy.y);
    display.endWrite();
    return true;
}

extern const char* git_info;

void show_logo() {
    display.clear();
    display.drawPngFile(
        LittleFS, "/fluid_dial.png", sprite_offset.x, sprite_offset.y, sprite_wh, sprite_wh, 0, 0, 0.0f, 0.0f, datum_t::middle_center);
    mem_mark("fluid_dial.png");
    display.setFont(&fonts::FreeSansBold9pt7b);
    display.setTextDatum(datum_t::middle_center);
    display.setTextColor(TFT_DARKGREY);
    display.drawString(git_info, sprite_offset.x + sprite_wh / 2, sprite_offset.y + sprite_wh - 20);
}

void base_display() {
    initButtons();
    redrawButtons();
}
void next_layout(int delta) {
    layout_num += delta;
    while (layout_num >= num_layouts) {
        layout_num -= num_layouts;
    }
    while (layout_num < 0) {
        layout_num += num_layouts;
    }
    dbg_printf("Layout %d\n", layout_num);
    delay(200);
    set_layout(layout_num);
    nvs_set_i32(hw_nvs, "layout", layout_num);
    redrawButtons();
}

void system_background() {
    drawBackground(BLACK);
}


// Hard-wired buttons, debounced. A change is reported only after the pin
// has held its new level for BUTTON_DEBOUNCE_MS, so contact bounce does not
// repeat an action (for example several Resets from one press).
static constexpr uint32_t BUTTON_DEBOUNCE_MS = 25;

struct switch_state_t {
    int      stable = -1;  // debounced level (1 = released), -1 = not read yet
    int      raw    = -1;  // last level read
    uint32_t since  = 0;   // when raw last changed
};
static switch_state_t switches[4];

// Reports a debounced change on a hard-wired button: button 0 = red (left),
// 1 = blue (centre), 2 = yellow (right), 3 = encoder push button (capacitive
// CYD only, GPIO35; opens the highlighted icon on the home screen, and is
// counted on the Button Test screen).
bool switch_button_touched(bool& pressed, int& button) {
    const int pins[4] = { red_button_pin, centre_button_pin, yellow_button_pin, rotary_button_pin };
    uint32_t  now     = millis();

    for (int i = 0; i < 4; i++) {
        if (pins[i] == -1) {
            continue;
        }
        switch_state_t& sw    = switches[i];
        int             level = digitalRead(pins[i]);
        if (sw.stable == -1) {
            // First read: take the level as it is, with no event
            sw.stable = sw.raw = level;
            sw.since           = now;
            continue;
        }
        if (level != sw.raw) {
            sw.raw   = level;
            sw.since = now;
        }
        if (sw.raw != sw.stable && (now - sw.since) >= BUTTON_DEBOUNCE_MS) {
            sw.stable = sw.raw;
            button    = i;
            pressed   = !sw.stable;  // active low
            return true;
        }
    }
    return false;
}

bool screen_encoder(int x, int y, int& delta) {
    return false;
}

struct button_debounce_t {
    bool    debouncing;
    bool    skipped;
    int32_t timeout;
} debounce[n_buttons] = { { false, false, 0 } };

bool    touch_debounce = false;
int32_t touch_timeout  = 0;

bool in_rect(Point test, Point xy, Point wh) {
    return test.x >= xy.x && test.x < (xy.x + wh.x) && test.y >= xy.y && test.y < (xy.y + wh.y);
}
bool in_button_stripe(Point xy) {
    return in_rect(xy, layout->buttonsXY, layout->buttonsWH);
}
bool screen_button_touched(bool pressed, int x, int y, int& button) {
    if (current_scene && !current_scene->showButtons()) {
        return false;  // buttons hidden: the strip is part of the scene's area
    }
    Point xy(x, y);
    if (!in_button_stripe(xy)) {
        return false;
    }
    xy -= layout->buttonsXY;
    for (int i = 0; i < n_buttons; i++) {
        if (in_rect(xy, layout->buttonOffset(i), button_wh)) {
            button = i;
            if (!pressed) {
                touch_debounce = true;
                touch_timeout  = milliseconds() + 100;
            }
            return true;
        }
    }
    return false;
}

#ifdef S3_PENDANT
static void power_off_if_unused();
#endif

void update_events() {
#ifdef DEV_SCREEN_SERIAL
    s3_dev_serial();
#endif
    auto ms = lgfx::millis();
    if (touch.isEnabled()) {
        if (touch_debounce) {
            if ((ms - touch_timeout) < 0) {
                return;
            }
            touch_debounce = false;
        }
        touch.update(ms);
    }
#ifdef S3_PENDANT
    power_off_if_unused();
#endif
#ifdef BATTERY_ALARM
    battery_alarm_poll(touch.getCount() > 0);
#endif
}

void ackBeep() {}

#ifdef S3_PENDANT
int battery_millivolts() {
    return s3_battery_millivolts();
}
int battery_level() {
    return s3_battery_level();
}
bool battery_charging() {
    return s3_battery_charging();
}

// Power off: deep sleep, ended by a shake or by holding the red button
// (s3/SleepS3.cpp). Waking is a full start, not a resume.
void deep_sleep(int us) {
    s3_display_sleep();
    esp_wifi_stop();
    s3_power_off(us / 1000000);
}

// Work that must not be cut short by the sleep timer: a job, motion, or one of
// the pendant's own programs
static bool machine_busy() {
    bool resting = state == Idle || state == Alarm || state == ConfigAlarm || state == Critical || state == GrblSleep || state == Disconnected;
    return !resting || myJobActive || backup_active() || dryrun_active() || framing_active();
}

// Two ways to power off by itself:
// - The sleep timer (Settings > Sleep Timer): not used for sleep_minutes, and
//   the machine at rest or not connected. The screen dims shortly before.
// - A shake on a trip starts the pendant with nobody there: if it is not used
//   and finds no machine, it powers off again after 30 s. Once used or
//   connected, only the sleep timer counts.
static void power_off_if_unused() {
    static constexpr uint32_t UNATTENDED_MS = 30000;
    static constexpr uint32_t DIM_MS        = 10000;
    static bool               watching      = s3_woken_by_shake();
    static uint32_t           since         = millis();  // last use
    static int16_t            wheel         = get_encoder();
    static bool               dimmed        = false;

    bool used = touch.getCount() > 0 || get_encoder() != wheel;
    for (int pin : { red_button_pin, centre_button_pin, yellow_button_pin, rotary_button_pin }) {
        used |= digitalRead(pin) == LOW;
    }
    if (watching && (used || state != Disconnected)) {
        watching = false;
#ifdef DEV_SCREEN_SERIAL
        s3_kept_on = touch.getCount() > 0        ? "touch"
                     : get_encoder() != wheel    ? "hand wheel"
                     : state != Disconnected     ? "machine connected"
                                                 : "a button";
        s3_kept_on_ms = millis() - since;
#endif
    }
    if (used || machine_busy()) {
        wheel = get_encoder();
        since = millis();
    }

    uint32_t unused = millis() - since;
    uint32_t limit  = sleep_minutes * 60000u;  // 0 = never
    if ((watching && unused >= UNATTENDED_MS) || (limit && unused >= limit)) {
        display.setBrightness(0);
        deep_sleep(0);
    }
    bool dim = limit && unused + DIM_MS >= limit;
    if (dim != dimmed) {
        dimmed = dim;
        int full = brightnessScene.getBrightness();
        display.setBrightness(dim ? std::max(4, full / 5) : full);
    }
}
#else
int adc_millivolts(int pin) {
    return analogReadMilliVolts(pin);
}

static bool battery_adc_available() {
    return display_num != 1;
}

int battery_adc_millivolts() {
    if (!battery_adc_available()) {
        return -1;
    }
    return adc_millivolts(CYD_BATTERY_ADC_PIN);
}

int battery_millivolts() {
    int mv = battery_adc_millivolts();
    if (mv < 0) {
        return -1;
    }
    return (mv * CYD_BATTERY_ADC_MULTIPLIER_NUM) / CYD_BATTERY_ADC_MULTIPLIER_DEN;
}

int battery_level() {
    static int      cached_level  = -1;
    static int      smoothed_mv   = -1;
    static uint32_t next_read_ms  = 0;

    if (!battery_adc_available()) {
        return -1;
    }

    uint32_t now = millis();
    if (now < next_read_ms) {
        return cached_level;
    }
    next_read_ms = now + 1000;

    int millivolts = battery_millivolts();
    if (millivolts < 3000 || millivolts > 4400) {
        return cached_level;
    }

    // Skip EMA when charger is connected
    if (millivolts > 4250) {
        cached_level = 100;
        return cached_level;
    }

    // Exponential moving average (alpha=0.25)
    smoothed_mv = (smoothed_mv < 3000) ? millivolts : (smoothed_mv * 3 + millivolts) / 4;
    millivolts  = smoothed_mv;

    struct LevelPoint {
        int mv;
        int pct;
    };
    static constexpr LevelPoint curve[] = {
        { 4050, 100 },
        { 3800, 75 },
        { 3700, 50 },
        { 3600, 25 },
        { 3300, 0 },
    };

    if (millivolts >= curve[0].mv) {
        cached_level = 100;
        return cached_level;
    }
    for (size_t i = 1; i < sizeof(curve) / sizeof(curve[0]); ++i) {
        if (millivolts >= curve[i].mv) {
            int high_mv  = curve[i - 1].mv;
            int low_mv   = curve[i].mv;
            int high_pct = curve[i - 1].pct;
            int low_pct  = curve[i].pct;
            cached_level = low_pct + ((millivolts - low_mv) * (high_pct - low_pct)) / (high_mv - low_mv);
            return cached_level;
        }
    }

    cached_level = 0;
    return cached_level;
}

bool battery_charging() {
    static int      cached       = -1;
    static uint32_t next_read_ms = 0;
    if (!battery_adc_available()) {
        return false;
    }
    uint32_t        now          = millis();
    if (cached < 0 || now >= next_read_ms) {
        cached       = (battery_millivolts() > 4250) ? 1 : 0;
        next_read_ms = now + 1000;
    }
    return cached == 1;
}

// Power off: ESP32 deep sleep, woken by the red button (GPIO4, LOW when
// pressed). GPIO4 is RTC-capable; the blue (17) and yellow (16) button pins are
// not, so they can't wake it. Waking is a full reboot, not a resume.
// Ported from dJOS1475/FluidDial-CYD.
void deep_sleep(int us) {
    rtc_gpio_init(GPIO_NUM_4);
    rtc_gpio_set_direction(GPIO_NUM_4, RTC_GPIO_MODE_INPUT_ONLY);
    rtc_gpio_pullup_en(GPIO_NUM_4);
    rtc_gpio_pulldown_dis(GPIO_NUM_4);
    esp_sleep_enable_ext0_wakeup(GPIO_NUM_4, 0);  // LOW = pressed = wake
    if (us > 0) {
        esp_sleep_enable_timer_wakeup((uint64_t)us);
    }
    esp_deep_sleep_start();  // never returns
}
#endif  // S3_PENDANT
