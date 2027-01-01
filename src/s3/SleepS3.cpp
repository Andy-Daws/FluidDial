// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Power off is deep sleep. Two things end it:
//
// - Shake: the QMI8658 motion sensor watches for movement and pulls its INT1
//   line (GPIO0) low. The processor then starts with the screen dark and
//   looks for a real shake, several strong back-and-forth movements. A knock
//   or a pick-up is not one, and it goes back to sleep.
//
// - Red button, held for a second or two. Its pin (GPIO39) cannot wake the S3
//   from deep sleep, so a timer does, once a second, and a few instructions
//   in RTC memory (wake_stub) read the pin and go back to sleep without
//   starting the firmware.

#include "SleepS3.h"
#include "HardwareS3.h"
#include "../System.h"
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <soc/gpio_reg.h>
#include <soc/io_mux_reg.h>
#include <soc/rtc.h>
#include <soc/rtc_cntl_reg.h>
#include <esp32s3/rom/rtc.h>
#include "../Settings.h"
#include <hal/rtc_cntl_ll.h>

// ── Settings ─────────────────────────────────────────────────────────────────
namespace {
    // Movement that starts the check, in mg between two samples (1-255)
    constexpr uint8_t WAKE_MG = 150;
    // A shake: this many changes of direction, each at least as strong as the
    // Shake to Wake setting asks (g, for effort 1 to 10), within SHAKE_MS of
    // the start of the check. Tried on a recording: a comfortable shake peaks
    // at 2-3.5 g, picking it up at 0.7 g
    constexpr float SHAKE_G[SHAKE_EFFORT_MAX] = { 0.30f, 0.37f, 0.44f, 0.52f, 0.60f, 0.80f, 1.05f, 1.35f, 1.70f, 2.10f };
    constexpr int      SHAKE_TURNS = 3;
    constexpr uint32_t SHAKE_MS    = 1500;
    // longer while it is still being moved that hard
    constexpr uint32_t SHAKE_MAX_MS = 3000;

    constexpr uint32_t RED_POLL_US    = 1000000;
    constexpr uint32_t RED_CONFIRM_MS = 300;

    constexpr gpio_num_t IMU_INT   = GPIO_NUM_0;  // (also BOOT)
    constexpr gpio_num_t BACKLIGHT = GPIO_NUM_6;
}

// ── Kept during sleep ────────────────────────────────────────────────────────
RTC_DATA_ATTR static uint32_t r_poll_ticks;      // RED_POLL_US in slow-clock ticks
RTC_DATA_ATTR static uint32_t r_polls_left;      // until a timed start; 0 = none
RTC_DATA_ATTR static uint32_t r_red_seen;        // wake_stub saw the red button down
RTC_DATA_ATTR static uint32_t r_timed_out;       // wake_stub: the timed start is due
RTC_DATA_ATTR static uint32_t r_test_mode;       // s3_sleep_test()
RTC_DATA_ATTR static uint32_t r_not_watching;    // sleeping without the motion sensor
RTC_DATA_ATTR static float    r_shake_g;         // the strength asked for: NVS is not open yet at a wake
RTC_DATA_ATTR static uint32_t r_polls;           // counts for s3_sleep_report()
RTC_DATA_ATTR static uint32_t r_checks, r_rejected;
#ifdef DEV_SCREEN_SERIAL
RTC_DATA_ATTR static uint32_t r_stub_runs, r_stub_cause;  // wake_stub ran; what woke it last
// The last movement checks: when each began after the start (ms), how long it
// took (ms), the strongest movement (1/100 g) and the turns counted
struct Check {
    uint16_t began, took, strongest;
    int16_t  turns;
};
RTC_DATA_ATTR static Check    r_log[12];
RTC_DATA_ATTR static uint32_t r_dark;                     // firmware starts that went back to sleep
static constexpr uint32_t     MAX_DARK = 60;              // then start anyway, so that a fault can be looked into
#endif

static bool        s_shaken = false;
static const char* s_reason = "power on or reset";

