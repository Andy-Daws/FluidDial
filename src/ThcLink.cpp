// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// The THC link: see ThcLink.h and ThcLinkProtocol.h.

#include "ThcLink.h"
#include "ESPNowCrypto.h"
#include "THC.h"
#include "ThcLinkProtocol.h"
#include "System.h"  // dbg_printf

#include <Arduino.h>
#include <Preferences.h>
#include <esp_now.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <mbedtls/sha256.h>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

using namespace thclink;

namespace {
    constexpr char     PREF_NAMESPACE[]  = "thclink";
    constexpr int      RX_QUEUE_DEPTH    = 8;
    constexpr int      MAX_PER_POLL      = 4;
    constexpr uint32_t CONFIRM_TIMEOUT   = 4000;
    constexpr uint32_t NOTICE_MS         = 3000;
    const uint8_t      BROADCAST_MAC[6]  = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };

    struct RxPacket {
        uint8_t src[6];
        uint8_t len;
        uint8_t data[250];
    };

    QueueHandle_t rx_queue = nullptr;
    bool          running  = false;
    uint8_t       own_mac[6] = {};

    // The pairing in use
    bool    paired = false;
    uint8_t thc_mac[6] = {};
    uint8_t lmk[16] = {};
    char    thc_mac_text[18] = "";
    char    thc_firmware[12] = "";

    // Pairing in progress
    ThcPairState pair_state = ThcPairState::Idle;
    uint8_t      my_private[ESPNowCrypto::ECDH_PRIVATE_KEY_SIZE] = {};
    PairRequest  request = {};
    uint32_t     last_request_ms = 0;
    uint8_t      cand_mac[6] = {};
    uint8_t      cand_lmk[16] = {};
    char         cand_firmware[12] = "";
    uint32_t     confirm_since_ms = 0;

    uint32_t last_hello_ms = 0;

    // The THC's SET nonce (from its last STATUS) and the SETs waiting
    bool     have_nonce = false;
    uint32_t thc_nonce = 0;
    bool     want_send[NUM_THC_PARAMS] = {};
    bool     in_flight = false;
    Set      flight = {};
    uint8_t  flight_tries = 0;
    uint32_t flight_sent_ms = 0;
    uint16_t next_seq = 1;

    const char* notice = nullptr;
    uint32_t    notice_ms = 0;

    bool same_mac(const uint8_t* a, const uint8_t* b) { return memcmp(a, b, 6) == 0; }

    void mac_text(const uint8_t mac[6], char out[18]) {
        snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }

    void set_notice(const char* text) {
        notice    = text;
        notice_ms = millis();
    }

    // Peer on the current channel (0), so it follows PeerLink's channel changes
    bool register_peer(const uint8_t mac[6], bool encrypt, const uint8_t key[16]) {
        esp_now_peer_info_t p = {};
        memcpy(p.peer_addr, mac, 6);
        p.channel = 0;
        p.ifidx   = WIFI_IF_STA;
        p.encrypt = encrypt;
        if (encrypt) {
            memcpy(p.lmk, key, 16);
        }
        if (esp_now_is_peer_exist(mac)) {
            if (esp_now_mod_peer(&p) == ESP_OK) {
                return true;
            }
            esp_now_del_peer(mac);
        }
        return esp_now_add_peer(&p) == ESP_OK;
    }

    void remove_peer(const uint8_t mac[6]) {
        if (esp_now_is_peer_exist(mac)) {
            esp_now_del_peer(mac);
        }
    }

    // PeerLink adds and removes its own broadcast peer for FluidNC pairing
    void ensure_broadcast_peer() {
        if (!esp_now_is_peer_exist(BROADCAST_MAC)) {
            register_peer(BROADCAST_MAC, false, nullptr);
        }
    }

    // ThcLinkProtocol.h: LMK = SHA-256(label | secret | pendant MAC | THC MAC)[0..15]
    void pair_lmk(const uint8_t secret[32], const uint8_t pendant[6], const uint8_t thc[6], uint8_t out[16]) {
        uint8_t buf[sizeof(LMK_LABEL) - 1 + 32 + 12];
        size_t  n = 0;
        memcpy(buf + n, LMK_LABEL, sizeof(LMK_LABEL) - 1);
        n += sizeof(LMK_LABEL) - 1;
        memcpy(buf + n, secret, 32);
        n += 32;
        memcpy(buf + n, pendant, 6);
        n += 6;
        memcpy(buf + n, thc, 6);
        n += 6;
        uint8_t hash[32];
        mbedtls_sha256(buf, n, hash, 0);
        memcpy(out, hash, 16);
        ESPNowCrypto::secureZero(hash, sizeof(hash));
        ESPNowCrypto::secureZero(buf, sizeof(buf));
    }

    void end_pairing_keys() {
        ESPNowCrypto::secureZero(my_private, sizeof(my_private));
        ESPNowCrypto::secureZero(cand_lmk, sizeof(cand_lmk));
    }

    void send_hello(const uint8_t mac[6]) {
        Hello h = { PKT_HELLO, VERSION, 0 };
        esp_now_send(mac, reinterpret_cast<const uint8_t*>(&h), sizeof(h));
    }

    void commit_candidate() {
        if (paired && !same_mac(thc_mac, cand_mac)) {
            remove_peer(thc_mac);
        }
        memcpy(thc_mac, cand_mac, 6);
        memcpy(lmk, cand_lmk, 16);
        memcpy(thc_firmware, cand_firmware, sizeof(thc_firmware));
        mac_text(thc_mac, thc_mac_text);
        paired     = true;
        have_nonce = false;
        in_flight  = false;
        end_pairing_keys();
        pair_state = ThcPairState::Done;

        Preferences prefs;
        if (prefs.begin(PREF_NAMESPACE, false)) {
            prefs.putBytes("mac", thc_mac, 6);
            prefs.putBytes("lmk", lmk, 16);
            prefs.putString("fw", thc_firmware);
            prefs.end();
        }
        dbg_printf("THC link: paired with %s (SmartTHC %s)\n", thc_mac_text, thc_firmware);
    }

    void send_flight() {
        esp_now_send(thc_mac, reinterpret_cast<const uint8_t*>(&flight), sizeof(flight));
        flight_sent_ms = millis();
        ++flight_tries;
    }

    // One SET at a time, each with the THC's newest nonce
    void start_next_set() {
        if (in_flight || !have_nonce || !paired) {
            return;
        }
        for (int p = 0; p < NUM_THC_PARAMS; ++p) {
            if (!want_send[p]) {
                continue;
            }
            want_send[p] = false;
            flight       = {};
            flight.type    = PKT_SET;
            flight.version = VERSION;
            flight.seq     = next_seq++;
            flight.param   = (uint8_t)p;
            flight.value   = thc_params[p];  // cut speed in mm/min, as on the wire
            flight.nonce   = thc_nonce;
            uint8_t tag[16];
            ESPNowCrypto::pairingAuthTag(lmk, reinterpret_cast<const uint8_t*>(&flight), offsetof(Set, tag), tag);
            memcpy(flight.tag, tag, TAG_SIZE);
            in_flight    = true;
            flight_tries = 0;
            send_flight();
            return;
        }
    }

    bool param_held(int p) {
        return p == thc_editing_param || want_send[p] || (in_flight && flight.param == p);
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

        // The THC's settings are the reference
        for (int p = 0; p < NUM_THC_PARAMS && p < NUM_PARAMS; ++p) {
            float v = s.params[p];
            if (!std::isfinite(v) || param_held(p) || fabsf(v - thc_params[p]) < 1e-4f) {
                continue;
            }
            thc_params[p] = v;
            thc_cache_param(p);
        }

        // A new nonce: the next SET can go
        if (!have_nonce || s.nonce != thc_nonce) {
            thc_nonce  = s.nonce;
            have_nonce = true;
        }
        start_next_set();
    }

    void on_set_reply(const SetReply& r) {
        if (!in_flight || r.seq != flight.seq) {
            return;
        }
        in_flight = false;
        int p     = r.param;
        switch ((Result)r.result) {
            case Result::Ok: break;
            case Result::Busy: set_notice("THC busy: change it after the cut"); break;
            case Result::OutOfRange: set_notice("THC: value out of range"); break;
            default: set_notice("THC did not take the setting"); break;
        }
        // The value now in use (STATUS would bring it too)
        if (p >= 0 && p < NUM_THC_PARAMS && p != thc_editing_param && !want_send[p] && std::isfinite(r.value) &&
            fabsf(r.value - thc_params[p]) >= 1e-4f) {
            thc_params[p] = r.value;
            thc_cache_param(p);
        }
        // Wait for the next STATUS: the THC has a new nonce now
        have_nonce = false;
    }

    void on_pair_reply(const uint8_t* src, const PairReply& r) {
        if (pair_state != ThcPairState::Searching || memcmp(r.magic, MAGIC, sizeof(MAGIC)) != 0) {
            return;
        }
        uint8_t secret[ESPNowCrypto::ECDH_SHARED_SECRET_SIZE];
        if (!ESPNowCrypto::deriveEcdhSharedSecret(my_private, r.pubkey, secret)) {
            return;
        }
        pair_lmk(secret, own_mac, src, cand_lmk);
        ESPNowCrypto::secureZero(secret, sizeof(secret));
        memcpy(cand_mac, src, 6);
        memcpy(cand_firmware, r.firmware, sizeof(cand_firmware));
        cand_firmware[sizeof(cand_firmware) - 1] = '\0';
        if (!register_peer(cand_mac, true, cand_lmk)) {
            return;
        }
        pair_state       = ThcPairState::Confirming;
        confirm_since_ms = millis();
        send_hello(cand_mac);
        last_hello_ms = confirm_since_ms;
    }

    void handle(const RxPacket& pkt) {
        const uint8_t* d = pkt.data;
        if (pkt.len < 2 || d[1] != VERSION) {
            return;
        }
        switch (d[0]) {
            case PKT_PAIR_REPLY:
                if (pkt.len == sizeof(PairReply)) {
                    PairReply r;
                    memcpy(&r, d, sizeof(r));
                    on_pair_reply(pkt.src, r);
                }
                break;
            case PKT_STATUS:
                if (pkt.len == sizeof(Status)) {
                    if (pair_state == ThcPairState::Confirming && same_mac(pkt.src, cand_mac)) {
                        commit_candidate();  // it decrypted: the keys match
                    }
                    if (paired && same_mac(pkt.src, thc_mac)) {
                        Status s;
                        memcpy(&s, d, sizeof(s));
                        on_status(s);
                    }
                }
                break;
            case PKT_SET_REPLY:
                if (pkt.len == sizeof(SetReply) && paired && same_mac(pkt.src, thc_mac)) {
                    SetReply r;
                    memcpy(&r, d, sizeof(r));
                    on_set_reply(r);
                }
                break;
            default: break;
        }
    }
}

