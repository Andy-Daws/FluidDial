// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// System interface routines for the Arduino framework

#include "System.h"
#include "FluidNCModel.h"
#include "NVS.h"
#include "BootLog.h"

#include <Esp.h>  // ESP.restart()

#include "WiFiConnection.h"
#include "PeerLink.h"

// ── UART transport ─────────────────────────────────────────────────────────────
// Always compiled so the pendant can operate over UART even in a WiFi build
// when the user has selected UART mode at runtime.
#include <driver/uart.h>
#include "hal/uart_hal.h"

uart_port_t fnc_uart_port;

#ifdef LED_DEBUG
static void ledcolor(int n) {
    digitalWrite(4, !(n & 1));
    digitalWrite(16, !(n & 2));
    digitalWrite(17, !(n & 4));
}
#endif

static void uart_putchar_impl(uint8_t c) {
    uart_write_bytes(fnc_uart_port, (const char*)&c, 1);
#ifdef ECHO_FNC_TO_DEBUG
    dbg_write(c);
#endif
}

static int uart_getchar_impl() {
    char c;
    int res = uart_read_bytes(fnc_uart_port, &c, 1, 0);
    if (res == 1) {
#ifdef LED_DEBUG
        if (c == '\r' || c == '\n') { ledcolor(0); }
        else                        { ledcolor(c & 7); }
#endif
        update_rx_time();
#ifdef ECHO_FNC_TO_DEBUG
        dbg_write(c);
#endif
        return (unsigned char)c;
    }
    return -1;
}

// True if the UART driver already has a received byte buffered
static bool uart_rx_waiting() {
    size_t n = 0;
    uart_get_buffered_data_len(fnc_uart_port, &n);
    return n > 0;
}

extern "C" void fnc_putchar(uint8_t c) {
    if (wifi_use_uart_mode())   { uart_putchar_impl(c); return; }
    if (wifi_use_espnow_mode()) { espnow_putchar(c);    return; }
    ws_putchar(c);
}
extern "C" int fnc_getchar() {
    int ch;
    if (wifi_use_uart_mode()) {
        ch = uart_getchar_impl();
    } else if (wifi_use_espnow_mode()) {
        ch = espnow_getchar();
    } else {
        ch = ws_getchar();
    }
    return observe_fnc_rx(ch);
}
// Whether another received byte is already buffered for the active transport
extern "C" bool fnc_rx_waiting() {
    if (wifi_use_uart_mode())   return uart_rx_waiting();
    if (wifi_use_espnow_mode()) return espnow_rx_available();
    return ws_rx_available();
}

// poll_extra: called by fnc_poll() inside fnc_send_line()'s blocking wait loop.
// In WiFi mode this MUST drive wifi_poll() so the Telnet socket refills _rx_buf
// and the "ok" response from FluidNC can be observed — otherwise fnc_send_line()
// blocks for the full 2000 ms timeout on every second jog command.
extern "C" void poll_extra() {
    if (wifi_use_espnow_mode()) {
        espnow_poll();
    } else {
        wifi_poll();
    }
}

// ── Low-memory tracking ────────────────────────────────────────────────────────
// The heap keeps its lowest free figure since start-up. mem_mark(tag) is
// called after each step worth naming; when the lowest figure has fallen
// since the last mark, that step is recorded as where it happened. Inner
// steps (a PNG being drawn) mark before outer ones (a redraw), so the most
// specific name wins.
static uint32_t s_mem_low = UINT32_MAX;
static char     s_mem_low_tag[24] = "start-up";

void mem_mark(const char* tag) {
    uint32_t m = esp_get_minimum_free_heap_size();
    if (m < s_mem_low) {
        s_mem_low = m;
        if (tag[0] == '/') {
            ++tag;  // file names without the leading slash
        }
        strncpy(s_mem_low_tag, tag, sizeof(s_mem_low_tag) - 1);
        s_mem_low_tag[sizeof(s_mem_low_tag) - 1] = '\0';
    }
}
const char* mem_low_tag() {
    return s_mem_low_tag;
}

