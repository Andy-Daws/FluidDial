// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Driver for the AXS15231B display controller over QSPI (the Waveshare
// ESP32-S3-Touch-LCD-3.5B). Whole frames only: over QSPI the controller
// cannot start writing part-way down the screen.

#pragma once

#include <Arduino.h>
#include <driver/spi_master.h>
#include <esp_heap_caps.h>
#include "axs_init.h"

class AxsPanel {
public:
    static constexpr int WIDTH = 320, HEIGHT = 480;

    bool begin(int hz) {
        pinMode(CS, OUTPUT);
        digitalWrite(CS, HIGH);
        spi_bus_config_t b = {};
        b.mosi_io_num      = 1;
        b.miso_io_num      = 2;
        b.quadwp_io_num    = 3;
        b.quadhd_io_num    = 4;
        b.sclk_io_num      = 5;
        b.data4_io_num = b.data5_io_num = b.data6_io_num = b.data7_io_num = -1;
        b.max_transfer_sz = CHUNK + 8;
        b.flags           = SPICOMMON_BUSFLAG_MASTER;
        if (spi_bus_initialize(SPI2_HOST, &b, SPI_DMA_CH_AUTO) != ESP_OK) {
            return false;
        }
        spi_device_interface_config_t d = {};
        d.command_bits                  = 8;
        d.address_bits                  = 24;
        d.clock_speed_hz                = hz;
        d.spics_io_num                  = -1;
        d.queue_size                    = 2;
        d.flags                         = SPI_DEVICE_HALFDUPLEX;
        if (spi_bus_add_device(SPI2_HOST, &d, &_dev) != ESP_OK) {
            return false;
        }
        for (auto& p : _buf) {
            p = (uint8_t*)heap_caps_malloc(CHUNK, MALLOC_CAP_DMA);
            if (!p) {
                return false;
            }
        }
        command(0x01);  // software reset
        delay(200);
        // axs_init: command, number of data bytes, delay in ms, data...
        for (size_t i = 0; i < sizeof(axs_init);) {
            uint8_t c = axs_init[i], n = axs_init[i + 1], wait = axs_init[i + 2];
            command(c, axs_init + i + 3, n);
            delay(wait);
            i += 3 + n;
        }
        uint8_t madctl = 0;
        command(0x36, &madctl, 1);
        command(0x20);  // inversion off
        return true;
    }

    // Display off and controller asleep
    void sleep() {
        command(0x28);
        delay(20);
        command(0x10);
        delay(120);
    }

    // Send a whole frame: WIDTH x HEIGHT big-endian RGB565 (about 16 ms at 40 MHz)
    bool push(const uint8_t* px) {
        static const uint8_t cols[] = { 0, 0, (WIDTH - 1) >> 8, (WIDTH - 1) & 0xFF };
        static const uint8_t rows[] = { 0, 0, (HEIGHT - 1) >> 8, (HEIGHT - 1) & 0xFF };
        command(0x2A, cols, 4);
        command(0x2B, rows, 4);
        command(0x2C);

        const int          total = WIDTH * HEIGHT * 2;
        int                sent = 0, k = 0, waiting = 0;
        bool               ok = true;
        spi_transaction_t* done;
        digitalWrite(CS, LOW);
        while (sent < total) {
            if (waiting == 2) {
                ok &= spi_device_get_trans_result(_dev, &done, portMAX_DELAY) == ESP_OK;
                waiting--;
            }
            int n = min((int)CHUNK, total - sent);
            memcpy(_buf[k], px + sent, n);  // PSRAM -> DMA memory
            auto& t      = _trans[k];
            t            = {};
            t.base.flags = SPI_TRANS_MODE_QIO;
            if (sent == 0) {
                t.base.cmd  = 0x32;
                t.base.addr = 0x003C00;
            } else {  // the rest of the same write: no command or address
                t.base.flags |= SPI_TRANS_VARIABLE_CMD | SPI_TRANS_VARIABLE_ADDR | SPI_TRANS_VARIABLE_DUMMY;
            }
            t.base.tx_buffer = _buf[k];
            t.base.length    = n * 8;
            if (spi_device_queue_trans(_dev, &t.base, portMAX_DELAY) == ESP_OK) {
                waiting++;
            } else {
                ok = false;
            }
            sent += n;
            k ^= 1;
        }
        while (waiting > 0) {
            ok &= spi_device_get_trans_result(_dev, &done, portMAX_DELAY) == ESP_OK;
            waiting--;
        }
        digitalWrite(CS, HIGH);
        return ok;
    }

private:
    static constexpr int  CS    = 12;
    static constexpr int  CHUNK = 16000;
    spi_device_handle_t   _dev  = nullptr;
    uint8_t*              _buf[2] = {};
    spi_transaction_ext_t _trans[2];

    void command(uint8_t c, const uint8_t* data = nullptr, int n = 0) {
        uint8_t tmp[32] = {};
        if (n > (int)sizeof(tmp)) {
            n = sizeof(tmp);
        }
        if (data) {
            memcpy(tmp, data, n);
        }
        spi_transaction_t t = {};
        t.cmd               = 0x02;
        t.addr              = (uint32_t)c << 8;
        t.length            = n * 8;
        t.tx_buffer         = n ? tmp : nullptr;
        digitalWrite(CS, LOW);
        spi_device_polling_transmit(_dev, &t);
        digitalWrite(CS, HIGH);
    }
};