void thc_link_on_receive(const uint8_t* mac, const uint8_t* data, int len) {
    if (!rx_queue || !mac || !data || len < 1 || len > 250) {
        return;
    }
    RxPacket pkt;
    memcpy(pkt.src, mac, 6);
    pkt.len = (uint8_t)len;
    memcpy(pkt.data, data, len);
    xQueueSend(rx_queue, &pkt, 0);
}

void thc_link_init() {
    if (running) {
        return;
    }
    rx_queue = xQueueCreate(RX_QUEUE_DEPTH, sizeof(RxPacket));
    if (!rx_queue) {
        dbg_println("THC link: no memory for its queue");
        return;
    }
    esp_wifi_get_mac(WIFI_IF_STA, own_mac);

    Preferences prefs;
    if (prefs.begin(PREF_NAMESPACE, true)) {
        if (prefs.getBytes("mac", thc_mac, 6) == 6 && prefs.getBytes("lmk", lmk, 16) == 16) {
            paired = register_peer(thc_mac, true, lmk);
            mac_text(thc_mac, thc_mac_text);
            prefs.getString("fw", thc_firmware, sizeof(thc_firmware));
        }
        prefs.end();
    }
    running = true;
    dbg_printf("THC link: %s\n", paired ? thc_mac_text : "not paired");
}