// Runs in RTC memory straight after a wake, before the flash is usable: it may
// use registers and RTC memory only. Returning starts the firmware.
static void RTC_IRAM_ATTR wake_stub() {
    esp_default_wake_deep_sleep();
#ifdef DEV_SCREEN_SERIAL
    r_stub_runs++;
    r_stub_cause = rtc_cntl_ll_get_wakeup_cause();
#endif
    if (!(rtc_cntl_ll_get_wakeup_cause() & RTC_TIMER_TRIG_EN)) {
        return;  // the motion sensor
    }
    r_polls++;

    // Red button: GPIO39 as an input with a pull-up
    uint32_t mux = READ_PERI_REG(IO_MUX_GPIO39_REG) & ~(MCU_SEL_M | FUN_PU | FUN_PD);
    mux |= (1 << MCU_SEL_S) | FUN_IE | (r_test_mode == 2 ? FUN_PD : FUN_PU);
    WRITE_PERI_REG(IO_MUX_GPIO39_REG, mux);
    for (volatile int i = 0; i < 1000; i = i + 1) {}  // for the pull-up to settle
    if (!(READ_PERI_REG(GPIO_IN1_REG) & (1 << (39 - 32)))) {
        r_red_seen = 1;
        return;
    }
    if (r_polls_left && --r_polls_left == 0) {
        r_timed_out = 1;
        return;
    }

    if (r_not_watching && (r_polls & 15) == 0) {
        return;  // every 16 s: the firmware tries the motion sensor again
    }

    // Back to sleep until the next look
    rtc_cntl_ll_set_wakeup_timer(rtc_cntl_ll_get_rtc_time() + r_poll_ticks);
    SET_PERI_REG_MASK(RTC_CNTL_STATE0_REG, RTC_CNTL_SLEEP_EN);
    for (volatile int i = 0; i < 200000; i = i + 1) {}
    // Still awake: start the firmware, which will sort it out
}

// ── Motion sensor: QMI8658 ───────────────────────────────────────────────────
namespace {
    constexpr uint8_t ADDR = 0x6B;
    constexpr uint8_t REG_CTRL1 = 0x02, REG_CTRL2 = 0x03, REG_CTRL7 = 0x08, REG_CTRL8 = 0x09, REG_CTRL9 = 0x0A;
    constexpr uint8_t REG_CAL1_L = 0x0B, REG_CAL1_H = 0x0C, REG_STATUSINT = 0x2D, REG_STATUS0 = 0x2E, REG_STATUS1 = 0x2F, REG_AX_L = 0x35;
    constexpr uint8_t REG_RESET     = 0x60;
    constexpr uint8_t AUTO_INC      = 0x40;  // CTRL1: registers in a row, low byte first
    constexpr uint8_t INT1_EN       = 0x08;  // CTRL1
    constexpr uint8_t RANGE_8G      = 2 << 4;
    constexpr float   COUNTS_PER_G  = 4096;
    constexpr uint8_t CMD_WRITE_WOM = 0x08;

    bool imu_reset() {
        s3_i2c_soft(false);
        if (s3_i2c_read(ADDR, 0x00) != 0x05) {  // who am I
            return false;
        }
        s3_i2c_write(ADDR, REG_RESET, 0xB0);
        delay(20);
        return s3_i2c_write(ADDR, REG_CTRL1, AUTO_INC) && s3_i2c_write(ADDR, REG_CTRL7, 0);
    }

    // Acceleration in g. Needs s3_i2c_soft(true)
    bool imu_read(float g[3]) {
        for (int tries = 0; tries < 6; tries++) {
            uint8_t d[6];
            if (s3_i2c_read(ADDR, REG_AX_L, d, sizeof(d))) {
                int16_t v[3];
                int     zeros = 0;
                for (int i = 0; i < 3; i++) {
                    v[i] = (int16_t)(d[2 * i] | d[2 * i + 1] << 8);
                    g[i] = v[i] / COUNTS_PER_G;
                    zeros += v[i] == 0;
                }
                if (zeros < 2) {  // else a junk reading
                    return true;
                }
            }
            delayMicroseconds(700);
        }
        return false;
    }

