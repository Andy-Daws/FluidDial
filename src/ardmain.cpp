// Copyright (c) 2023 -	Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "System.h"
#include "FileParser.h"
#include "FluidNCModel.h"  // pendant_wait_for_fluidnc_ready()
#include "Scene.h"
#include "BrightnessScene.h"

#include "Transport.h"
#include "ConnectionScene.h"
#include "PeerLink.h"
#include "ESPNowPairingScene.h"
#include "Settings.h"
#include "PlasmaSettings.h"  // load_plasma_settings()
#include "THC.h"             // load_thc_settings()
extern Scene firstBootScene;
static bool _espnow_started    = false;
static bool _first_boot_active = false;

extern void base_display();
extern void show_logo();
extern "C" bool fnc_rx_waiting();

extern const char* git_info;


extern Scene menuScene;
extern ConnectionScene connectionScene;

void first_boot_complete() {
    _first_boot_active = false;

    if (transport_is_espnow()) {
        if (!_espnow_started) {
            _espnow_started = true;
            espnow_init();
        }
        activate_scene(&espnowPairingScene, &firstBootScene);
    } else {
        fnc_realtime(StatusReport);
        activate_scene(&menuScene);
    }
}

void setup() {
    init_system();
    load_global_settings();  // Settings.h: z_home_enable, ...
    load_plasma_settings();  // PlasmaSettings.h: pierce height, torch delay, ...
    load_thc_settings();     // THC.h: set voltage, PID, ...

    display.setBrightness(brightnessScene.getBrightness());

    show_logo();
    delay_ms(1000);  // view the logo and wait for the debug port to connect

    base_display();
    mem_mark("start-up display");

    dbg_printf("FluidNC Pendant %s\n", git_info);

    if (transport_is_uart()) {
        pendant_wait_for_fluidnc_ready(7000);
    }

    extern Scene* initMenus();
    Scene* menu = initMenus();

    if (transport_is_espnow() && !_espnow_started) {
        _espnow_started = true;
        espnow_init();
        mem_mark("ESP-NOW start");
    }
    mem_mark("start-up");

    // For debugging certain views without setting a transport
#if defined(DEV_SKIP_TO_ESPNOW_PAIRING)
    activate_scene(&espnowPairingScene);
#elif defined(DEV_SKIP_TO_SCENE)
    extern Scene DEV_SKIP_TO_SCENE;
    activate_scene(&DEV_SKIP_TO_SCENE);
#else
    // On first boot (no transport mode saved yet) show the setup wizard
    // immediately, before the main menu. first_boot_complete() handles the
    // transition once the user picks a transport.
    if (transport_first_boot()) {
        _first_boot_active = true;
        activate_scene(&firstBootScene);
    } else if (transport_is_espnow() && !espnow_has_saved_pairing()) {
        activate_scene(&espnowPairingScene, &connectionScene);
    } else {
        activate_scene(menu);
    }
#endif
    mem_mark("first screen");
}

void loop() {
    if (!_first_boot_active && transport_is_espnow()) {
        if (!_espnow_started) {
            // (normally started in setup(); here after the first-boot screen)
            _espnow_started = true;
            espnow_init();
            mem_mark("ESP-NOW start");
        }
        espnow_poll();
        mem_mark("ESP-NOW");
    }
    // fnc_poll() takes ONE byte per call, and a transport can receive
    // hundreds of bytes between loops (an ESP-NOW message is up to ~1.9 KB).
    // Drain all that is waiting (up to the 2 KB receive buffer) so it cannot
    // overflow and drop bytes (which would corrupt a JSON reply part-way);
    // stop when it is empty, so the idle loop stays short (smooth jogging).
    // (It was 64 a loop: with a ~40 ms redraw each loop that is under 2 KB/s,
    // about what FluidNC sends while a job runs, so status reports queued up
    // and the screen fell seconds behind the machine.)
    fnc_rx_begin();  // lines sent by the replies' handlers wait for fnc_rx_end()
    for (int i = 0; i < 2048; i++) {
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
