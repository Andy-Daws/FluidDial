// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// See HardwareS3.h.

#include "HardwareS3.h"
#include "SleepS3.h"
#include "SoundS3.h"
#include "../System.h"
#include "AxsPanel.h"
#include "SoftI2C.h"
#include <Wire.h>
#include <lgfx/v1/panel/Panel_FrameBufferBase.hpp>
#ifdef DEV_SCREEN_SERIAL
#    include "../Scene.h"
#endif

// ── I2C ──────────────────────────────────────────────────────────────────────
// All the board's I2C devices share one bus, used from the main loop only
namespace {
    constexpr uint8_t ADDR_TCA9554 = 0x20;  // pin expander
    constexpr uint8_t ADDR_AXP2101 = 0x34;  // power chip
    constexpr uint8_t ADDR_TOUCH   = 0x3B;  // in the AXS15231B

    SoftI2C s_soft(S3_I2C_SDA, S3_I2C_SCL);
    bool    s_soft_on = false;
}

void s3_i2c_begin(bool again) {
    static bool started = false;
    if (!started || again) {
        started = true;
        Wire.begin(S3_I2C_SDA, S3_I2C_SCL, 400000);
        Wire.setTimeOut(50);
    }
}
void s3_i2c_soft(bool on) {
    if (on == s_soft_on) {
        return;
    }
    s_soft_on = on;
    if (on) {
        Wire.end();
        s_soft.begin();
    } else {
        s_soft.end();
        s3_i2c_begin(true);
    }
}
bool s3_i2c_write(uint8_t addr, uint8_t reg, uint8_t value) {
    if (s_soft_on) {
        const uint8_t out[] = { reg, value };
        return s_soft.write(addr, out, sizeof(out));
    }
    Wire.beginTransmission(addr);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}
bool s3_i2c_read(uint8_t addr, uint8_t reg, uint8_t* data, int n) {
    if (s_soft_on) {
        return s_soft.read(addr, reg, data, n);
    }
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(addr, (uint8_t)n) != n) {
        return false;
    }
    for (int i = 0; i < n; i++) {
        data[i] = Wire.read();
    }
    return true;
}
int s3_i2c_read(uint8_t addr, uint8_t reg) {
    uint8_t value;
    return s3_i2c_read(addr, reg, &value, 1) ? value : -1;
}

// ── Pin expander: display reset on EXIO1, SD card CS on EXIO3 ─────────────────
static constexpr uint8_t LCD_RST = 1 << 1, SD_CS = 1 << 3, AMP_ON = 1 << 7;
static constexpr uint8_t REG_OUT = 1, REG_DIR = 3;  // direction: 0 = output

static bool init_expander() {
    int               out = s3_i2c_read(ADDR_TCA9554, REG_OUT);
    int               dir = s3_i2c_read(ADDR_TCA9554, REG_DIR);
    if (out < 0 || dir < 0) {
        return false;
    }
    out |= LCD_RST | SD_CS;  // CS high: the card is in SD mode, not SPI mode
    out &= ~AMP_ON;          // speaker amplifier off
    s3_i2c_write(ADDR_TCA9554, REG_OUT, out);
    s3_i2c_write(ADDR_TCA9554, REG_DIR, dir & ~(LCD_RST | SD_CS | AMP_ON));
    delay(10);
    s3_i2c_write(ADDR_TCA9554, REG_OUT, out & ~LCD_RST);
    delay(20);
    bool ok = s3_i2c_write(ADDR_TCA9554, REG_OUT, out);
    delay(200);
    return ok;
}

// ── Display ──────────────────────────────────────────────────────────────────
// The scenes are laid out for the CYD's 240x320. Drawing goes to a 240x320
// picture in PSRAM; a task enlarges it 4/3 to the full 320 width (320x427,
// with the spare rows shared above and below) and sends the whole frame, so
// the main loop does not wait for the display.
namespace {
    constexpr int SRC_W = 240, SRC_H = 320;
    constexpr int OUT_W = AxsPanel::WIDTH;
    constexpr int OUT_H = (SRC_H * 4 + 2) / 3;
    constexpr int TOP   = (AxsPanel::HEIGHT - OUT_H) / 2;