    // Start measuring, 125 samples a second. The sensor ignores this for a
    // while after a reset: repeat until readings arrive
    bool imu_measure() {
        if (!imu_reset()) {
            return false;
        }
        for (int i = 0; i < 20; i++) {
            s3_i2c_write(ADDR, REG_CTRL1, AUTO_INC);
            s3_i2c_write(ADDR, REG_CTRL2, RANGE_8G | 0x06);
            s3_i2c_write(ADDR, REG_CTRL7, 1);
            delay(20);
            int ready = s3_i2c_read(ADDR, REG_STATUS0);
            if (ready >= 0 && (ready & 1)) {
                s3_i2c_soft(true);
                float g[3];
                imu_read(g);  // the first reading is junk (12 g at rest)
                delay(20);
                return true;
            }
        }
        return false;
    }

    // Wait for bit 7 of STATUSINT (command finished) to be as given
    bool imu_command_state(bool done) {
        for (int i = 0; i < 50; i++) {
            int v = s3_i2c_read(ADDR, REG_STATUSINT);
            if (v >= 0 && !!(v & 0x80) == done) {
                return true;
            }
            delay(1);
        }
        return false;
    }

    // Watch for movement: INT1 rests high and goes low on movement
    bool imu_watch(uint8_t mg) {
        bool ok = imu_reset() &&                                     //
                  s3_i2c_write(ADDR, REG_CTRL8, 0x80) &&             // command state in STATUSINT, not on INT1
                  s3_i2c_write(ADDR, REG_CTRL2, RANGE_8G | 0x0D) &&  // low power, 21 samples a second
                  s3_i2c_write(ADDR, REG_CAL1_L, mg) &&              //
                  s3_i2c_write(ADDR, REG_CAL1_H, 0x80 | 4) &&        // INT1, rests high; ignore the first 4 samples
                  s3_i2c_write(ADDR, REG_CTRL9, CMD_WRITE_WOM) && imu_command_state(true) &&
                  s3_i2c_write(ADDR, REG_CTRL9, 0) && imu_command_state(false) &&  // acknowledge
                  s3_i2c_write(ADDR, REG_CTRL1, AUTO_INC | INT1_EN) &&             //
                  s3_i2c_write(ADDR, REG_CTRL7, 1);                                // accelerometer on
        if (!ok) {
            return false;
        }
        // The line can be low until the first samples are in: sleep only once
        // it has rested high for a while, or it would wake the S3 at once
        uint32_t start = millis(), high_since = start;
        while (millis() - high_since < 200) {
            if (!digitalRead(IMU_INT)) {
                high_since = millis();
                s3_i2c_read(ADDR, REG_STATUS1);  // being moved: end the signal
            }
            if (millis() - start > 2000) {
                return false;
            }
            delay(2);
        }
        return true;
    }

    // Let go of GPIO0, so that it is only the BOOT button again
    void imu_stop_watch() {
        s3_i2c_soft(false);
        s3_i2c_read(ADDR, REG_STATUS1);  // ends the signal
        s3_i2c_write(ADDR, REG_CTRL7, 0);
        s3_i2c_write(ADDR, REG_CTRL1, AUTO_INC);
    }

    // As imu_read(), but the middle one of the last three readings on each
    // axis: now and then a single reading is junk (zeros)
    bool imu_read_filtered(float g[3]) {
        static float last[2][3];
        static int   have = 0;
        float        now[3];
        if (!imu_read(now)) {
            return false;
        }
        for (int i = 0; i < 3; i++) {
            float a = last[0][i], b = last[1][i], c = now[i];
            g[i]       = std::max(std::min(a, b), std::min(std::max(a, b), c));
            last[0][i] = b;
            last[1][i] = c;
        }
        return have >= 2 || ++have > 2;  // the first two only fill it
    }

