// Copyright (c) 2023 -	Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "System.h"
#include "FileParser.h"
#include "FluidNCModel.h"  // pendant_wait_for_fluidnc_ready()
#include "Scene.h"
#include "BrightnessScene.h"

#include "WiFiConnection.h"
#include "WiFiSetupScene.h"
#include "PeerLink.h"
#include "ESPNowPairingScene.h"
#include "OTAScene.h"
#include "Settings.h"
#include "PlasmaSettings.h"  // load_plasma_settings()
extern Scene firstBootScene;
static bool _wifi_initialized  = false;
static bool _first_boot_active = false;
static bool _ota_boot_mode     = false;  // booted into the dedicated OTA-only loop

extern void base_display();
extern void show_logo();
extern "C" bool fnc_rx_waiting();

extern const char* git_info;


extern Scene menuScene;
extern WiFiSetupScene wifiSetupScene;

void first_boot_complete() {
    _first_boot_active = false;

    TransportMode transport = wifi_get_transport();
    if (transport == TransportMode::UART) {
        fnc_realtime(StatusReport);
        activate_scene(&menuScene);
    } else if (transport == TransportMode::ESPNOW) {
        if (!_wifi_initialized) {
            _wifi_initialized = true;
            espnow_init();
        }
        activate_scene(&espnowPairingScene, &firstBootScene);
    } else {
        activate_scene(&wifiSetupScene);
    }
}

void setup() {
    init_system();
    load_global_settings();  // Settings.h: z_home_enable, ...
    load_plasma_settings();  // PlasmaSettings.h: pierce height, torch delay, ...

    display.setBrightness(brightnessScene.getBrightness());

    show_logo();
    delay_ms(2500);  // view the logo (and the SD card check) and wait for the debug port to connect

    base_display();
    mem_mark("start-up display");

    dbg_printf("FluidNC Pendant %s\n", git_info);

    if (wifi_ota_boot_requested()) {
        _ota_boot_mode = true;
        dbg_println("Booting into OTA update mode");
        activate_scene(&otaScene);
        return;
    }

    if (wifi_use_uart_mode()) {
        pendant_wait_for_fluidnc_ready(7000);
    }

    extern Scene* initMenus();
    Scene* menu = initMenus();

    if (wifi_use_espnow_mode() && !_wifi_initialized) {
        _wifi_initialized = true;
        espnow_init();
        mem_mark("ESP-NOW start");
    }
    mem_mark("start-up");

    // For debugging certain views without setting WiFi/UART transports
#if defined(DEV_SKIP_TO_ESPNOW_PAIRING) && defined(USE_WIFI)
    activate_scene(&espnowPairingScene);
#elif defined(DEV_SKIP_TO_SCENE)
    extern Scene DEV_SKIP_TO_SCENE;
    activate_scene(&DEV_SKIP_TO_SCENE);
#else
    // On first boot (no transport mode saved yet) show the setup wizard
    // immediately — before the main menu — so the user is never silently
    // dropped into WiFi mode.  first_boot_complete() handles the
    // transition once the user picks a transport.
    if (wifi_is_first_boot()) {
        _first_boot_active = true;
        activate_scene(&firstBootScene);
    } else if (wifi_use_espnow_mode() && !espnow_has_saved_pairing()) {
        activate_scene(&espnowPairingScene, &wifiSetupScene);
    } else if (!wifi_use_uart_mode() && !wifi_use_espnow_mode()
               && !wifi_load_config().valid) {
        // WiFi mode selected but no credentials configured yet.
        // Land in WiFiSetupScene; wifi_init() (deferred to loop) will
        // auto-start AP so the user can set credentials via browser.
        activate_scene(&wifiSetupScene);
    } else {
        activate_scene(menu);
    }
#endif
    mem_mark("first screen");
}

void loop() {
    if (_ota_boot_mode) {
        // Drive the OTA state machine
        wifi_poll();
        dispatch_events();
        service_redisplay();
        return;
    }
    if (!_first_boot_active) {
        if (!_wifi_initialized) {
            // Defer transport init until after setup() returned + 1st render is
            // complete — ensures sprite caches allocate before WiFi/ESP-NOW consumes heap.
            _wifi_initialized = true;
            if (wifi_use_espnow_mode()) {
                espnow_init();
                mem_mark("ESP-NOW start");
            } else {
                wifi_init();
                mem_mark("Wi-Fi start");
            }
        }
        if (wifi_use_espnow_mode()) {
            espnow_poll();
            mem_mark("ESP-NOW");
        } else {
            wifi_poll();
            mem_mark("Wi-Fi");
        }
    }
    // fnc_poll() drains ONE byte per call. The WiFi transport can refill its
    // ring buffer with hundreds of bytes per loop iteration (a kernel TCP
    // window worth — preferences.json bursts in ~5 KB). Drain a chunk per
    // tick so the ring buffer can't overflow and silently drop bytes,
    // which corrupts the streaming JSON parser mid-document.
    //
    // Drain all pending data, but stop when RX is empty to avoid 
    // unnecessary Wi-Fi polling and reduce idle-loop jitter that can make small jog movements choppy.
    fnc_rx_begin();  // lines sent by the replies' handlers wait for fnc_rx_end()
    for (int i = 0; i < 64; i++) {
        fnc_poll();
        if (!fnc_rx_waiting()) {
            break;
        }
    }
    fnc_rx_end();
    mem_mark("FluidNC data");
    dispatch_events();  // Handle dial, touch, buttons
    mem_mark("buttons/touch");
    service_redisplay();
    mem_mark("screen redraw");
}
