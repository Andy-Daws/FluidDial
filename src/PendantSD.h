// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// The CYD's own micro-SD card (socket on VSPI: SCK 18, MISO 19, MOSI 23,
// CS 5, apart from the display's HSPI). Not FluidNC's card: the pendant
// keeps its working copy of the job file here (RunCode.h), so files of any
// size can be scanned without holding them in RAM. Everything works without
// a card, with the RAM limits.
//
// A mounted card holds about 10 KB of heap (the FAT buffers, for one open
// file: open only one at a time), and an open file ~3 KB more, which the
// home menu needs for its icon copies; so it is mounted only while in use
// (RunCode: from the scan until the lines are dropped) and released after.

#pragma once

#ifdef S3_PENDANT  // the S3 board's socket is on the SD/MMC pins
#    include <SD_MMC.h>
#    define PSD_FS SD_MMC
#else
#    include <SD.h>
#    define PSD_FS SD
#endif

// Mount the card if it is not mounted (tried again, at most every 10 s,
// while there is no card, so one put in later is found). True if mounted.
bool psd_mount();
// Mounted and usable
bool psd_ready();
// A read or write failed: unmount, so the next psd_mount() tries again
void psd_failed();
// Done with the card for now: unmount, giving its memory back
void psd_release();

// Folder on the card for the pendant's files
#define PSD_DIR "/pendant"