    // Several strong back-and-forth movements, in any direction
    class ShakeDetector {
        float    _need2;
        float    _rest[3];  // the slow part: gravity
        float    _last[3];  // the last strong movement
        float    _peak2;
        uint32_t _start, _strong, _fed;

    public:
        int  turns;
        bool shaken;

        void begin(const float g[3], float need) {
            _need2 = need * need;
            memcpy(_rest, g, sizeof(_rest));
            memset(_last, 0, sizeof(_last));
            _peak2 = 0;
            _start = _strong = _fed = millis();
            turns                   = -1;  // the first one is not a turn
            shaken                  = false;
        }
        float strongest() const { return sqrtf(_peak2); }
        bool  over() const {
            uint32_t now = millis();
            return shaken || (now - _start >= SHAKE_MS && (now - _strong >= 400 || now - _start >= SHAKE_MAX_MS));
        }
        void feed(const float g[3]) {
            uint32_t now    = millis();
            float    follow = std::min(0.005f * (now - _fed), 0.3f);
            _fed            = now;
            float move[3], size2 = 0, along = 0;
            for (int i = 0; i < 3; i++) {
                _rest[i] += (g[i] - _rest[i]) * follow;
                move[i] = g[i] - _rest[i];
                size2 += move[i] * move[i];
                along += move[i] * _last[i];
            }
            _peak2 = std::max(_peak2, size2);
            if (size2 < _need2) {
                return;
            }
            _strong = now;
            // Strong, and back the other way (or the first): whatever the
            // direction, also at an angle to the sensor's axes
            if (turns < 0 || along < 0) {
                memcpy(_last, move, sizeof(_last));
                shaken |= ++turns >= SHAKE_TURNS;
            }
        }
    };

    bool is_shaken() {
        if (!imu_measure()) {
            return false;
        }
        float g[3];
        for (int i = 0; !imu_read_filtered(g); i++) {
            if (i >= 20) {
                return false;
            }
            delay(8);
        }
        uint32_t      start = millis();
        ShakeDetector detector;
        detector.begin(g, r_shake_g);
        while (!detector.over()) {
            delay(8);
            if (imu_read_filtered(g)) {
                detector.feed(g);
            }
        }
#ifdef DEV_SCREEN_SERIAL
        r_log[r_checks % 12] = { (uint16_t)start, (uint16_t)(millis() - start), (uint16_t)(detector.strongest() * 100), (int16_t)detector.turns };
#endif
        return detector.shaken;
    }

    bool red_held() {
        pinMode(S3_RED_BTN, r_test_mode == 2 ? INPUT_PULLDOWN : INPUT_PULLUP);
        uint32_t start = millis();
        while (millis() - start < RED_CONFIRM_MS) {
            delay(5);
            if (digitalRead(S3_RED_BTN)) {
                return false;
            }
        }
        return true;
    }

    [[noreturn]] void sleep_now() {
        pinMode(IMU_INT, INPUT_PULLUP);
        // Without the sensor (or if it is still moving after 2 s) there is the
        // red button, and the sensor is tried again every 16 s
        bool watching = imu_watch(r_test_mode == 1 ? 1 : WAKE_MG);

        // Keep the backlight off while the pins have no power
        rtc_gpio_init(BACKLIGHT);
        rtc_gpio_set_direction(BACKLIGHT, RTC_GPIO_MODE_OUTPUT_ONLY);
        rtc_gpio_set_level(BACKLIGHT, 0);
        rtc_gpio_hold_en(BACKLIGHT);

        esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
        r_not_watching = !watching;
        if (watching) {
            rtc_gpio_init(IMU_INT);
            rtc_gpio_set_direction(IMU_INT, RTC_GPIO_MODE_INPUT_ONLY);
            rtc_gpio_pulldown_dis(IMU_INT);
            rtc_gpio_pullup_en(IMU_INT);
            esp_sleep_enable_ext0_wakeup(IMU_INT, 0);
        }
        esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
        esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_SLOW_MEM, ESP_PD_OPTION_ON);
        esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_FAST_MEM, ESP_PD_OPTION_ON);
        r_poll_ticks = ((uint64_t)RED_POLL_US << RTC_CLK_CAL_FRACT) / REG_READ(RTC_SLOW_CLK_CAL_REG);
        r_red_seen   = 0;
        r_timed_out  = 0;
        esp_sleep_enable_timer_wakeup(RED_POLL_US);
        esp_set_deep_sleep_wake_stub(wake_stub);
        esp_deep_sleep_start();
        while (true) {}
    }
}

