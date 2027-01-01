// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// The pendant's own SD card: see PendantSD.h.

#include "PendantSD.h"
#include "System.h"
#include <SPI.h>

namespace {
#ifdef S3_PENDANT
    constexpr int SD_CLK = 11, SD_CMD = 10, SD_D0 = 9;  // (CS is set high in s3/HardwareS3.cpp)
#else
    constexpr int      SD_SCK = 18, SD_MISO = 19, SD_MOSI = 23, SD_CS = 5;
    constexpr uint32_t SD_HZ  = 4000000;  // 4 MHz: safe with the CYD's long traces
#endif
    // Files open at once. Each costs ~4 KB of RAM while mounted (the FAT
    // library's per-file buffer), so the pendant opens one at a time
    constexpr uint8_t  SD_MAX_FILES = 1;

#ifndef S3_PENDANT
    SPIClass _spi(VSPI);
    bool     _spi_on  = false;
#endif
    bool     _mounted = false;
    uint32_t _tried   = 0;  // millis() of the last failed mount, or 0
    // With no card a mount attempt takes a while: not more often than this
    constexpr uint32_t RETRY_MS = 10000;
}

bool psd_mount() {
    if (_mounted) {
        return true;
    }
    if (_tried && millis() - _tried < RETRY_MS) {
        return false;
    }
#ifdef S3_PENDANT
    SD_MMC.setPins(SD_CLK, SD_CMD, SD_D0);
    _mounted = SD_MMC.begin("/sd", true, false, SDMMC_FREQ_DEFAULT, SD_MAX_FILES);  // true: one data line
#else
    if (!_spi_on) {
        _spi.begin(SD_SCK, SD_MISO, SD_MOSI, SD_CS);
        _spi_on = true;
    }
    _mounted = SD.begin(SD_CS, _spi, SD_HZ, "/sd", SD_MAX_FILES);
#endif
    if (_mounted) {
        if (!PSD_FS.exists(PSD_DIR)) {
            PSD_FS.mkdir(PSD_DIR);
        }
        mem_mark("SD card mounted");
        _tried = 0;
    } else {
        _tried = millis() | 1;
    }
    return _mounted;
}

bool psd_ready() {
    return _mounted;
}

void psd_release() {
    if (_mounted) {
        PSD_FS.end();
        _mounted = false;
    }
}

void psd_failed() {
    if (_mounted) {
        dbg_println("SD card failed: unmounted");
        PSD_FS.end();
        _mounted = false;
    }
}