    static_assert(SRC_W * 4 / 3 == OUT_W, "the enlarged picture must fill the width");

    AxsPanel _axs;

    // RGB565 with its three colours spread out in 32 bits, so that one
    // multiplication blends all of them
    constexpr uint32_t SPREAD = 0x07E0F81F;
    __attribute__((always_inline)) inline uint32_t spread(uint16_t big_endian) {
        uint32_t c = __builtin_bswap16(big_endian);
        return (c | (c << 16)) & SPREAD;
    }
    // w32 parts of b in 32
    __attribute__((always_inline)) inline uint32_t blend(uint32_t a, uint32_t b, uint32_t w32) {
        return ((a * (32 - w32) + b * w32) >> 5) & SPREAD;
    }

    // Every 4 output pixels cover 3 source pixels. Output pixel n of a group
    // lies between source pixels GROUP[n].from and from + 1.
    struct Step {
        int8_t  from;
        uint8_t w32;
    };
    constexpr Step GROUP[4] = { { -1, 28 }, { 0, 20 }, { 1, 12 }, { 2, 4 } };

    __attribute__((always_inline)) inline int clamp_to(int v, int max) { return v < 0 ? 0 : (v > max ? max : v); }

    class Panel_S3 : public lgfx::Panel_FrameBufferBase {
    public:
        Panel_S3() {
            _cfg.memory_width = _cfg.panel_width = SRC_W;
            _cfg.memory_height = _cfg.panel_height = SRC_H;
            _write_depth = _read_depth = lgfx::color_depth_t::rgb565_2Byte;
        }

        bool init(bool) override {
            _src   = (uint16_t*)heap_caps_calloc(SRC_W * SRC_H, 2, MALLOC_CAP_SPIRAM);
            _out   = (uint16_t*)heap_caps_calloc(AxsPanel::WIDTH * AxsPanel::HEIGHT, 2, MALLOC_CAP_SPIRAM);
            _lines_buffer = (uint8_t**)heap_caps_malloc(SRC_H * sizeof(uint8_t*), MALLOC_CAP_INTERNAL);
            _mutex = xSemaphoreCreateMutex();
            if (!_src || !_out || !_lines_buffer || !_mutex) {
                return false;
            }
            _fb_lines  = SRC_H;
            _fb_stride = SRC_W * 2;
            _assign_lines_buffer((uint8_t*)_src);
            _axs.push((uint8_t*)_out);  // black, before the backlight comes on
            if (!Panel_FrameBufferBase::init(false)) {
                return false;
            }
            _auto_display = true;
            // Core 0, beside the radio (which has a much higher priority)
            return xTaskCreatePinnedToCore([](void* p) { ((Panel_S3*)p)->run(); }, "display", 4096, this, 2, &_task, 0) == pdPASS;
        }

        lgfx::color_depth_t setColorDepth(lgfx::color_depth_t) override { return _write_depth; }

        // Held while drawing, so that the task does not read a half-drawn
        // picture. LovyanGFX does not always pair these two calls (drawing a
        // PNG, for one), so they do nothing when already held / not held.
        // Drawing is done by the main loop only.
        void beginTransaction() override {
            if (!_held && _mutex) {
                xSemaphoreTake(_mutex, portMAX_DELAY);
                _held = true;
            }
        }
        void endTransaction() override {
            if (_held) {
                _held = false;
                xSemaphoreGive(_mutex);
            }
        }

        // Called at the end of each group of drawing: pass the rows that
        // changed to the task
        void display(uint_fast16_t, uint_fast16_t, uint_fast16_t, uint_fast16_t) override {
            if (_range_mod.empty()) {
                return;
            }
            bool was_held = _held;
            beginTransaction();
            _top    = std::min<int>(_top, _range_mod.top);
            _bottom = std::max<int>(_bottom, _range_mod.bottom);
            if (!was_held) {
                endTransaction();
            }
            _range_mod.top = _range_mod.left = INT16_MAX;
            _range_mod.right = _range_mod.bottom = 0;
            if (_task) {
                xTaskNotifyGive(_task);
            }
        }

#ifdef DEV_SCREEN_SERIAL
        uint32_t        enlarge_us = 0, push_us = 0, frames = 0;
        const uint16_t* frame() const { return _out; }
#endif

