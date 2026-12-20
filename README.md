# FluidDial: A Wired/Wireless CNC Pendant for FluidNC Firmware.

<img src="http://wiki.fluidnc.com/hardware/fd1.png" alt="M5 Fluid Dial" height="500"><img src="http://wiki.fluidnc.com/cydpendant.jpg" alt="CYD Dial Pendant" height="500">

Wiki pages for more information: [M5 FluidDial Pendant (left image)](http://wiki.fluidnc.com/en/hardware/official/M5Dial_Pendant) and [CYD Dial Pendant (right image)](http://wiki.fluidnc.com/en/hardware/official/CYD_Dial_Pendant).

Both have similar functionality and similar cost, using different hardware.

## Overview

FluidDial supports two connection modes — **WiFi** and **Wired (UART)** — and is fully compatible with both the **M5Dial** and **CYD** pendant hardware.

In WiFi mode the pendant communicates with FluidNC over WebSockets on your local network. In Wired mode it uses the physical UART serial connection. The active mode is persisted across reboots and can be switched at any time from the Connection Settings screen.

### Features
- **DRO** — real-time X/Y/Z work coordinate display with configurable decimal places
- **Homing** — Home (X and Y, or X, Y and Z), a saved Pause Home position, and hand-wheel jogging of the selected axes (same axis letters as Jog)
- **Jogging** — multi-axis jog with encoder control, configurable step size, and one-tap axis zeroing
- **Probing** — Z-probe routine with configurable travel, feed rate, retract, and tool offset
- **SD File** — browse and run G-code files directly from the FluidNC SD card
- **Macros** — store and execute custom G-code macros from the pendant
- **Captive portal setup** — configure WiFi credentials directly from your phone or browser
- **Battery indicator** *(experimental)* — Supported in both M5Dial and CYD versions. *See [this sample project for CYD battery operation](https://github.com/figamore/FigDial)*

---

## Getting Started

### 1. Flash the Firmware

The easiest way to flash this fork is with its **[web installer](https://andy-daws.github.io/FluidDial/)**: no build tools required. Open it in Chrome or Edge on a computer, connect the CYD via USB and follow the on-screen instructions. It is a full install: firmware, screen icons and a reset of the pendant's saved settings.

The installer is rebuilt and published by GitHub Actions (`.github/workflows/installer.yml`) on every push to `Version_3`; the page itself is `installer/index.html`. The official upstream FluidDial (without this fork's changes) has its own installer at [installer.fluidnc.com](https://installer.fluidnc.com).

### 2. First Boot — Choose Connection Mode

On first boot, the pendant displays a **Connection Mode** setup screen. Tap **Wired** or **WiFi** to choose your transport. This choice is saved and can be changed later from the Connection Settings screen.

<img src="docs/images/connectionModeScene.jpg" width="240" alt="Connection Mode selection screen">

### 3. WiFi Setup — Captive Portal

If you selected WiFi, the pendant starts an open access point named **"FluidDial"**.

<img src="docs/images/apModeScene.jpg" width="240" alt="AP Mode screen showing SSID and browser address"> <img src="docs/images/captive-portal.jpg" width="240" alt="Captive portal — WiFi and FluidNC configuration form">

1. Connect your phone or computer to the **FluidDial** Wi-Fi network
2. Open a browser and navigate to **192.168.4.1**
3. The captive portal will appear — scan for your home/shop network and select it
4. Enter your WiFi password and the hostname or IP address of your FluidNC machine
5. Tap **Save** — the pendant will restart, connect to your network, and establish a WebSocket connection to FluidNC

> **Tip:** If connecting to FluidNC's own default AP network, use these defaults:
>
> | Field | Value |
> |---|---|
> | SSID | FluidNC |
> | Password | 12345678 |
> | Hostname | 192.168.0.1 |

> **mDNS:** You can use a hostname like `fluidnc.local` instead of an IP address. The pendant resolves `.local` names automatically via mDNS.

### Connection Settings

The Connection Settings screen shows the current WiFi status and lets you switch modes or reconfigure.

**Connected:**

<img src="docs/images/connectedScene.jpg" width="240" alt="Connection settings — connected to FluidNC">

Shows the connected network name, FluidNC address, and WebSocket status. Press **Setup** (green) to re-enter AP mode if you need to change credentials.

- **Back** (red) — return to the menu
- **More** (orange) — display orientation settings (CYD only), restart, and sleep (M5 dial only)
- **Switch to Wired / Switch to WiFi** button — toggle connection mode and restart

---

## Screens

Screens are 240×320 (images shown at half their 480×640 size).

**Hand-wheel button mode.** On any screen with the three on-screen buttons, press the hand-wheel push button to put a white ring on the first button that does something. Turn the wheel to move the ring between the buttons (one per click; unlabelled or greyed-out buttons are skipped), then press the push button again to press the ringed button, as a tap would. While the ring is shown the wheel only moves the ring, so it does not jog or scroll; the ring goes away after the second press, on a change of screen, on a tap of an on-screen button, or after 10 s without turning the wheel. On the main menu, which has no on-screen buttons, the push button opens the highlighted icon as before.

### Splash

Shown at startup with the firmware version.

<img src="docs/images/splashScene.jpg" width="240" alt="Splash screen with the FluidDial logo and version">

### Main Menu

Icons arranged in a circle, with the plasma logo in the centre (opens the Plasma scene). Tap an icon to open it, or turn the hand wheel to move the white highlight round the ring and onto the centre logo (Status … Settings, Plasma, Status …) and press the hand-wheel push button to open the highlighted one (capacitive CYD, GPIO35; needs an external pull-up). The machine state is shown in the strip below the menu; there are no on-screen buttons here.

<img src="docs/images/mainScene.jpg" width="240" alt="Main menu with eight icons around the selected item name">

### Status

Machine state, X/Y/Z work positions and a job progress bar (0%–100%). Purple: Back. Green: Enable (clears an alarm). Orange: **mm/in** switches the pendant's units between mm and inches and saves the choice; it changes what the pendant shows and the units of its jog commands, not FluidNC's G20/G21.

<img src="docs/images/statusScene.jpg" width="240" alt="Status scene showing Idle and X, Y, Z positions">

### Jog

Tap an axis letter to select it, turn the hand wheel to jog. Purple: Back, orange: Zero All (X, Y and Z), green: Toggle between Dynamic and Precise jog modes. Both modes move a set distance per click, shown beside the pink **Jog Rate** button in the pendant's units (mm / in, chosen on the Status screen); inches and mm each have their own round steps, saved separately. **Dynamic**: 1", 2", 3", 4" or 5" per click (25, 50, 75, 100 or 125 mm in mm); every click moves its full step, and the speed follows how fast the wheel turns (fast enough to finish a step in about 0.5 s, at most 25400 mm/min, and FluidNC's own axis limits apply). Clicks are skipped while about 1 s of motion is already queued, so the machine stops soon after the wheel stops; turning the other way stops at once. **Precise**: 0.001", 0.01", 0.1" or 1" per click (0.01, 0.1, 1 or 10 mm in mm) at a fixed speed. Z is always jogged by the Precise step, at most 0.1" (2.54 mm) per click, in either mode and also on the Homing screen (src/ZSafe.h). The Jog Rate button opens a 10 second window in which the hand wheel picks the step for the current mode; press it again before the 10 seconds are up to accept the shown value straight away.

<img src="docs/images/jogScene.jpg" width="240" alt="Jog scene with X selected, Jog Rate button and Back, Zero All, Toggle legends">

### Homing

Tap the **Z Home Disabled / Enabled** label to choose whether Z is homed; the choice is saved. With Z disabled (the default) only X and Y are shown and green **Home** sends `$HXY` (needs `homing/allow_single_axis: true` on X and Y); with Z enabled it shows X, Y and Z and sends `$H`. Home works in Idle only; in Alarm the green button is greyed out.

The blue **Set Pause Home** button saves the current X, Y and Z work position ("Saved" shows for a second). The physical blue button then returns to it from any screen (Idle only): Z lifts first if the saved Z is higher, otherwise it lowers last. X and Y move at rapid; Z moves at a fixed safe feed of 1000 mm/min (Z_SAFE_FEED_MM_PER_MIN in src/ZSafe.h). After Home with no position saved it goes to X 0, Y 0 only.

Purple: Back. The axis letters work as on Jog: tap a letter to select it (touch and hold to add or remove axes), turn the hand wheel to jog the selected axes in Idle, using the jog mode and rate set on the Jog screen.

<img src="docs/images/homingScene.jpg" width="240" alt="Homing scene with X and Y letters, Z Home Disabled, and Back, Set Pause Home, Home buttons">

### Files

Browse and load G-code files. The list is read from FluidNC each time Files is opened, so files copied to the SD card show up. Purple: Back (Up.. in a folder), green: Load (Down.. on a folder), orange: **Delete** (files only), which asks "Delete file?" and on Yes removes the file from FluidNC's SD card (`$SD/Delete`) and reads the list again.

Load opens a **Preview** of the file: the hand wheel scrolls its lines. Purple: Back, green: Run (reads the file for the running-code display, showing "Reading file" with Cancel, which goes back to Files without running; then starts the job, and the Plasma screen, with its progress bar and Abort, takes over), orange: **Simulate**, which opens the Simulate screen for a dry run of this file with the torch off (Back there returns to the Preview).

<img src="docs/images/filesScene.jpg" width="240" alt="Files scene listing G-code files">

### Framing

Opened by the frame icon (data/framingtp.png). A placeholder for now: Back on purple.

<img src="docs/images/framingScene.jpg" width="240" alt="Framing placeholder scene">

### Simulate

A **dry run** of a G-code file with the torch kept off. Opened by orange Simulate on a file's Preview, which passes the file, or by the play icon (data/simulatetp.png) on the main menu (the last file is kept).

The pendant streams the file to FluidNC itself, line by line, instead of running it from the SD card, and leaves out every **M3 / M4** (torch on) and **S** word, so the file cannot fire the torch. Motion, dwells and M5 are kept; comments, spaces, `$` lines and `%` lines are left out. The machine moves through the whole path. FluidNC only answers `$File/ShowSome` when Idle, so the lines are read before they are sent, as many as fit in memory; a larger file runs in parts, stopping briefly while the next part is read.

Shows the progress bar and the running code as on the Plasma screen. Buttons: green (centre) **Run**, which while the dry run goes is replaced by the **Speed** (FluidNC's feed override, 25% to 200% in 25% steps with the hand wheel, which does nothing past either end; 200% is FluidNC's ceiling; back to 100% when the dry run ends); yellow (right) **Pause**, then **Resume**; purple Back, which turns into a red **Stop** while the dry run goes (a Reset once lines are being sent). The dry run also stops at once on Alarm, on the red Reset button, on an error reply to a line, or if the connection drops.

Dry runs are only as safe as the file: a torch fired any other way (a digital output such as M62/M64, a macro) is not removed.

<img src="docs/images/simulateScene.jpg" width="240" alt="Simulate placeholder scene">

### Camera

Opened by the camera icon (data/cameratp.png). A placeholder for now: Back on purple.

<img src="docs/images/cameraScene.jpg" width="240" alt="Camera placeholder scene">

### Plasma

Opened by tapping the plasma logo in the centre of the main menu (data/plasmatp.png), or by highlighting it with the hand wheel and pressing the hand-wheel button. The job progress bar (0%–100%, as on the Status screen) sits just below the status bar. Purple: Back, to the main menu (also when Plasma was opened by Run on the file Preview). While a job is running or held, Back is blanked and does nothing: the screen stays on Plasma until the job ends or is aborted. The red **Abort** (right) button stops a running job: feed hold so the machine decelerates and keeps its position, then Reset (Ctrl-X) about 0.3 s after the hold (at most 2 s after the press), then back to the main menu. Already held or homing: Reset at once; jogging: jog cancel. Nothing happens when Idle. The orange "Backup" button is greyed out and unlabelled except while the job is paused (Hold, from the physical yellow pause button); pressed then, it opens the **Backup** screen.

### Backup

Steps a paused job back through its G-code and restarts it from an earlier line. Opened by the orange Backup button on the Plasma screen while the job is paused (yellow button). Shows the progress bar and the code, with the chosen line highlighted.

1. **Turn the hand wheel** to start backing up. The first click ends the paused job with a Reset: FluidNC keeps its position and turns the torch off. (FluidNC accepts no moves while a job is held, and cannot start a file part-way, so the rest of the job is run from the pendant.) Until the wheel is turned, Back returns to Plasma with the job still paused and yellow resumes it as usual.
2. **Step back**: each click moves to the start of the previous code line (spun quickly, 5 lines a click); the table follows with jog moves, torch off. The first click goes to the start of the line that was cutting, found by matching the table's position. With a powered Z (Z Home Enabled on the Homing screen), Z first moves to the pierce height. The pierce height is a pendant variable (default 3.8 mm; a settings screen will set it), taken each time a file is run from a header comment such as "(Plasma pierce height 0.14)", in the file's units.
3. **Press the physical yellow button** to restart from that line: the pendant reads the rest of the file from FluidNC, sends the G-code state at that line (units, plane, coordinate system, G90/G91, feed, motion mode), lights the torch and waits 0.25 s if it was on at that line (not on a rapid between cuts), then streams the lines, as the Simulate dry run does. The rest of the file must fit in the pendant's memory (about 40 KB of code). Yellow pauses and resumes the restarted job; the red button stops it.

Purple: Back (after the wheel has been turned, to the main menu, as the paused job has ended); disabled while the restart runs. The red **Abort** (right) button works as on the Plasma screen: a running restart stops sending and is feed-held, then reset (torch off); the paused job or homing is reset at once; a stepping move is cancelled; then the main menu. The orange centre button, labelled **Test**, does nothing yet.

---|---|
| Offset | Tool length offset applied after probing |
| Max Travel | Maximum distance to travel looking for the probe |
| Feed Rate | Probing speed (mm/min) |
| Retract | Distance to retract after contact |
| Axis | Axis to probe (typically Z) |

---

## Building and Flashing from Source

Requires [PlatformIO](https://platformio.org/). Install the PlatformIO IDE extension for VS Code or use the CLI.

| Environment | Hardware |
|---|---|
| `m5dial` | M5Stack M5Dial |
| `cyddial` | CYD (2432S028) — auto-detects resistive or capacitive touch |

For example, to build and flash the CYD Dial:

```sh
pio run -e cyddial --target upload
```