void thc_link_poll() {
    if (!running) {
        return;
    }
    RxPacket pkt;
    for (int i = 0; i < MAX_PER_POLL && xQueueReceive(rx_queue, &pkt, 0) == pdTRUE; ++i) {
        handle(pkt);
    }

    uint32_t now = millis();
    switch (pair_state) {
        case ThcPairState::Searching:
            if (now - last_request_ms >= PAIR_REQUEST_INTERVAL) {
                last_request_ms = now;
                ensure_broadcast_peer();
                esp_now_send(BROADCAST_MAC, reinterpret_cast<const uint8_t*>(&request), sizeof(request));
            }
            break;
        case ThcPairState::Confirming:
            if (now - confirm_since_ms >= CONFIRM_TIMEOUT) {
                // No encrypted STATUS: drop this answer and keep searching
                if (!paired || !same_mac(cand_mac, thc_mac)) {
                    remove_peer(cand_mac);
                } else {
                    register_peer(thc_mac, true, lmk);
                }
                pair_state = ThcPairState::Searching;
            } else if (now - last_hello_ms >= HELLO_INTERVAL) {
                last_hello_ms = now;
                send_hello(cand_mac);
            }
            break;
        default: break;
    }

    if (paired && pair_state != ThcPairState::Confirming && now - last_hello_ms >= HELLO_INTERVAL) {
        last_hello_ms = now;
        send_hello(thc_mac);
    }

    // Resend an unanswered SET (the same packet: the THC answers a repeat
    // without applying it twice)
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
    return paired;
}

