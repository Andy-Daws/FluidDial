// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// The ESP-NOW link to the SmartTHC-ESP32 torch height controller: pairing,
// its status reports (into thc_status) and its settings (thc_params).
// Packet formats and rules: ThcLinkProtocol.h (shared with SmartTHC-ESP32).
//
// ESP-NOW mode only: PeerLink.cpp starts it (thc_link_init() from
// espnow_init()), polls it (thc_link_poll() from espnow_poll()) and passes
// it the THC's packets from its receive callback. In UART mode none of this
// runs: the THC screens show No link and the THC uses its saved settings.
//
// The THC's settings are the reference. Its STATUS carries the seven in use;
// they replace the pendant's copy (and its NVS cache), except a setting being
// edited or one whose SET is still waiting for an answer.

#pragma once

#include <stdint.h>

enum class ThcPairState : uint8_t {
    Idle,        // not pairing
    Searching,   // broadcasting the pairing request
    Confirming,  // the THC answered; waiting for its first encrypted STATUS
    Done,        // paired
};

void thc_link_init();  // PeerLink.cpp, once ESP-NOW is up
void thc_link_poll();  // PeerLink.cpp, every espnow_poll()
void thc_link_on_receive(const uint8_t* mac, const uint8_t* data, int len);  // Wi-Fi task

bool         thc_link_running();  // ESP-NOW mode and started
bool         thc_link_paired();
const char*  thc_link_thc_mac();       // "aa:bb:...", or "" if not paired
const char*  thc_link_thc_firmware();  // from the last pairing, or ""
void         thc_link_start_pairing();
void         thc_link_cancel_pairing();
ThcPairState thc_link_pair_state();
void         thc_link_forget();

// Send thc_params[p] to the THC (after THC Setup stores it)
void thc_link_send_param(int p);

// A short message about the last SET ("THC busy ..."), for a few seconds
const char* thc_link_notice();