        // Stop sending frames and turn the display off
        void stop() {
            _stop = true;
            while (_task && !_stopped) {
                xTaskNotifyGive(_task);
                delay(5);
            }
            _axs.sleep();
        }

    private:
        uint16_t*         _src     = nullptr;
        uint16_t*         _out     = nullptr;
        SemaphoreHandle_t _mutex   = nullptr;
        bool              _held    = false;  // by the main loop
        TaskHandle_t      _task    = nullptr;
        int               _top     = INT16_MAX;  // rows changed since the last frame
        int               _bottom  = -1;
        volatile bool     _stop    = false;
        volatile bool     _stopped = false;

        // Source row y, enlarged sideways. The last two rows made are kept:
        // neighbouring output rows use the same ones.
        uint32_t _row[2][OUT_W];
        int      _row_y[2] = { -1, -1 };

        IRAM_ATTR __attribute__((optimize("O3"))) const uint32_t* wide_row(int y) {
            uint32_t* row = _row[y & 1];
            if (_row_y[y & 1] == y) {
                return row;
            }
            _row_y[y & 1]     = y;
            const uint16_t* s = _src + y * SRC_W;
            uint32_t        last = spread(s[0]);  // the pixel left of the group
            uint32_t*       d    = row;
            for (int x = 0; x < SRC_W; x += 3) {
                uint32_t a = spread(s[x]), b = spread(s[x + 1]), c = spread(s[x + 2]);
                uint32_t next = x + 3 < SRC_W ? spread(s[x + 3]) : c;
                *d++          = blend(last, a, GROUP[0].w32);
                *d++          = blend(a, b, GROUP[1].w32);
                *d++          = blend(b, c, GROUP[2].w32);
                *d++          = blend(c, next, GROUP[3].w32);
                last          = c;
            }
            return row;
        }

        IRAM_ATTR __attribute__((optimize("O3"))) void enlarge(int top, int bottom) {
            _row_y[0] = _row_y[1] = -1;
            // One source row more each way: the edges are blended with it
            int from = clamp_to((top - 1) * 4 / 3 - 1, OUT_H - 1);
            int to   = clamp_to((bottom + 2) * 4 / 3 + 1, OUT_H - 1);
            for (int y = from; y <= to; y++) {
                const Step&     g = GROUP[y & 3];
                int             n = (y >> 2) * 3 + g.from;
                const uint32_t* a = wide_row(clamp_to(n, SRC_H - 1));
                const uint32_t* b = wide_row(clamp_to(n + 1, SRC_H - 1));
                uint16_t*       d = _out + (TOP + y) * OUT_W;
                for (int x = 0; x < OUT_W; x++) {
                    uint32_t c = blend(a[x], b[x], g.w32);
                    d[x]       = __builtin_bswap16((uint16_t)(c | (c >> 16)));
                }
            }
        }

        void run() {
            while (!_stop) {
                ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
                xSemaphoreTake(_mutex, portMAX_DELAY);
                int top = _top, bottom = _bottom;
                _top    = INT16_MAX;
                _bottom = -1;
#ifdef DEV_SCREEN_SERIAL
                uint32_t start = micros();
#endif
                if (top <= bottom) {
                    enlarge(top, bottom);
                }
#ifdef DEV_SCREEN_SERIAL
                uint32_t enlarged = micros();
#endif
                xSemaphoreGive(_mutex);
                if (top <= bottom && !_stop) {
                    _axs.push((uint8_t*)_out);
#ifdef DEV_SCREEN_SERIAL
                    enlarge_us = enlarged - start;
                    push_us    = micros() - enlarged;
                    frames++;
#endif
                }
            }
            _stopped = true;
            vTaskDelete(nullptr);
        }
    };

    // ── Touch ────────────────────────────────────────────────────────────────
    // Gives positions in the 240x320 picture
    class Touch_S3 : public lgfx::ITouch {
    public:
        Touch_S3() {
            _cfg.x_min = _cfg.y_min = 0;
            _cfg.x_max              = SRC_W - 1;
            _cfg.y_max              = SRC_H - 1;
            _cfg.bus_shared         = false;
        }
        bool init() override { return true; }
        void wakeup() override {}
        void sleep() override {}