// Backlight off until the display has its first picture: with the pin left
// open the panel glows grey while it is being reset
static void backlight_off() {
    rtc_gpio_hold_dis(BACKLIGHT);
    rtc_gpio_deinit(BACKLIGHT);
    pinMode(BACKLIGHT, OUTPUT);
    digitalWrite(BACKLIGHT, LOW);
}

void s3_check_wake() {
    esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    if (cause == ESP_SLEEP_WAKEUP_UNDEFINED) {
        r_test_mode = r_polls = r_checks = r_rejected = 0;
        backlight_off();
        return;
    }
    s3_i2c_begin();
    rtc_gpio_deinit(IMU_INT);
    bool start = false;
    if (r_timed_out) {
        s_reason = "timer";
        start    = true;
        s_shaken = r_test_mode == 3;
    } else if (r_red_seen) {
        s_reason = "red button";
        start    = red_held();
    } else if (cause == ESP_SLEEP_WAKEUP_EXT0) {
        r_checks++;
        s_reason = "shake";
        start = s_shaken = is_shaken();
        if (!start) {
            r_rejected++;
        }
    }
#ifdef DEV_SCREEN_SERIAL
    if (!start && ++r_dark >= MAX_DARK) {
        s_reason = "test limit";
        start    = true;
    }
#endif
    if (!start) {
        sleep_now();
    }
    imu_stop_watch();
    backlight_off();
    r_test_mode = 0;
}

void s3_power_off(uint32_t wake_after_s) {
    r_polls_left = wake_after_s;
    r_shake_g    = SHAKE_G[shake_effort - 1];
    r_polls = r_checks = r_rejected = 0;
#ifdef DEV_SCREEN_SERIAL
    r_stub_runs = r_stub_cause = r_dark = 0;
    memset(r_log, 0, sizeof(r_log));
#endif
    sleep_now();
}

bool s3_woken_by_shake() {
    return s_shaken;
}

// ── Trying out a shake, on the Shake to Wake screen ──────────────────────────
// The same check as after a real wake, without waiting in it
static ShakeDetector s_try;
static bool          s_trying;       // a movement is being looked at
static uint32_t      s_try_from;     // when its check begins
static bool          s_try_begun;
static float         s_before[3];    // the reading that movement is measured against
static uint32_t      s_before_ms;

bool s3_shake_try_begin() {
    s_trying    = false;
    s_before_ms = 0;
    return imu_measure();
}

void s3_shake_try_end() {
    imu_stop_watch();
}

ShakeTry s3_shake_try() {
    // The pendant needs this long to start up and begin the check
    static constexpr uint32_t START_MS = 350;
    static uint32_t           read_ms  = 0;
    uint32_t                  now      = millis();
    float                     g[3];
    if (now - read_ms < 8) {
        return ShakeTry::Nothing;
    }
    read_ms = now;
    if (!imu_read_filtered(g)) {
        return ShakeTry::Nothing;
    }
    if (!s_trying) {
        // As the sensor does it: compare readings 1/21 s apart
        if (s_before_ms && now - s_before_ms < 48) {
            return ShakeTry::Nothing;
        }
        bool moved = false;
        for (int i = 0; i < 3; i++) {
            moved |= s_before_ms && fabsf(g[i] - s_before[i]) * 1000 > WAKE_MG;
            s_before[i] = g[i];
        }
        s_before_ms = now;
        if (!moved) {
            return ShakeTry::Nothing;
        }
        s_trying    = true;
        s_try_begun = false;
        s_try_from  = now + START_MS;
        return ShakeTry::Moving;
    }
    if (!s_try_begun) {
        if ((int32_t)(now - s_try_from) >= 0) {
            s_try_begun = true;
            s_try.begin(g, SHAKE_G[shake_effort - 1]);
        }
        return ShakeTry::Moving;
    }
    s_try.feed(g);
    if (!s_try.over()) {
        return ShakeTry::Moving;
    }
    s_trying    = false;
    s_before_ms = 0;
#ifdef DEV_SCREEN_SERIAL
    Serial.printf("try: %s, strongest %.2f g, turns %d\n", s_try.shaken ? "wakes" : "no", s_try.strongest(), s_try.turns);
#endif
    if (!s_try.shaken && s_try.strongest() < WAKE_MG / 1000.0f) {
        return ShakeTry::Nothing;  // only a bump, over before the check
    }
    return s_try.shaken ? ShakeTry::Wakes : ShakeTry::TooGentle;
}

