// Transport to FluidNC: see Transport.h.

#include "Transport.h"
#include "System.h"
#include <Preferences.h>

// NVS namespace and keys kept from the Wi-Fi days, so a saved choice
// (and the first-boot flag) survive the update
static const char* PREF_NAMESPACE = "fluidwifi";

static const uint8_t SAVED_WIFI = 1;  // the removed Wi-Fi link

static int _cached = -1;  // the saved value (0..255), -1 until read

static uint8_t saved_value() {
    if (_cached >= 0) {
        return (uint8_t)_cached;
    }
    Preferences prefs;
    prefs.begin(PREF_NAMESPACE, true);
    uint8_t v;
    if (prefs.isKey("transport")) {
        v = prefs.getUChar("transport", SAVED_WIFI);
    } else {
        // Older firmware kept only a UART flag; without it, Wi-Fi
        v = prefs.getBool("uart_mode", false) ? (uint8_t)TransportMode::UART : SAVED_WIFI;
    }
    prefs.end();
    _cached = v;
    return v;
}

TransportMode transport_get() {
    // Anything but ESP-NOW (Wi-Fi saved, or unknown) runs as UART until the
    // first-boot screen has asked again
    return saved_value() == (uint8_t)TransportMode::ESPNOW ? TransportMode::ESPNOW : TransportMode::UART;
}

void transport_set(TransportMode mode) {
    Preferences prefs;
    prefs.begin(PREF_NAMESPACE, false);
    prefs.putUChar("transport", (uint8_t)mode);
    prefs.putBool("setup_done", true);  // clears the first-boot flag
    prefs.end();
    _cached = (int)mode;
    dbg_printf("Transport set to %s\n", mode == TransportMode::ESPNOW ? "ESP-NOW" : "UART");
}

bool transport_is_uart() {
    return transport_get() == TransportMode::UART;
}
bool transport_is_espnow() {
    return transport_get() == TransportMode::ESPNOW;
}

bool transport_first_boot() {
    uint8_t v = saved_value();
    if (v != (uint8_t)TransportMode::UART && v != (uint8_t)TransportMode::ESPNOW) {
        return true;  // Wi-Fi (or unknown) saved: ask again
    }
    Preferences prefs;
    prefs.begin(PREF_NAMESPACE, true);
    bool done = prefs.getBool("setup_done", false);
    prefs.end();
    return !done;
}