// ── Raw images ─────────────────────────────────────────────────────────────────
// Images are drawn from pre-converted .raw files (tools/png2raw.py), a few
// rows at a time through a small static buffer. Decoding the PNG instead
// takes one ~43 KB block of heap (LovyanGFX's pngle), which left only a few
// KB free for Wi-Fi / ESP-NOW. Header: 'R' 'W', format (1 = RGB332,
// 2 = RGB565, 3 = 16-colour palette), 0, width, height (16-bit
// little-endian); format 3 then has 16 RGB palette entries (48 bytes) and
// 4-bit indices, high nibble first, (width + 1) / 2 bytes per row; the
// others the pixels. See tools/png2raw.py.
static uint8_t raw_buf[1920];  // up to 16 rows of a 60-px RGB565 image

enum { RAW_RGB332 = 1, RAW_RGB565 = 2, RAW_PAL4 = 3 };
static constexpr int RAW_MAX_W = 256;  // widest format-3 row handled

// Open the .raw file for pngname and read its header (and, for format 3,
// its palette as RGB888 into pal, when pal is given)
static bool raw_open(const char* pngname, File& f, int& fmt, int& w, int& h, uint8_t* pal = nullptr) {
    std::string fn { "/" };
    fn += (pngname[0] == '/') ? pngname + 1 : pngname;
    size_t dot = fn.rfind(".png");
    if (dot == std::string::npos) {
        return false;
    }
    fn.replace(dot, 4, ".raw");
    f = LittleFS.open(fn.c_str(), "r");  // (exists() first would open it twice)
    if (!f) {
        return false;
    }
    uint8_t hdr[8];
    if (f.read(hdr, 8) != 8 || hdr[0] != 'R' || hdr[1] != 'W' || hdr[2] < RAW_RGB332 || hdr[2] > RAW_PAL4) {
        f.close();
        return false;
    }
    fmt = hdr[2];
    w   = hdr[4] | (hdr[5] << 8);
    h   = hdr[6] | (hdr[7] << 8);
    if (w <= 0 || h <= 0 || w > RAW_MAX_W) {
        f.close();
        return false;
    }
    if (fmt == RAW_PAL4) {
        uint8_t tmp[48];
        if (f.read(pal ? pal : tmp, 48) != 48) {
            f.close();
            return false;
        }
    }
    return true;
}

bool drawRawFile(LovyanGFX* dst, const char* pngname, int x, int y, bool centre, bool transparent) {
    File    f;
    int     fmt, w, h;
    uint8_t pal[48] = {};  // set by raw_open() for format 3 only
    if (!raw_open(pngname, f, fmt, w, h, pal)) {
        return false;
    }
    int bpp = (fmt == RAW_RGB565) ? 2 : 1;  // format 3 is drawn as RGB332
    int row = w * bpp;
    if (row > (int)sizeof(raw_buf)) {
        f.close();
        return false;
    }
    uint8_t pal332[16];
    for (int i = 0; i < 16; i++) {  // as lgfx::color332()
        pal332[i] = (pal[3 * i] & 0xE0) | ((pal[3 * i + 1] >> 3) & 0x1C) | (pal[3 * i + 2] >> 6);
    }
    if (centre) {
        x -= w / 2;
        y -= h / 2;
    }
    int per = sizeof(raw_buf) / row;  // rows per read
    if (fmt == RAW_PAL4) {
        // Many rows per read (a read costs ~1.5 ms on LittleFS): the packed
        // rows go after the expanded ones in raw_buf
        per = sizeof(raw_buf) / (row + (w + 1) / 2);
    }
    lgfx::rgb332_t tr332;
    lgfx::rgb565_t tr565;
    tr332.raw = 0;  // black
    tr565.raw = 0;
    for (int r = 0; r < h; r += per) {
        int n = (h - r < per) ? h - r : per;
        if (fmt == RAW_PAL4) {
            // Read n packed rows at once, then expand each into RGB332
            int      stride = (w + 1) / 2;
            uint8_t* pk     = raw_buf + n * w;
            if (f.read(pk, n * stride) != (size_t)(n * stride)) {
                break;
            }
            for (int k = 0; k < n; k++) {
                const uint8_t* packed = pk + k * stride;
                uint8_t*       px     = raw_buf + k * w;
                for (int i = 0; i < w; i++) {
                    uint8_t v = packed[i / 2];
                    px[i]     = pal332[(i & 1) ? (v & 0x0F) : (v >> 4)];
                }
            }
        } else if (f.read(raw_buf, n * row) != (size_t)(n * row)) {
            break;  // short file: draw what was read
        }
        if (bpp == 1) {
            auto px = reinterpret_cast<const lgfx::rgb332_t*>(raw_buf);
            if (transparent) {
                dst->pushImage(x, y + r, w, n, px, tr332);
            } else {
                dst->pushImage(x, y + r, w, n, px);
            }
        } else {
            auto px = reinterpret_cast<const lgfx::rgb565_t*>(raw_buf);
            if (transparent) {
                dst->pushImage(x, y + r, w, n, px, tr565);
            } else {
                dst->pushImage(x, y + r, w, n, px);
            }
        }
    }
    f.close();
    return true;
}