        uint_fast8_t getTouchRaw(lgfx::touch_point_t* tp, uint_fast8_t count) override {
            // The main loop asks far more often than the chip measures
            uint32_t now = millis();
#ifdef DEV_SCREEN_SERIAL
            if ((int32_t)(tap_until - now) > 0) {
                tp[0] = tap;
                return 1;
            }
#endif
            if (now - _read_ms >= READ_EVERY_MS) {
                _read_ms = now;
                bool seen = read();
#ifdef DEV_SCREEN_SERIAL
                longest_gap = std::max(longest_gap, now - _last_ms);
                _last_ms    = now;
#endif
                // The touch chip leaves gaps in a steady touch: a finger is
                // gone only after RELEASE_MS, or one press counts as several
                if (seen) {
                    _touched = true;
                    _seen_ms = now;
                } else if (now - _seen_ms >= RELEASE_MS) {
                    _touched = false;
                }
            }
            if (!_touched || count == 0) {
                return 0;
            }
            tp[0] = _point;
            return 1;
        }
#ifdef DEV_SCREEN_SERIAL
        lgfx::touch_point_t tap;
        uint32_t            tap_until = 0;
        uint32_t            longest_gap = 0, _last_ms = 0;  // between touch readings: shows a stuck main loop
#endif

    private:
        static constexpr uint32_t READ_EVERY_MS = 10;
        static constexpr uint32_t RELEASE_MS    = 80;
        uint32_t                  _seen_ms      = 0;
        uint32_t                  _read_ms      = 0;
        bool                      _touched      = false;
        lgfx::touch_point_t       _point;

        bool read() {
            static const uint8_t ask[11] = { 0xb5, 0xab, 0xa5, 0x5a, 0, 0, 0, 8, 0, 0, 0 };
            uint8_t              d[8];
            if (s_soft_on) {
                return false;  // the motion sensor has the bus: no touch meanwhile
            }
            Wire.beginTransmission(ADDR_TOUCH);
            Wire.write(ask, sizeof(ask));
            if (Wire.endTransmission() != 0 || Wire.requestFrom(ADDR_TOUCH, (uint8_t)sizeof(d)) != sizeof(d)) {
                return false;
            }
            for (auto& b : d) {
                b = Wire.read();
            }
            if (d[1] == 0 || d[1] > 2) {  // number of fingers
                return false;
            }
            int x = (d[2] & 0x0F) << 8 | d[3];
            int y = (d[4] & 0x0F) << 8 | d[5];
            if (x >= AxsPanel::WIDTH || y >= AxsPanel::HEIGHT) {
                return false;
            }
            _point.x    = x * 3 / 4;
            _point.y    = clamp_to((y - TOP) * 3 / 4, SRC_H - 1);
            _point.size = 1;
            _point.id   = 0;
            return true;
        }
    };

    Panel_S3        _panel;
    Touch_S3        _touch;
    lgfx::Light_PWM _light;
}

bool s3_init_display(LGFX_Device& dev) {
    s3_i2c_begin();
    if (!init_expander()) {
        dbg_println("Pin expander does not answer");
    }
    if (!_axs.begin(40000000)) {
        dbg_println("Display start failed");
        return false;
    }
    auto cfg        = _light.config();
    cfg.pin_bl      = 6;
    cfg.freq        = 12000;
    cfg.pwm_channel = 7;
    _light.config(cfg);
    _panel.setLight(&_light);
    _panel.setTouch(&_touch);
    dev.setPanel(&_panel);
    return dev.init();
}

#ifdef DEV_SCREEN_SERIAL
static int s_sleep_variant = 0;  // 1: asleep but not held in reset, to compare
#endif