const char* thc_link_thc_mac() {
    return paired ? thc_mac_text : "";
}

const char* thc_link_thc_firmware() {
    return paired ? thc_firmware : "";
}

void thc_link_start_pairing() {
    if (!running) {
        return;
    }
    request         = {};
    request.type    = PKT_PAIR_REQUEST;
    request.version = VERSION;
    memcpy(request.magic, MAGIC, sizeof(MAGIC));
    if (!ESPNowCrypto::generateEcdhKeypair(my_private, request.pubkey)) {
        pair_state = ThcPairState::Idle;
        return;
    }
    pair_state      = ThcPairState::Searching;
    last_request_ms = 0;
}

void thc_link_cancel_pairing() {
    if (pair_state == ThcPairState::Confirming && (!paired || !same_mac(cand_mac, thc_mac))) {
        remove_peer(cand_mac);
    } else if (pair_state == ThcPairState::Confirming) {
        register_peer(thc_mac, true, lmk);  // the old key again
    }
    if (pair_state != ThcPairState::Done) {
        end_pairing_keys();
    }
    pair_state = ThcPairState::Idle;
}

ThcPairState thc_link_pair_state() {
    return pair_state;
}

void thc_link_forget() {
    thc_link_cancel_pairing();
    if (paired) {
        remove_peer(thc_mac);
    }
    paired = false;
    ESPNowCrypto::secureZero(lmk, sizeof(lmk));
    memset(thc_mac, 0, sizeof(thc_mac));
    thc_mac_text[0] = '\0';
    thc_firmware[0] = '\0';
    in_flight       = false;
    have_nonce      = false;
    memset(want_send, 0, sizeof(want_send));
    thc_status = ThcStatus();  // No link

    Preferences prefs;
    if (prefs.begin(PREF_NAMESPACE, false)) {
        prefs.clear();
        prefs.end();
    }
}

void thc_link_send_param(int p) {
    if (!running || !paired || p < 0 || p >= NUM_THC_PARAMS) {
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