// A copy is only made if at least this much heap stays free after it; else
// the caller draws from the file (slower). With a large job's running-code
// lines held, the menu then reads its icons from LittleFS instead of
// taking the heap down to a few KB.
static constexpr uint32_t COPY_MIN_FREE = 20000;

// free: the heap measured before the image file was opened (an open
// LittleFS file holds ~4 KB until it is closed, which made the menu's last
// icons fail this test on every redraw and be read from the file instead)
static bool copy_fits(uint32_t free, uint32_t bytes) {
    return free >= COPY_MIN_FREE + bytes + 64;  // + sprite object
}

LGFX_Sprite* loadImageSprite(const char* pngname, int w, int h) {
    uint32_t free = esp_get_free_heap_size();
    File     f;
    int     fmt, rw, rh;
    uint8_t pal[48];
    bool    have_raw = raw_open(pngname, f, fmt, rw, rh, pal);
    if (have_raw) {
        w = rw;  // the size the .raw file gives
        h = rh;
    }
    bool     pal4  = have_raw && fmt == RAW_PAL4;
    uint32_t bytes = pal4 ? ((w + 1) / 2) * h + 16 * 3 : w * h;  // the canvas is 8-bit (init_system())
    if (!copy_fits(free, bytes)) {
        if (have_raw) {
            f.close();
        }
        return nullptr;
    }
    auto* s = new LGFX_Sprite(&canvas);
    if (pal4) {
        // 16-colour copy: half the RAM of an RGB332 one, the same pixels
        s->setColorDepth(4);
        if (s->createSprite(rw, rh) == nullptr) {  // also makes the palette
            f.close();
            delete s;
            return nullptr;
        }
        for (int i = 0; i < 16; i++) {
            s->setPaletteColor(i, pal[3 * i], pal[3 * i + 1], pal[3 * i + 2]);
        }
        // The sprite's buffer has the file's layout (4-bit, high nibble
        // first, rows padded to a byte), so the data is read straight into
        // it, in one read (a read per row costs ~1.5 ms each on LittleFS)
        int      stride = (rw + 1) / 2;
        uint8_t* buf    = (uint8_t*)s->getBuffer();
        if (buf == nullptr || f.read(buf, stride * rh) != (size_t)(stride * rh)) {
            // fall back to the slow way when the layout cannot be used
            f.seek(8 + 48);
            uint8_t packed[RAW_MAX_W / 2];
            for (int y = 0; y < rh; y++) {
                if (f.read(packed, stride) != (size_t)stride) {
                    break;
                }
                for (int x = 0; x < rw; x++) {
                    uint8_t v = packed[x / 2];
                    // For a palette sprite the colour value is the palette index
                    s->drawPixel(x, y, (uint32_t)((x & 1) ? (v & 0x0F) : (v >> 4)));
                }
            }
        }
        f.close();
        return s;
    }
    if (have_raw) {
        f.close();
    }
    // Other formats, or no .raw file: a copy at the canvas depth
    s->setColorDepth(canvas.getColorDepth());
    if (s->createSprite(w, h) == nullptr) {
        delete s;
        return nullptr;
    }
    s->fillSprite(0);
    if (!drawRawFile(s, pngname, 0, 0, false, false)) {
        drawPngFile(s, pngname, 0, 0);
    }
    return s;
}

