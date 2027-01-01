// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// See SoundS3.h. The codec's register values are those of Espressif's es8311
// driver for 16 kHz with a 4.096 MHz master clock.

#include "SoundS3.h"
#include "HardwareS3.h"
#include "../Beeper.h"
#include <Arduino.h>
#include <driver/i2s.h>

static constexpr uint8_t   ADDR_ES8311 = 0x18;
static constexpr i2s_port_t PORT       = I2S_NUM_0;
static constexpr int       RATE        = 16000;
static constexpr int       PIN_MCLK = 44, PIN_BCLK = 13, PIN_LRCK = 15, PIN_DOUT = 16;
static constexpr uint8_t   VOLUME      = 0xBF;  // 0 dB; 0.5 dB a step

// Above 1 flattens the top of the sine: louder, but harsh
float s3_sound_drive = 1;
float s3_sound_level = 0.94f;  // chosen by ear: loud and still clean

static struct {
    int count, hz, on_ms, off_ms;
} s_row;
static volatile bool s_stop = false, s_done = false;
static bool          s_on = false;  // driver, codec and amplifier are on

static bool codec_on() {
    auto w = [](uint8_t reg, uint8_t v) { return s3_i2c_write(ADDR_ES8311, reg, v); };
    if (!w(0x00, 0x1F)) {
        return false;
    }
    delay(20);
    return w(0x00, 0x00) && w(0x00, 0x80) &&                                                         // power on, slave
           w(0x01, 0x3F) && w(0x02, 0x00) && w(0x03, 0x10) && w(0x04, 0x10) && w(0x05, 0x00) &&      // clocks
           w(0x06, 0x03) && w(0x07, 0x00) && w(0x08, 0xFF) &&                                        //
           w(0x09, 0x0C) && w(0x0A, 0x0C) &&                                                         // I2S, 16 bits
           w(0x0D, 0x01) && w(0x12, 0x00) && w(0x13, 0x10) && w(0x37, 0x08) && w(0x32, VOLUME);      // DAC and output
}
static void codec_off() {
    static const uint8_t off[][2] = { { 0x32, 0x00 }, { 0x0E, 0xFF }, { 0x12, 0x02 }, { 0x14, 0x00 }, { 0x0D, 0xFA }, { 0x45, 0x01 } };
    for (auto& r : off) {
        s3_i2c_write(ADDR_ES8311, r[0], r[1]);
    }
}

static void play_task(void*) {
    static int16_t block[2 * 160];  // 10 ms, left and right
    const int      on = s_row.on_ms / 10, all = on + s_row.off_ms / 10;
    float          phase = 0;
    // 100 ms of silence last, to push the sound out of the buffers
    for (int n = 0; n < s_row.count * all + 10 && !s_stop; n++) {
        bool tone = n < s_row.count * all && n % all < on;
        for (int i = 0; i < 160; i++) {
            float level = 0;
            if (tone) {
                // soft edges: no clicks
                int at = (n % all) * 160 + i, left = on * 160 - at;
                level = std::min(1.0f, std::min(at, left) / 80.0f);
                float v = s3_sound_drive * sinf(phase);
                level *= std::max(-1.0f, std::min(1.0f, v)) * 32000 * s3_sound_level;
                phase += 2 * PI * s_row.hz / RATE;
                if (phase > 2 * PI) {
                    phase -= 2 * PI;
                }
            }
            block[2 * i] = block[2 * i + 1] = (int16_t)level;
        }
        size_t written;
        i2s_write(PORT, block, sizeof(block), &written, pdMS_TO_TICKS(200));
    }
    s_done = true;
    vTaskDelete(nullptr);
}

static void all_off() {
    s3_speaker_amp(false);
    codec_off();
    i2s_driver_uninstall(PORT);
    for (int pin : { PIN_MCLK, PIN_BCLK, PIN_LRCK, PIN_DOUT }) {
        gpio_reset_pin((gpio_num_t)pin);
    }
    s_on = false;
}

bool s3_beep(int count, int hz, int on_ms, int off_ms) {
    if (s_on) {
        return true;
    }
    i2s_config_t c         = {};
    c.mode                 = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    c.sample_rate          = RATE;
    c.bits_per_sample      = I2S_BITS_PER_SAMPLE_16BIT;
    c.channel_format       = I2S_CHANNEL_FMT_RIGHT_LEFT;
    c.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    c.dma_buf_count        = 4;
    c.dma_buf_len          = 160;
    c.tx_desc_auto_clear   = true;  // silence if the task is late
    c.mclk_multiple        = I2S_MCLK_MULTIPLE_256;
    i2s_pin_config_t pins  = {};
    pins.mck_io_num        = PIN_MCLK;
    pins.bck_io_num        = PIN_BCLK;
    pins.ws_io_num         = PIN_LRCK;
    pins.data_out_num      = PIN_DOUT;
    pins.data_in_num       = I2S_PIN_NO_CHANGE;
    if (i2s_driver_install(PORT, &c, 0, nullptr) != ESP_OK) {
        return false;
    }
    s_on   = true;
    s_row  = { count, hz, on_ms, off_ms };
    s_stop = s_done = false;
    if (i2s_set_pin(PORT, &pins) != ESP_OK || !codec_on() || !s3_speaker_amp(true) ||
        xTaskCreatePinnedToCore(play_task, "beep", 3072, nullptr, 3, nullptr, 0) != pdPASS) {
        all_off();
        return false;
    }
    return true;
}

void s3_sound_poll() {
    if (s_on && s_done) {
        all_off();
    }
}
void s3_sound_stop() {
    if (!s_on) {
        return;
    }
    s_stop = true;
    for (int i = 0; i < 60 && !s_done; i++) {
        delay(5);
    }
    all_off();
}
bool s3_sound_playing() {
    return s_on;
}

// Beeper.h
void beep(int count, int hz, int on_ms, int off_ms) {
    s3_beep(count, hz, on_ms, off_ms);
}
void beep_stop() {
    s3_sound_stop();
}
void beep_poll() {
    s3_sound_poll();
}
