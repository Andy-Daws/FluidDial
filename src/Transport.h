// Transport to FluidNC: which link the pendant uses, saved in NVS.
//
//   UART    the wired serial link (Hardware2432.hpp pins), the default
//   ESP-NOW a direct, encrypted radio link to FluidNC (PeerLink.h,
//           docs/ESP-NOW.md); no router, no Wi-Fi network
//
// The Wi-Fi / WebSocket link was removed (unreliable: the CYD's small
// antenna, and FluidNC serving its WebUI on the same port), as in
// dJOS1475/FluidDial-CYD v2.2.0. With it went the access-point setup page
// and the Wi-Fi OTA update; firmware is updated over USB or with the web
// installer.
//
// Both links are byte streams (fnc_putchar() / fnc_getchar(),
// SystemArduino.cpp), so everything above them works the same either way.
// The choice is made on first boot (FirstBootScene) or with Switch Mode
// (TransportScene); either restarts into the new link.

#pragma once
#include <stdint.h>

enum class TransportMode : uint8_t {
    UART   = 0,
    ESPNOW = 2,  // (1 was Wi-Fi, removed)
};

TransportMode transport_get();
void          transport_set(TransportMode mode);  // saves it; the caller restarts

bool transport_is_uart();
bool transport_is_espnow();

// No link chosen yet: the first-boot screen asks. Also true for a pendant
// that had Wi-Fi saved, so it asks again rather than starting a link the
// user did not pick.
bool transport_first_boot();