void drawPngFile(const char* filename, int x, int y) {
    drawPngFile(&canvas, filename, x, y);
}
void drawPngFile(LGFX_Sprite* sprite, const char* filename, int x, int y) {
    // x, y: offset of the image centre from the sprite centre, +Y up.
    // The .raw copy is used when there is one (black transparent, as the
    // PNGs were drawn over black); otherwise the PNG is decoded.
    mem_mark("other");  // a fall before the image is not the image's
    if (!drawRawFile(sprite, filename, sprite->width() / 2 + x, sprite->height() / 2 - y, true, true)) {
        std::string fn { "/" };
        fn += filename;
        // When datum is middle_center, the origin is the center of the canvas and the
        // +Y direction is down.
        sprite->drawPngFile(LittleFS, fn.c_str(), x, -y, 0, 0, 0, 0, 1.0f, 1.0f, datum_t::middle_center);
    }
    mem_mark(filename);
}

#define FORMAT_LITTLEFS_IF_FAILED true

// Baud rates up to 10M work
#ifndef FNC_BAUD
#    define FNC_BAUD 1000000
#endif

extern void init_hardware();

void init_fnc_uart(int uart_num, int tx_pin, int rx_pin) {
    fnc_uart_port = (uart_port_t)uart_num;
    int baudrate  = FNC_BAUD;
    uart_driver_delete(fnc_uart_port);
    uart_set_pin(fnc_uart_port, (gpio_num_t)tx_pin, (gpio_num_t)rx_pin, -1, -1);
    uart_config_t conf;
#if defined(CONFIG_IDF_TARGET_ESP32) || defined(CONFIG_IDF_TARGET_ESP32S2)
    conf.source_clk = UART_SCLK_APB;  // ESP32, ESP32S2
#endif
#if defined(CONFIG_IDF_TARGET_ESP32S3) || defined(CONFIG_IDF_TARGET_ESP32C3)
    // UART_SCLK_XTAL is independent of the APB frequency
    conf.source_clk = UART_SCLK_XTAL;  // ESP32C3, ESP32S3
#endif
    conf.baud_rate = baudrate;

    conf.data_bits           = UART_DATA_8_BITS;
    conf.parity              = UART_PARITY_DISABLE;
    conf.stop_bits           = UART_STOP_BITS_1;
    conf.flow_ctrl           = UART_HW_FLOWCTRL_DISABLE;
    conf.rx_flow_ctrl_thresh = 0;
    if (uart_param_config(fnc_uart_port, &conf) != ESP_OK) {
        dbg_println("UART config failed");
        while (1) {}
        return;
    };
    uart_driver_install(fnc_uart_port, 256, 0, 0, NULL, ESP_INTR_FLAG_IRAM);
    uart_set_sw_flow_ctrl(fnc_uart_port, true, 64, 120);
    uint32_t baud;
    uart_get_baudrate(fnc_uart_port, &baud);
    bootlog_printf("uart: num=%d tx=%d rx=%d baud=%lu", uart_num, tx_pin, rx_pin, (unsigned long)baud);
}

void init_system() {
    init_hardware();

    if (!LittleFS.begin(FORMAT_LITTLEFS_IF_FAILED)) {
        dbg_println("LittleFS Mount Failed");
        return;
    }

    // Make an offscreen canvas that can be copied to the screen all at once
    canvas.setColorDepth(8);
    canvas.createSprite(240, 240);  // display.width(), display.height());
    mem_mark("start-up");
}
void resetFlowControl() {
    if (!wifi_use_uart_mode()) return;  // no-op over WiFi/Telnet
    fnc_putchar(0x11);
    uart_ll_force_xon(fnc_uart_port);
}

extern "C" int milliseconds() {
    return millis();
}

void delay_ms(uint32_t ms) {
    delay(ms);
}

void dbg_write(uint8_t c) {
}

void dbg_print(const char* s) {
}

nvs_handle_t nvs_init(const char* name) {
    nvs_handle_t handle;
    esp_err_t    err = nvs_open(name, NVS_READWRITE, &handle);
    return err == ESP_OK ? handle : 0;
}
