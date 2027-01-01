// ThcWire.h - the THC link over a cable: SmartTHC-ESP32's DISPLAY connector
// to the P1 connector of a CYD running FluidDial's thcdisplay build.
//
// This file is shared: keep the copies in FluidDial (src/ThcWire.h) and
// SmartTHC-ESP32 (src/ThcWire.h) identical. GPL v3, as both projects.
//
// The packets are the ESP-NOW ones (ThcLinkProtocol.h): HELLO, STATUS, SET
// and SET_REPLY. There is no pairing and no encryption: the cable is the
// pairing. The SET's tag is sent as zeros and not checked. The nonce is
// still checked, so a SET held up by a restart is not applied late. The
// cable has its own nonce, apart from the radio's.
//
// Frame: 0xA5 0x5A, length, packet, CRC-16 (low byte first).
// CRC-16/CCITT-FALSE over the length and the packet. 115200 baud, 8N1.
// Anything that does not check is dropped: the display's boot messages and
// electrical noise both end up here.

#pragma once

#include <stddef.h>
#include <stdint.h>

namespace thcwire {

constexpr uint32_t BAUD        = 115200;
constexpr uint8_t  SYNC1       = 0xA5;
constexpr uint8_t  SYNC2       = 0x5A;
constexpr size_t   MAX_PACKET  = 64;  // STATUS, the longest, is 58
constexpr size_t   OVERHEAD    = 5;
constexpr size_t   MAX_FRAME   = MAX_PACKET + OVERHEAD;

inline uint16_t crc16(uint16_t crc, uint8_t b) {
    crc ^= static_cast<uint16_t>(b) << 8;
    for (int i = 0; i < 8; ++i) {
        crc = static_cast<uint16_t>((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
    }
    return crc;
}

// Builds a frame in out (MAX_FRAME bytes). Returns its length, 0 if the packet does not fit.
inline size_t encode(const void* packet, size_t len, uint8_t* out) {
    if (len == 0 || len > MAX_PACKET) {
        return 0;
    }
    const uint8_t* p   = static_cast<const uint8_t*>(packet);
    uint16_t       crc = crc16(0xFFFF, static_cast<uint8_t>(len));
    out[0]             = SYNC1;
    out[1]             = SYNC2;
    out[2]             = static_cast<uint8_t>(len);
    for (size_t i = 0; i < len; ++i) {
        out[3 + i] = p[i];
        crc        = crc16(crc, p[i]);
    }
    out[3 + len] = static_cast<uint8_t>(crc & 0xFF);
    out[4 + len] = static_cast<uint8_t>(crc >> 8);
    return len + OVERHEAD;
}

class Decoder {
public:
    // Feed one received byte. True when it completes a good packet, which is
    // then in data() / size() until the next call.
    bool feed(uint8_t b) {
        if (n == MAX_FRAME) {
            n = 0;  // cannot happen; never write past the end
        }
        buf[n++] = b;
        for (;;) {
            if (n >= 1 && buf[0] != SYNC1) { drop(1); }
            else if (n >= 2 && buf[1] != SYNC2) { drop(1); }
            else if (n >= 3 && (buf[2] == 0 || buf[2] > MAX_PACKET)) { drop(1); }
            else if (n < 3 || n < buf[2] + OVERHEAD) { return false; }
            else {
                const size_t len = buf[2];
                uint16_t     crc = 0xFFFF;
                for (size_t i = 0; i < len + 1; ++i) {
                    crc = crc16(crc, buf[2 + i]);
                }
                if (crc == static_cast<uint16_t>(buf[3 + len] | (buf[4 + len] << 8))) {
                    for (size_t i = 0; i < len; ++i) { packet[i] = buf[3 + i]; }
                    packetLen = len;
                    n         = 0;
                    return true;
                }
                ++bad;
                drop(1);  // look for a real frame inside the bad one
            }
            if (n == 0) { return false; }
        }
    }
    const uint8_t* data() const { return packet; }
    size_t         size() const { return packetLen; }
    uint32_t       badFrames() const { return bad; }

private:
    void drop(size_t k) {
        n -= k;
        for (size_t i = 0; i < n; ++i) { buf[i] = buf[i + k]; }
    }
    uint8_t  buf[MAX_FRAME];
    size_t   n = 0;
    uint8_t  packet[MAX_PACKET];
    size_t   packetLen = 0;
    uint32_t bad = 0;
};

}  // namespace thcwire