#ifdef DEV_SCREEN_SERIAL
// Developer option (platformio.ini): over USB, one command a line.
//   S          send the screen: "SCREEN\n" then 320x480 big-endian RGB565
//   T x y      tap at x, y of the 240x320 picture
//   E n        turn the hand wheel n clicks
//   P s        power off, starting again after s seconds (0: only shake or red)
//   M s        the same, woken by sensor noise, which must be rejected
//   R s        the same, with the red button read as pressed
//   r reg, w reg value, g ms: motion sensor registers; changes on its signal pin
//   U s        the same, with the start after s seconds counted as a shake
//   B s        motion sensor read failures in s seconds
//   A s        send the motion readings for s seconds
//   I          timings and free memory
static void s3_dev_battery(int mv);
void s3_dev_serial() {
    static uint32_t chatter_until = 0, chatter_ms = 0;
    if ((int32_t)(chatter_until - millis()) > 0 && millis() - chatter_ms >= 15) {
        chatter_ms = millis();
        Serial.printf("t %u: some output of about the length of a log line\n", chatter_ms);
    }
    static char line[32];
    static int  len = 0;
    while (Serial.available()) {
        char c = Serial.read();
        if (c != '\n') {
            if (len < (int)sizeof(line) - 1) {
                line[len++] = c;
            }
            continue;
        }
        line[len] = 0;
        len       = 0;
        int a = 0, b = 0;
        sscanf(line + 1, "%d %d", &a, &b);
        switch (line[0]) {
            case 'S': {
                Serial.setTxTimeoutMs(500);
                Serial.print("\nSCREEN\n");
                auto px = (const uint8_t*)_panel.frame();
                for (int i = 0; i < AxsPanel::WIDTH * AxsPanel::HEIGHT * 2; i += 128) {
                    Serial.write(px + i, 128);
                }
                Serial.setTxTimeoutMs(1);
                break;
            }
            case 'T':
                _touch.tap.x     = a;
                _touch.tap.y     = b;
                _touch.tap.size  = 1;
                _touch.tap_until = millis() + 80;
                break;
            case 'E':
                if (current_scene) {
                    current_scene->onEncoder(a);
                }
                break;
            case 'P':
            case 'M':
            case 'R':
            case 'U':
                s3_sleep_test(line[0] == 'M' ? 1 : line[0] == 'R' ? 2 : line[0] == 'U' ? 3 : 0);
                display.setBrightness(0);
                s_sleep_variant = b;
                deep_sleep(a * 1000000);
                break;
            case 'y':  // keep printing for a seconds, with or without a reader
                chatter_until = millis() + a * 1000;
                break;
            case 'v':  // pretend to run on a battery of a mV (0: no)
                s3_dev_battery(a);
                break;
            case 'Q':  // drive and level of the beeps, %
                s3_sound_drive = a / 100.0f;
                s3_sound_level = b / 100.0f;
                break;
            case 'q':  // a beeps of b Hz
                Serial.printf("beep %d\n", s3_beep(a, b, 200, 150));
                break;
            case 'z':  // to repeat the fault of a 0 ms wait
                Serial.setTxTimeoutMs(a);
                break;
            case 'r':
                Serial.printf("%d\n", s3_i2c_read(0x6B, a));
                break;
            case 'w':
                s3_i2c_write(0x6B, a, b);
                break;
            case 'g': {  // GPIO0 and motion status for a ms
                int last = -1;
                for (uint32_t t = millis(); millis() - t < (uint32_t)a;) {
                    int v = digitalRead(0);
                    if (v != last) {
                        Serial.printf("%u:%d ", (unsigned)(millis() - t), v);
                        last = v;
                    }
                    delay(1);
                }
                Serial.println(".");
                break;
            }
            case 'B':
                s3_bus_test(a);
                break;
            case 'A':
                s3_motion_record(a);
                break;
            case 'I':
                s3_sleep_report();
                Serial.printf("longest gap between touch readings %u ms\n", _touch.longest_gap);
                _touch.longest_gap = 0;
                Serial.printf("scene %s, frames %u, enlarge %u us, send %u us\n",
                              current_scene ? current_scene->name() : "-", _panel.frames, _panel.enlarge_us, _panel.push_us);
                Serial.printf("heap %u (low %u), psram %u, battery %d%% %d mV charging %d\n",
                              heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                              ESP.getFreePsram(), s3_battery_level(), s3_battery_millivolts(), s3_battery_charging());
                break;
        }
    }
}
#endif

