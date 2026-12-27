// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// thcdisplay build: the THC link over the P1 cable (ThcWire.h), in place of
// ThcLink.cpp's ESP-NOW one. The same ThcLink.h calls, so THC.cpp and
// THCSetupScene.cpp are used as they are. Pairing does not exist here.

#include "../ThcLink.h"
#include "../FluidNCModel.h"  // inInches
#include "../THC.h"
#include "../ThcLinkProtocol.h"
#include "../ThcWire.h"

#include <Arduino.h>
#include <cmath>
#include <cstring>

using namespace thclink;

namespace {
    // P1's pins are the ESP32's UART0 pins. As in the pendant's wired mode
    // they are used the other way round: receive on the one marked TX
    // (GPIO1), send on the one marked RX (GPIO3). The controller matches.
    constexpr int PIN_RECEIVE = 1;
    constexpr int PIN_SEND    = 3;

    constexpr uint32_t NOTICE_MS = 3000;

    thcwire::Decoder decoder;
    bool             running       = false;
    uint32_t         last_hello_ms = 0;

    bool     have_nonce = false;
    uint32_t thc_nonce  = 0;
    bool     want_send[NUM_THC_PARAMS] = {};
    bool     in_flight      = false;
    Set      flight         = {};
    uint8_t  flight_tries   = 0;
    uint32_t flight_sent_ms = 0;
    uint16_t next_seq       = 1;

    const char* notice    = nullptr;
    uint32_t    notice_ms = 0;

    void set_notice(const char* text) {
        notice    = text;
        notice_ms = millis();
    }

    void send(const void* packet, size_t len) {
        uint8_t      frame[thcwire::MAX_FRAME];
        const size_t n = thcwire::encode(packet, len, frame);
        Serial.write(frame, n);
    }

    void send_flight() {
        send(&flight, sizeof(flight));
        flight_sent_ms = millis();
        ++flight_tries;
    }

    // One SET at a time, each with the THC's newest nonce
    void start_next_set() {
        if (in_flight || !have_nonce) {
            return;
        }
        for (int p = 0; p < NUM_THC_PARAMS; ++p) {
            if (!want_send[p]) {
                continue;
            }
            want_send[p]   = false;
            flight         = {};
            flight.type    = PKT_SET;
            flight.version = VERSION;
            flight.seq     = next_seq++;
            flight.param   = (uint8_t)p;
            flight.value   = thc_params[p];
            flight.nonce   = thc_nonce;
            in_flight      = true;
            flight_tries   = 0;
            send_flight();
            return;
        }
    }

    void take_value(int p, float v) {
        if (std::isfinite(v) && fabsf(v - thc_params[p]) >= 1e-4f) {
            thc_params[p] = v;
            thc_cache_param(p);
        }
    }

    void on_status(const Status& s) {
        ThcStatus t;
        t.state         = s.state <= (uint8_t)ThcState::Fault ? (ThcState)s.state : ThcState::Fault;
        t.arc_v         = s.arc_v;
        t.target_v      = s.target_v;
        t.z_mm          = s.z_mm;
        t.speed_mm_min  = s.speed_mm_min;
        t.thresh_mm_min = s.thresh_mm_min;
        t.arc_ok        = s.flags & STATUS_ARC_OK;
        thc_status_received(t);
        inInches = s.flags & STATUS_IMPERIAL;  // the THC's units: there is no FluidNC here to ask

        // The THC's settings are the reference
        for (int p = 0; p < NUM_THC_PARAMS && p < NUM_PARAMS; ++p) {
            if (p != thc_editing_param && !want_send[p] && !(in_flight && flight.param == p)) {
                take_value(p, s.params[p]);
            }
        }
        thc_nonce  = s.nonce;
        have_nonce = true;
        start_next_set();
    }

    void on_set_reply(const SetReply& r) {
        if (!in_flight || r.seq != flight.seq) {
            return;
        }
        in_flight = false;
        switch ((Result)r.result) {
            case Result::Ok: break;
            case Result::Busy: set_notice("THC busy: try after cut"); break;
            case Result::OutOfRange: set_notice("THC: value out of range"); break;
            default: set_notice("THC refused the setting"); break;
        }
        if (r.param < NUM_THC_PARAMS && r.param != thc_editing_param && !want_send[r.param]) {
            take_value(r.param, r.value);
        }
        have_nonce = false;  // the THC has a new one now: wait for its STATUS
    }

    void handle(const uint8_t* d, size_t len) {
        if (len < 2 || d[1] != VERSION) {
            return;
        }
        if (d[0] == PKT_STATUS && len == sizeof(Status)) {
            Status s;
            memcpy(&s, d, sizeof(s));
            on_status(s);
        } else if (d[0] == PKT_SET_REPLY && len == sizeof(SetReply)) {
            SetReply r;
            memcpy(&r, d, sizeof(r));
            on_set_reply(r);
        }
    }
}

void thc_link_init() {
    Serial.setRxBufferSize(512);  // a screen redraw can take a few STATUS frames' time
    Serial.begin(thcwire::BAUD, SERIAL_8N1, PIN_RECEIVE, PIN_SEND);
    running = true;
}

void thc_link_poll() {
    if (!running) {
        return;
    }
    for (int n = Serial.available(); n > 0; --n) {
        if (decoder.feed((uint8_t)Serial.read())) {
            handle(decoder.data(), decoder.size());
        }
    }
    uint32_t now = millis();
    if (now - last_hello_ms >= HELLO_INTERVAL) {
        last_hello_ms = now;
        Hello h       = { PKT_HELLO, VERSION, 0 };
        send(&h, sizeof(h));
    }
    // Resend an unanswered SET: the THC answers a repeat without applying it twice
    if (in_flight && now - flight_sent_ms >= SET_RETRY) {
        if (flight_tries < SET_TRIES) {
            send_flight();
        } else {
            in_flight  = false;
            have_nonce = false;
            set_notice("THC did not answer");
        }
    }
}

bool thc_link_running() {
    return running;
}

bool thc_link_paired() {
    return true;
}

// Only while the THC is heard: a change made with no THC is not kept for
// later, and the THC's own value comes back with its next report
void thc_link_send_param(int p) {
    if (p < 0 || p >= NUM_THC_PARAMS) {
        return;
    }
    if (!thc_linked()) {
        set_notice("No link: not changed");
        return;
    }
    want_send[p] = true;
    start_next_set();
}

const char* thc_link_notice() {
    if (notice && millis() - notice_ms < NOTICE_MS) {
        return notice;
    }
    notice = nullptr;
    return nullptr;
}
