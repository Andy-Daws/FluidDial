// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// I2C reads made with plain pin changes. While the QMI8658 motion sensor is
// measuring, a transfer with it fails now and then; the ESP32's I2C driver
// then waits a whole second. Here a failure costs about a millisecond.
// Use in place of Wire, not beside it: Wire.end() first.

#pragma once

#include <Arduino.h>
#include <driver/gpio.h>

class SoftI2C {
public:
    SoftI2C(int sda, int scl) : _sda((gpio_num_t)sda), _scl((gpio_num_t)scl) {}

    void begin() {
        for (gpio_num_t pin : { _sda, _scl }) {
            gpio_reset_pin(pin);
            gpio_set_level(pin, 1);
            gpio_set_direction(pin, GPIO_MODE_INPUT_OUTPUT_OD);
            gpio_set_pull_mode(pin, GPIO_PULLUP_ONLY);
        }
        recover();
    }
    void end() {
        gpio_reset_pin(_sda);
        gpio_reset_pin(_scl);
    }

    // Read n registers from reg on. False if the sensor did not answer.
    bool read(uint8_t addr, uint8_t reg, uint8_t* data, int n) {
        bool ok = start() && put(addr << 1) && put(reg) && start() && put(addr << 1 | 1);
        for (int i = 0; ok && i < n; i++) {
            ok = get(data[i], i < n - 1);
        }
        return finish(ok);
    }

    bool write(uint8_t addr, const uint8_t* data, int n) {
        bool ok = start() && put(addr << 1);
        for (int i = 0; ok && i < n; i++) {
            ok = put(data[i]);
        }
        return finish(ok);
    }
private:
    gpio_num_t _sda, _scl;

    bool finish(bool ok) {
        stop();
        if (!ok) {
            recover();
        }
        return ok;
    }
    static void half() { delayMicroseconds(2); }
    void        sda(int v) { gpio_set_level(_sda, v); }
    void        low() { gpio_set_level(_scl, 0); }
    // Let the clock go high, and wait for it: the sensor may hold it low
    bool high() {
        gpio_set_level(_scl, 1);
        for (int i = 0; i < 200; i++) {
            if (gpio_get_level(_scl)) {
                return true;
            }
            delayMicroseconds(1);
        }
        return false;
    }

    bool start() {
        sda(1);
        half();
        if (!high()) {
            return false;
        }
        half();
        if (!gpio_get_level(_sda)) {  // held by the sensor
            return false;
        }
        sda(0);
        half();
        low();
        return true;
    }
    void stop() {
        low();
        sda(0);
        half();
        high();
        half();
        sda(1);
        half();
    }
    bool bit_out(int v) {
        sda(v);
        half();
        bool ok = high();
        half();
        low();
        return ok;
    }
    bool bit_in(int& v) {
        sda(1);
        half();
        bool ok = high();
        half();
        v = gpio_get_level(_sda);
        low();
        return ok;
    }
    bool put(uint8_t b) {
        bool ok = true;
        for (int i = 7; i >= 0; i--) {
            ok &= bit_out((b >> i) & 1);
        }
        int nack = 1;
        ok &= bit_in(nack);
        return ok && !nack;
    }
    bool get(uint8_t& b, bool more) {
        bool ok = true;
        b       = 0;
        for (int i = 0; i < 8; i++) {
            int v = 1;
            ok &= bit_in(v);
            b = b << 1 | v;
        }
        return bit_out(more ? 0 : 1) && ok;
    }
    // Clock out whatever the sensor is in the middle of sending
    void recover() {
        sda(1);
        for (int i = 0; i < 9; i++) {
            low();
            half();
            high();
            half();
        }
        stop();
    }
};