bool s3_speaker_amp(bool on) {
    int out = s3_i2c_read(ADDR_TCA9554, REG_OUT);
    return out >= 0 && s3_i2c_write(ADDR_TCA9554, REG_OUT, on ? out | AMP_ON : out & ~AMP_ON);
}

void s3_display_sleep() {
    s3_sound_stop();
    _panel.stop();
#ifdef DEV_SCREEN_SERIAL
    if (s_sleep_variant == 1) {
        return;
    }
#endif
    // Hold the display in reset while the pendant is off. Only asleep, and
    // with its bus pins left open by deep sleep, it came back pale and grainy.
    // init_expander() releases it.
    int out = s3_i2c_read(ADDR_TCA9554, REG_OUT);
    if (out >= 0) {
        s3_i2c_write(ADDR_TCA9554, REG_OUT, out & ~LCD_RST);
    }
}

// ── Battery: AXP2101 ─────────────────────────────────────────────────────────
namespace {
    struct {
        int  level    = -1;
        int  mv       = -1;
        bool charging = false;
    } _battery;
    bool _usb = true;
#ifdef DEV_SCREEN_SERIAL
    int _pretend_mv = 0;  // > 0: as if running on a battery with this voltage
#endif

    // Level from the voltage, for a 1-cell LiPo at the pendant's light load.
    // The AXP2101's own percentage is not set up for this cell
    int level_of(int mv) {
        static const int16_t curve[][2] = { { 4200, 100 }, { 4110, 90 }, { 4020, 80 }, { 3950, 70 }, { 3870, 60 }, { 3840, 50 },
                                            { 3800, 40 },  { 3770, 30 }, { 3730, 20 }, { 3690, 10 }, { 3610, 5 },  { 3270, 0 } };
        if (mv >= curve[0][0]) {
            return 100;
        }
        for (int i = 1; i < 12; i++) {
            if (mv >= curve[i][0]) {
                return curve[i][1] + (mv - curve[i][0]) * (curve[i - 1][1] - curve[i][1]) / (curve[i - 1][0] - curve[i][0]);
            }
        }
        return 0;
    }

    void read_battery() {
        static uint32_t next_ms = 0;
        static int      smooth  = 0;
        uint32_t        now     = millis();
        if ((int32_t)(now - next_ms) < 0) {
            return;
        }
        next_ms    = now + 1000;
        int status = s3_i2c_read(ADDR_AXP2101, 0x00);
        if (status < 0) {
            return;  // keep the last reading
        }
#ifdef DEV_SCREEN_SERIAL
        if (_pretend_mv) {
            _usb     = false;
            _battery.level    = level_of(_pretend_mv);
            _battery.mv       = _pretend_mv;
            _battery.charging = false;
            return;
        }
#endif
        _usb     = status & 0x20;
        _battery = {};
        if (!(status & 0x08)) {  // no battery fitted
            return;
        }
        int current       = s3_i2c_read(ADDR_AXP2101, 0x01);
        int high          = s3_i2c_read(ADDR_AXP2101, 0x34);
        int low           = s3_i2c_read(ADDR_AXP2101, 0x35);
        _battery.charging = current >= 0 && ((current >> 5) & 3) == 1;
        _battery.mv       = high < 0 || low < 0 ? -1 : (high & 0x1F) << 8 | low;
        if (_battery.mv < 2500 || _battery.mv > 4500) {  // the charger with nothing connected
            _battery = {};
            smooth   = 0;
            return;
        }
        smooth         = smooth ? (smooth * 7 + _battery.mv) / 8 : _battery.mv;
        _battery.level = level_of(smooth);
    }
}

int s3_battery_level() {
    read_battery();
    return _battery.level;
}
int s3_battery_millivolts() {
    read_battery();
    return _battery.mv;
}
bool s3_battery_charging() {
    read_battery();
    return _battery.charging;
}
bool s3_usb_power() {
    read_battery();
    return _usb;
}
#ifdef DEV_SCREEN_SERIAL
static void s3_dev_battery(int mv) {
    _pretend_mv = mv;
}
#endif