float s3_shake_try_strongest() {
    return s_try.strongest();
}
float s3_shake_needed() {
    return SHAKE_G[shake_effort - 1];
}

#ifdef DEV_SCREEN_SERIAL
const char* s3_kept_on    = "nothing yet";
uint32_t    s3_kept_on_ms = 0;
void s3_sleep_test(int mode) {
    r_test_mode = mode;
}
// How often a motion sensor read fails or stalls
void s3_bus_test(int s) {
    bool     ok    = imu_measure();
    uint32_t start = millis(), reads = 0, failed = 0, retried = 0, longest = 0, zeros = 0;
    while (millis() - start < (uint32_t)s * 1000) {
        float    g[3] = { 0, 0, 1 };
        uint8_t  d[6];
        retried += !s3_i2c_read(ADDR, REG_AX_L, d, sizeof(d));
        uint32_t t    = micros();
        bool     good = imu_read(g);
        longest       = std::max<uint32_t>(longest, micros() - t);
        reads++;
        failed += !good;
        zeros += good && fabsf(g[0]) + fabsf(g[1]) + fabsf(g[2]) < 0.4f;
        delay(5);
    }
    imu_stop_watch();
    Serial.printf("bus test: ok %d, %u reads, %u single failures, %u failed after retries, longest %u us, %u zeros\n", ok, reads,
                  retried, failed, longest, zeros);
}
void s3_motion_record(int s) {
    uint32_t before = millis();
    bool     ok     = imu_measure();
    Serial.printf("measuring %d after %u ms\n", ok, (unsigned)(millis() - before));
    Serial.setTxTimeoutMs(20);
    uint32_t start = millis(), t = 0;
    while ((t = millis() - start) < (uint32_t)s * 1000) {
        delay(7);
        float g[3];
        if (imu_read(g)) {
            Serial.printf("%u %d %d %d\n", t, (int)(g[0] * 100), (int)(g[1] * 100), (int)(g[2] * 100));
        }
    }
    Serial.println("end");
    Serial.setTxTimeoutMs(1);
    imu_stop_watch();
}
void s3_sleep_report() {
    Serial.printf("kept on by: %s, after %u ms\n", s3_kept_on, s3_kept_on_ms);
    Serial.printf("started by: %s; in the last sleep: %u looks at red, %u movement checks, %u not a shake\n", s_reason, r_polls,
                  r_checks, r_rejected);
    Serial.printf("stub ran %u times, last cause %x; %u dark starts; cause now %d; ticks %u\n", r_stub_runs, r_stub_cause, r_dark,
                  (int)esp_sleep_get_wakeup_cause(), r_poll_ticks);
    for (uint32_t n = r_checks > 11 ? r_checks - 11 : 1; n <= r_checks; n++) {
        const Check& c = r_log[n % 12];
        Serial.printf("check %u: began %u ms, took %u ms, strongest %u.%02u g, turns %d\n", n, c.began, c.took, c.strongest / 100,
                      c.strongest % 100, c.turns);
    }
}
#endif
