# FluidDial for a Plasma Table: a Wired / ESP-NOW CNC Pendant for FluidNC

<img src="http://wiki.fluidnc.com/cydpendant.jpg" alt="CYD Dial Pendant" height="500">

This is a fork of [FluidDial](https://github.com/bdring/FluidDial), changed to drive a FluidNC **plasma table**. It runs on the **ESP32-2432S028 "Cheap Yellow Display" (CYD)** only. For the hardware itself, see the wiki page for the [CYD Dial Pendant](http://wiki.fluidnc.com/en/hardware/official/CYD_Dial_Pendant).

## Overview

- **Board:** CYD with resistive (XPT2046) or capacitive (CST816S) touch. The pendant detects which one it has.
- **Controls:** a hand-wheel pulse encoder, its push button (capacitive CYD), and three physical buttons: red (left), blue (centre) and yellow (right).
- **Connection to FluidNC:** **Wired (UART)** or **ESP-NOW**. The choice is saved and can be changed at any time from Connection Settings.

Wi-Fi (WebSocket), its captive-portal setup and Wi-Fi OTA updates were removed because they were unreliable. Update the firmware over USB or with the web installer.

### Features
- **DRO:** X/Y/Z work positions, machine state and job progress, shown in mm or inches.
- **Jogging:** hand-wheel jogging with Dynamic and Precise modes, and Zero All.
- **Homing:** Home X and Y, or X, Y and Z, plus a saved Pause Home position.
- **Files:** browse, preview, delete and run G-code files on FluidNC's SD card.
- **Simulate:** a dry run of a file with the torch kept off.
- **Framing:** traces the outline of a part (its box, or its outer cut) with the torch off and Z left where it is, to check it fits the sheet.
- **G-Code tools:** **Strip 'Z' Code** writes a copy of a file without its Z moves to the pendant's SD card, then simulates or runs it.
- **Plasma:**
  - a job screen with the toolpath, Abort, Speed and Pause;
  - pause with a Z lift and torch relight;
  - **Backup**, which restarts a paused cut from an earlier line.
- **Plasma Setup:** pierce height, torch delay, torch mode, cut height, Z Axis, Z Jog, frame speed and THC. These are saved on the pendant, and a program's header can override the first four for that job.
- **THC** (in progress): screens for a torch height controller, [SmartTHC](https://github.com/guiguijke/SmartTHC) ported to an ESP32-S3 DevKit with an external antenna and its own ESP-NOW radio. The THC screen shows its running values, and THC Setup edits its settings and pairs the THC. The ESP-NOW link is written but not yet tested on hardware.
- **Pendant SD card** (optional): holds a copy of the loaded file. This means there is no file-size limit for the running-code display, and Simulate reads the copy.
- **Battery indicator** (experimental, `CYD_BATTERY_ADC`): the voltage is shown on the Settings screen.
- **Low battery alarm** (experimental): with a speaker on the SPEAK connector, the pendant beeps twice every 5 minutes when the battery is down to 3.60 V, and four times a minute from 3.46 V, with a warning strip on the screen. A touch clears it until the next time. It needs a board whose battery voltage is shown on the Settings screen (not the resistive-touch CYD).
- **Power off:** hold the red button for 5 s. The pendant goes into deep sleep, and a press of the red button wakes it.

---

## Getting Started

### 1. Flash the Firmware

The easiest way to flash this fork is with its **[web installer](https://andy-daws.github.io/FluidDial/)**: no build tools required. Open it in Chrome or Edge on a computer, connect the CYD by USB and follow the on-screen instructions. It is a full install: firmware, screen icons, and a reset of the pendant's saved settings.

GitHub Actions (`.github/workflows/installer.yml`) rebuilds and publishes the installer on every push to `Version_3`. The page itself is `installer/index.html`. The official upstream FluidDial, without this fork's changes, has its own installer at [installer.fluidnc.com](https://installer.fluidnc.com).

### 2. First Boot: Choose the Connection Mode

On first boot the pendant shows the **Connection Mode** screen. Tap **Wired** or **ESP-NOW**. The choice is saved.

<img src="docs/images/connectionModeScene.png" width="240" alt="Connection Mode screen: Wired and ESP-NOW, with Select">

- **Wired:**
  - The pendant talks to FluidNC over UART0. Pendant RX is GPIO 1 and pendant TX is GPIO 3, at 1,000,000 baud.
  - The USB serial port is then in use by the link, so there is no debug output.
- **ESP-NOW:**
  - This is a direct, encrypted radio link to FluidNC, with no router.
  - It needs a FluidNC build with ESP-NOW support.
  - The pendant opens the pairing screen; see **[docs/ESP-NOW.md](docs/ESP-NOW.md)** for pairing and for managing several machines.

### Connection Settings

Opened by the Settings icon on the main menu. It shows the connection in use and its status.

- **Back** (purple): returns to the menu.
- **Green: Pair'd** (right):
  - In ESP-NOW mode, opens the saved machines, or pairing if there are none.
  - In Wired mode, restarts the pendant.
- **Switch Mode** (on screen): changes between Wired and ESP-NOW, then restarts.
- **More** (orange): opens the **Settings** screen.

The **Settings** screen has these items:
- **Restart.**
- **Orientation:** screen rotation, and buttons above or below.
- **Brightness.**

It also shows the battery voltage. Its **More** button opens a button test screen.

<img src="docs/images/connectionScene.png" width="240" alt="Connection Settings: Using ESP-NOW, machine fluidnc, signal strength and Switch Mode"> <img src="docs/images/settingsScene.png" width="240" alt="Settings: battery voltage, Restart, Orientation and Brightness">

---

## Screens

Screens are 240×320 (images shown at half their 480×640 size).

**Hand-wheel button mode.** On any screen with the three on-screen buttons, the hand-wheel push button can press them:

1. Press the push button to put a white ring on the first button that does something.
2. Turn the wheel to move the ring between the buttons, one per click. Unlabelled or greyed-out buttons are skipped.
3. Press the push button again to press the ringed button, as a tap would.

While the ring is shown, the wheel only moves the ring, so it does not jog or scroll. The ring goes away:
- after the second press;
- on a change of screen;
- on a tap of an on-screen button;
- after 10 s without turning the wheel.

On the main menu, which has no on-screen buttons, the push button opens the highlighted icon.

### Splash

Shown at startup with the firmware version.

<img src="docs/images/splashScene.png" width="240" alt="Splash screen with the FluidDial logo and version">

### Main Menu

Icons are arranged in a circle, with the plasma logo in the centre, which opens the Plasma screen.

- Tap an icon to open it.
- Or turn the hand wheel to move the orange ring round the icons and onto the centre logo, then press the hand-wheel push button to open the highlighted item. The push button is on GPIO 35 of the capacitive CYD and needs an external pull-up.

The machine state is shown in the strip below the menu. There are no on-screen buttons here.

The **G-Code** icon (right) opens the G-Code screen, and the **Framing** icon (top right) opens Framing. The **THC** icon (left) opens the THC screen; it is greyed out unless **THC** is Enabled on Plasma Setup. Simulate is opened from a file's Preview.

<img src="docs/images/mainScene.png" width="240" alt="Main menu: eight icons, including G-Code, Framing and THC, in a ring around the plasma logo, Status ringed in orange, with the machine state below">

### Status

Shows the machine state, the X/Y/Z work positions and a job progress bar. On every progress bar, the left label is 0% and the right label shows the job's actual percentage.

- **Purple:** Back.
- **Green:** Enable, which clears an alarm.
- **Orange: mm/in** switches the pendant's units between mm and inches and saves the choice. It changes what the pendant shows, the units of its jog commands and the units on the Plasma Setup screens. It does not change FluidNC's G20/G21.

<img src="docs/images/statusScene.png" width="240" alt="Status scene showing Idle and X, Y, Z positions">

### Jog

Select an axis by tapping its letter, or with the hand wheel, then turn the hand wheel to jog.

**Buttons**
- **Purple:** Back.
- **Orange:** Zero All.
- **Green:** Toggle between Dynamic and Precise jog modes.

**Z** is shown only when **Z Jog** is enabled in Plasma Setup.

**Jog modes.** Both modes move a set distance per click. The distance is shown beside the pink **Jog Rate** button, in the pendant's units. Inches and mm each have their own steps, saved separately.

- **Dynamic:**
  - 1", 2", 3", 4" or 5" per click (25, 50, 75, 100 or 125 mm).
  - Every click moves its full step.
  - The speed follows how fast the wheel turns, at most 25,400 mm/min. FluidNC's own axis limits apply.
  - Clicks are skipped while about 1 s of motion is already queued, so the machine stops soon after the wheel stops. Turning the other way stops at once.
- **Precise:** 0.001", 0.01", 0.1" or 1" per click (0.01, 0.1, 1 or 10 mm), at a fixed speed.
- **Z** is always jogged by the Precise step, at most 0.1" (2.54 mm) per click, in either mode. This also applies on the Homing screen (`src/ZSafe.h`).

**Jog Rate button.** Pressing it opens a 10-second window in which the hand wheel picks the step for the current mode. Press it again within the 10 seconds to accept the shown value straight away.

<img src="docs/images/jogScene.png" width="240" alt="Jog scene with X, Y and Z, X selected, the Jog Rate button and Back, Zero All, Toggle legends">

### Homing

**Green: Home** depends on the **Z Axis** setting in Plasma Setup:
- With Z disabled (the default), only X and Y are shown, and Home sends `$HXY`. This needs `homing/allow_single_axis: true` on X and Y in FluidNC's config.
- With Z enabled, X, Y and Z are shown, and Home sends `$H`.

Home works in Idle only. In Alarm the green button is greyed out.

**Blue: Set Pause Home** saves the current X, Y and Z work position. "Saved" shows for a second. After that, the physical blue button returns to the saved position from any screen (Idle only):
- Z lifts first if the saved Z is higher; otherwise Z lowers last.
- X and Y move at rapid.
- Z moves at a fixed safe feed of 1000 mm/min (`Z_SAFE_FEED_MM_PER_MIN` in `src/ZSafe.h`).
- After Home with no position saved, it goes to X 0, Y 0 only.

**Purple:** Back.

The axis letters work as on Jog: tap a letter to select it, or touch and hold to add or remove axes. In Idle, turn the hand wheel to jog the selected axes, using the jog mode and rate set on the Jog screen.

<img src="docs/images/homingScene.png" width="240" alt="Homing scene with X, Y and Z letters and Back and Set Pause Home buttons">

### Files

Browse and load G-code files. The list is read from FluidNC each time Files is opened, so files copied to the SD card show up. The hand wheel scrolls the list and loops round at each end.

- **Purple:** Back, or Up.. in a folder.
- **Green:** Load, or Down.. on a folder.
- **Orange: Delete** (files only) asks "Delete file?" with a green **Yes** and a red **No** (no Back). On Yes it removes the file from FluidNC's SD card (`$SD/Delete`) and reads the list again.

**Preview.** Load opens a Preview of the file. It shows the file's name and a loading bar (no code lines). The pendant reads the whole file for the toolpath and the running-code display:
- With a card in the pendant's SD slot, reading starts at once and the code is copied to the card, with comments and blank lines left out. While it is read, **Run** and **Simulate** are greyed; the bar shows the percentage and the lines read, then "Loaded".
- Without a card, the file is read into RAM when Run is pressed (the bar shows the progress, and Cancel stops it), which limits how much of a large file is kept.
- **Z check:** if **Z Axis** is Disabled on Plasma Setup and the file has a Z move, reading stops at the first one and asks "Z code found, but Z Axis is disabled. Load it anyway?" with its line number. **Yes** reads on (no more questions for that file); **No** drops the file and goes back to Files. To make a copy without the Z moves, use G-Code > Strip 'Z' Code.
- **Probe check:** if **THC** is Enabled on Plasma Setup and the file has no probe line (G38.x), the Preview shows "No Z probing, THC is enabled" once the file is loaded, and **Run** asks "No Z probing found, but THC is enabled. Run it anyway?". **Yes** runs the job; **No** stays on the Preview. Simulate does not ask.

The Preview's buttons:
- **Purple:** Back.
- **Green: Run** starts the job on FluidNC's SD card (`$SD/Run`). The Plasma screen then takes over.
- **Orange: Simulate** opens the Simulate screen for this file, once the file is loaded.

If the machine is in Alarm, the Preview says so ("Clear it to preview"), and Back still works.

<img src="docs/images/filesScene.png" width="240" alt="Files scene with Test selected, Back, Delete and Load"> <img src="docs/images/previewScene.png" width="240" alt="Preview of Test.gcode: loading bar at 100%, Loaded: 437 lines, Back, Simulate and Run"> <img src="docs/images/confirmDeleteScene.png" width="240" alt="Delete file? confirmation for Test.gcode, with a red No and a green Yes">

### Simulate

A **dry run** of a G-code file with the torch kept off. Open it with orange Simulate on a file's Preview: it starts at once.

**What is sent.** The pendant streams the file to FluidNC itself, line by line, instead of running it from FluidNC's SD card.
- **Torch:** every **M3 / M4** (torch on) and **S** word is left out, so the file cannot fire the torch.
- **Kept:** motion, dwells and M5.
- **Left out:** comments, `$` lines and `%` lines.
- **With Z Axis disabled** in Plasma Setup: probe lines (G38.x) and Z words are also left out, so the run does not stop on a probe alarm.

**Where the lines come from.**
- With the pendant's SD card, Simulate reads the card copy made on the Preview. Lines are read ahead as the run goes, so file size is not limited.
- Without a card, the lines are read from FluidNC in parts. A large file stops briefly while each part is read.

**What it shows.** Each line is sent with a line number, and FluidNC's status reports give the line that is running (`$/use_line_numbers` is turned on for this), so the progress bar follows the machine, not the lines sent ahead. Below it is the job's toolpath, drawn as on the Framing screen: the cutting moves to scale (rapids left out), with a green dot that follows the torch. Without a card, the toolpath grows as each part of the file is read. A long file is drawn more coarsely (at most 1500 points are kept). Paused, the status shows **Paused** (Hold:0), or **Stopped** (Hold:1) while the machine is still slowing down.

**Buttons**
- **No Run button:** the dry run starts as soon as Simulate opens (FluidNC must be Idle). While it goes, the centre shows **Speed**: FluidNC's feed override, 25% to 200% in 25% steps with the hand wheel. It returns to 100% when the run ends. To run it again, go Back and press Simulate.
- **Yellow: Pause**, then **Resume**.
- **Purple: Back.** While the dry run goes, it becomes a red **Abort**.
  - Abort holds the machine first and resets only once the hold is complete, so it does not raise an "Abort during cycle" alarm.
  - "Stopping..." shows meanwhile.

The dry run also stops on Alarm, on the red Reset button, on an error reply to a line, or if the connection drops. At the end of the run the pendant returns to the Preview.

A dry run is only as safe as the file: a torch fired any other way, such as a digital output (M62/M64) or a macro, is not removed.

<img src="docs/images/simulateScene.png" width="240" alt="Simulate running at 32%: progress bar, toolpath with the green torch dot, Abort, Speed 100% and Pause">

### Plasma

Opened by the plasma logo in the centre of the main menu, or by Run on a file's Preview. The job progress bar sits just below the status bar, and the job's toolpath below it: the cutting moves to scale, as on the Framing screen, with a green dot that follows the torch. The toolpath is built when the file is read before Run.

**Running code.** Once Backup has been opened during a pause, the running code lines are shown instead of the toolpath until the job is resumed. They are also shown for a job that was not started from the pendant's Preview. FluidNC reports how far through the file it has *read*, so the line shown is the one FluidNC has read. This can be a little ahead of the line being cut.

While a pause parks the torch, the status shows **Parking**, then **Paused**, then **Resuming** (FluidNC's Door:2, Door:0 / Door:1, Door:3).

**Buttons** (as on the Simulate screen)
- **Left: Back** goes to the main menu. While there is something to stop it is a red **Abort**:
  1. A feed hold, so the machine decelerates and keeps its position.
  2. A Reset (Ctrl-X) about 0.3 s after the hold, at most 2 s after the press.
  3. Back to the main menu.

  If the job is already held or homing, Abort resets at once. While jogging, it sends a jog cancel. Abort stays enabled during a job's Idle moments. At the end of a job the pendant returns to the main menu.
- **Centre: Speed** while a job runs: FluidNC's feed override, 25% to 200% in 5% steps with the hand wheel, shown in place of the button. It returns to 100% when the job ends or is stopped. While the job is paused, the centre is an orange **Backup**, which opens the Backup screen. In Idle it is an orange **Setup**, which opens **Plasma Setup** (it does not flash during a job's short Idle moments).
- **Right: Pause / Resume** (yellow) does what the physical yellow button does, and like it is always enabled: it pauses a running cut, resumes a paused one, and otherwise does nothing.

**Pause.** Pause, on screen or the physical yellow button, pauses a cut using FluidNC's parking:
- Motion stops, Z lifts to the pierce height and the torch goes off.
- Resume (or yellow again): Z goes back to the pierce height, the torch is relit, the pendant waits for the torch delay, then Z goes down to the cut height and the job carries on.
- While paused, the centre button becomes **Backup**.

<img src="docs/images/plasmaScene.png" width="240" alt="Plasma screen running Test.gcode at 60%: progress bar, toolpath with the green torch dot, Abort, Speed and Pause"> <img src="docs/images/plasmaPausedScene.png" width="240" alt="Plasma screen paused at 97%: Paused, toolpath, Abort, Backup and Resume">

### Plasma Setup

Opened by Setup on the Plasma screen in Idle. It lists the plasma settings.

- Turn the hand wheel or press **Next** to move through them.
- Press **Select** to open one.
- **Back** returns to Plasma.

| Setting | Range | Notes |
|---|---|---|
| Pierce Height | 3 mm to 10 mm, 0.01 mm a click | Default 3.8 mm |
| Torch Delay | 0.1 s to 0.5 s, 0.01 s a click | Written to FluidNC before each job |
| Torch Mode | Relay, On / Off, PWM, Plasma Spindle | The FluidNC spindle type that drives the torch |
| Cut Height | 0.01 mm to 5 mm, 0.01 mm a click | Default 1.5 mm. Also measured while the torch cuts with Z Axis enabled, if in range |
| Z Axis | Enabled / Disabled | A powered Z: Homing, parking, Backup and Simulate follow it |
| Z Jog | Enabled / Disabled | Shows or hides Z on the Jog screen. Needs Z Axis: disabling Z Axis also disables Z Jog, and Z Jog is greyed (and skipped) on the list until Z Axis is enabled again; it then stays Disabled until you enable it |
| Frame Speed | File, or 250 to 2540 mm/min (10 to 100 in/min), 50 mm/min (2 in/min) a click, with 2540 (100 in/min) as the top mm step | The speed Framing traces at. **File** (the default) uses the file's highest cutting feed, up to 100 in/min. A program's header does not change it |
| THC | Enabled / Disabled | Whether a torch height controller is fitted. Disabled (the default) greys out the THC icon on the main menu. Needs Z Axis, like Z Jog: disabling Z Axis also disables THC and greys it on the list; it then stays Disabled until you enable it. It also needs Z probing (see [THC](#thc)) |

<img src="docs/images/plasmaSetupScene.png" width="240" alt="Plasma Setup list of settings with Back, Next and Select">

On a setting's screen:
- The hand wheel changes the value, and loops round at each end.
- **Enter** (green) saves the value and returns to the list.
- **Back** (purple) returns to the list without the change.
- **Exit** (red) goes to the main menu without the change.

On the **Z Axis** and **THC** screens the buttons match the Plasma Setup list instead: **Next** (orange) moves the highlight, and **Select** (green) saves the highlighted choice and returns to the list. **Back** returns without the change.

<img src="docs/images/pierceHeightScene.png" width="240" alt="Pierce Height setting screen: 3.13mm, 0.01mm a click, 3mm to 10mm"> <img src="docs/images/torchModeScene.png" width="240" alt="Torch Mode setting screen: Relay, On / Off, PWM, Plasma Spindle"> <img src="docs/images/frameSpeedScene.png" width="240" alt="Frame Speed setting screen: 2540mm/min, 50mm/min a click, File or 250 to 2540mm/min">

Values are shown in the units chosen on the Status screen and are always stored in mm. They are saved on the pendant and survive a restart.

When a program is loaded, any of these settings that the program's header gives replace the saved values for that job only. An example header comment is "(Plasma pierce height 0.14)", in the file's units.

### Backup

Steps a paused job back through its G-code and restarts it from an earlier line. Opened by the Backup button (centre) on the Plasma screen while the job is paused. Shows the progress bar and the code, with the chosen line highlighted.

1. **Turn the hand wheel** to start backing up.
   - The first click ends the paused job with a Reset; FluidNC keeps its position and turns the torch off. This is needed because FluidNC accepts no moves while a job is held and cannot start a file part-way, so the rest of the job is run from the pendant.
   - Until the wheel is turned, Back returns to Plasma with the job still paused, and yellow resumes it as usual.
2. **Step back.** Each click moves to the start of the previous code line; spun quickly, 5 lines a click.
   - The table follows with jog moves, torch off.
   - The first click goes to the start of the line that was cutting, found by matching the table's position.
   - With Z Axis enabled, Z first moves to the pierce height.
   - Probe sequences are skipped: the wheel never stops between a G38.x line and the next torch-on (M3 / M4), so a restart doesn't probe again there.
3. **Press Run** (green, right) **or the physical yellow button** to restart from that line:
   - The pendant sends the G-code state at that line: units, plane, coordinate system, G90/G91, feed and motion mode.
   - If the torch was on at that line, the pendant lights it and waits for the torch delay. It does not do this on a rapid between cuts.
   - It then streams the rest of the lines, as Simulate does.
     - With a card in the pendant's SD slot, the lines come from the card copy made on the Preview, so a job of any length can be restarted, and the restart starts at once.
     - Without a card, the rest of the file is read from FluidNC first and must fit in the pendant's memory (about 40 KB of code).

   Pause / Resume (yellow, right) or the physical yellow button pauses and resumes the restarted job, and Abort stops it. Turning the wheel while a restarted job is paused backs up again; with a card, as far back as the start of the file.

**Buttons**
- **Purple: Back.** After the wheel has been turned, Back goes to the main menu, because the paused job has ended. It is disabled while the restart runs.
- **Red: Abort** (centre) works as Abort does on the Plasma screen:
  - A running restart stops sending, is feed-held, then reset (torch off).
  - A paused job or homing is reset at once.
  - A stepping move is cancelled.
  - Then the pendant goes to the main menu.
- **Right**, as the physical yellow button: a green **Run** restarts from the chosen line once the table is at its start; while the restarted job runs, a yellow **Pause** and **Resume**. Greyed otherwise.

<img src="docs/images/backupScene.png" width="240" alt="Backup: code lines with the chosen line highlighted, Run: restart here (torch on), Back, Abort and Run">

### G-Code

Opened by the G-Code icon on the main menu: a list of G-code tools, laid out like the Plasma Setup list (the hand wheel moves the highlight, **Select** opens one, **Back** returns to the menu).

- **Strip 'Z' Code** opens a file list from FluidNC's SD card, browsed like Files (**Up..** / **Down..** for folders); the orange **Next** (centre) steps to the next file, wrapping round, as a click of the hand wheel does. **Open** on a file asks "Strip Z code from file?" with a green **Yes** and a red **No** (no Back). Yes reads the file from FluidNC (Idle only) and writes a copy without its Z moves to the **pendant's** SD card, as `/pendant/noz/<file name>`. It needs a card in the pendant. **Cancel** stops it and removes the half-written copy.
  - Z words are removed; the rest of each line (comments, torch commands, feeds) is kept.
  - Probe lines (G38.x) are left out.
  - A line left with no axis word is left out if it needs one (G92, G10, G28, G30, G53), keeping its F word if it had one. A line that was only a Z move is left out.
  - The screen shows the file name and a loading bar, as on the Preview, with the lines read, then "Loaded". **Simulate** and **Run** are always labelled, and greyed until the copy is ready.
  - When it is done (and FluidNC is Idle), **Simulate** (orange, centre) and **Run** (green, right) use the stripped copy. FluidNC can't run a file on the pendant's card, so the pendant streams it line by line on the Simulate screen:
    - **Simulate** is the usual dry run, torch off.
    - **Run** is titled Run and is a real cut: the torch commands are sent, the plasma settings (parking, torch delay) are sent first as for a normal Run, and Pause parks (Z up, torch off) as the physical yellow button does. Abort holds, then resets (torch off).
    - If the link to FluidNC drops during a streamed Run, the pendant can't stop the machine: FluidNC finishes the few lines it already has and stays where it is, **with the torch still on** until it is reset. Keep the physical E-stop in reach.
  - Back gives the card's memory back; the copy stays on the card.

<img src="docs/images/gcodeScene.png" width="240" alt="G-Code list with Strip 'Z' Code, Back and Select"> <img src="docs/images/stripConfirmScene.png" width="240" alt="Strip Z code from file? Test.gcode, with a red No and a green Yes"> <img src="docs/images/stripScene.png" width="240" alt="Strip Z Code: Test.gcode loaded, 437 lines, Back, Simulate and Run">

### Framing

Traces the outline of a part with the torch off, so you can check it fits the sheet before cutting. Opened by the frame icon on the main menu. Based on the Frame button of [FigUI](https://github.com/figamore/FigUI) (see Credits).

**Choosing a part.** The icon opens a file list from FluidNC's SD card, browsed like Files (**Up..** / **Down..** for folders, the hand wheel or the orange **Next** to step through the files). **Load** reads the file (FluidNC must be Idle; a 2,300-line file takes about 15 s; the file name, a loading bar and the line count are shown) and shows the Framing screen. **Back** there returns to the list, to try another part. This does not load the file for a job (as Files does), and no pendant SD card is needed.

**The Framing screen** shows a to-scale preview of the frame (a green dot marks where it starts and ends, and follows the torch while the frame is traced), as large as the screen allows, and the part's size. A message (Stopped, or FluidNC refusing a move) shows in place of the size until the next Run. Paused, the status shows **Paused** (Hold:0), or **Stopped** (Hold:1) while the machine is still slowing down, as on Simulate.

- Only **cutting moves** count: G1, G2 and G3 moves in X or Y, with arcs followed every 1.5 mm. Rapids (G0) and Z-only moves are left out.
- **Centre: Rect / Cont** (the boxed one is used; a press swaps them, and the choice is saved):
  - **RECTangle** traces the box round all the cutting moves.
  - **CONTour** traces the part's outer cut (the cut whose box is the whole part's, lead-in included). If there is no such cut, it traces the outline round all the cuts (the convex hull), and the size shows "(hull)".
- **Frame feed:** **Frame Speed** on Plasma Setup. With Frame Speed set to **File** (the default), the highest feed (F) of the file's cutting moves, up to 2540 mm/min (100 in/min), or 1000 mm/min if the file gives none. The hand wheel does nothing here until the frame is running.
- **Green: Run** (FluidNC Idle, no job running) traces the frame. Every move is a G1 at the frame feed, in the file's units and work coordinate system (for example `G20 G90 G94 G54` first for an inch file), ending back at the first point. **Z never moves** and no torch command is sent: the frame runs at the torch's present height, so raise the torch clear of the sheet first.
- While tracing, the buttons and the hand wheel work as on the Simulate screen:
  - **Red: Abort** (left) holds the motion, then resets once the table has stopped, so there is no alarm. The physical red button resets at once, as everywhere.
  - **Speed** (centre) shows the feed override, 25% to 200% of the frame feed, set with the hand wheel in 25% steps. It starts at 100% (the frame feed) and goes back to 100% when the frame ends.
  - **Yellow: Pause / Resume** (right, and the physical yellow button) is a plain feed hold, not the plasma pause, which would lift Z.
- A file that cuts with relative moves (G91), or that has no cutting moves, is not framed; the screen says why.

<img src="docs/images/framingFilesScene.png" width="240" alt="Framing file list with Test selected, Back, Next and Load"> <img src="docs/images/framingScene.png" width="240" alt="Framing RECTangle preview of Test: 70.0mm x 45.9mm, Back, Rect / Cont and Run"> <img src="docs/images/framingContScene.png" width="240" alt="Framing CONTour preview of Test: the part's outer cut">

### THC

Opened by the **THC** icon on the main menu (Plasma Setup > THC must be Enabled). It is the Plasma screen, with the same status, progress bar, buttons and hand wheel (Abort, Speed, Pause, Backup while paused), but in place of the toolpath it lists the torch height controller's running values, most important first:

| Line | Shows |
|---|---|
| Arc Voltage | The measured arc voltage: green within 2 V of the set voltage, yellow otherwise |
| Set Voltage | The target voltage in use (the THC Setup value while there is no link) |
| State | Active (green), waiting or holding the height (yellow, for example Anti-Dive or Slow: Hold), Fault (red), Idle or Off |
| Z Correction | How far the THC has moved Z from the cut height |
| Speed | The X/Y speed: yellow below the speed threshold, where the THC holds the height |
| THC Link | OK (green), or No link (red) when no report has come for 1 s |

> **Note: the THC needs a powered Z axis and Z probing.** Leave **THC** Disabled on Plasma Setup if the machine has no Z axis (**Z Axis** Disabled), or if Z probing is not enabled. The THC works by moving Z, and it starts from the cut height, which is only correct if the program probes the material before each pierce. The pendant helps with both: disabling **Z Axis** also disables THC, and with THC Enabled, **Run** on a file without a probe line (G38.x) asks "No Z probing found, but THC is enabled. Run it anyway?". It only looks for a probe line anywhere in the file, so it does not check that every pierce is probed, and it cannot see probing done in a macro. Disabling THC on the pendant only greys out the THC icon; it does not switch off a THC that is fitted, so turn that off at its own enable switch.

The THC is a separate board: [SmartTHC](https://github.com/guiguijke/SmartTHC) ported to an **ESP32-S3-DevKitC-1U**.

- **Hardware:** no display or encoder. An external 2.4 GHz antenna goes on the board's u.FL socket, and the board sits in a 3D-printed plastic box on the outside of the controller enclosure.
- **Link:** the THC has its own ESP-NOW radio on FluidNC's channel. The pendant talks to FluidNC and to the THC, and FluidNC is not changed. Only status and settings go over the radio; the height control is local and wired.
- **Standalone:** the THC saves its settings, so it keeps working without the pendant.

The link works in ESP-NOW mode only (in UART mode the screen shows **No link** and the THC runs on its saved settings), and has not been tested on hardware yet. Until the THC is paired and heard, the values show "--" and **No link**. In Idle, the orange **Setup** (centre) opens THC Setup.

<img src="docs/images/thcScene.png" width="240" alt="THC screen in Idle: Arc Voltage, Set Voltage 110.0V, State, Z Correction, Speed, THC Link No link; Back, Setup and Pause">

### THC Setup

Lists SmartTHC's seven settings, then **Pair THC**, and works like Plasma Setup: the hand wheel or **Next** moves the highlight, **Select** opens a setting, and **Back** returns to THC. On a setting's screen the hand wheel changes the value (looping round at each end), **Enter** (green) saves it, **Back** returns without the change, and **Exit** (red) goes to the main menu without the change.

| Setting | Range | Default |
|---|---|---|
| Set Voltage | 50 V to 200 V, 1 V a click | 110 V |
| V Correction | 0.50 to 2.00, 0.01 a click | 1.00 |
| Cut Speed | 100 to 10000 mm/min, 100 mm/min a click (5 to 390 in/min, 5 in/min a click) | 1300 mm/min |
| Speed Thresh | 0% to 100% of the cut speed, 10% a click | 80% |
| PID Kp | 0 to 1500, 1 a click | 30 |
| PID Ki | 0 to 50, 0.5 a click | 7.5 |
| PID Kd | 0 to 100, 0.5 a click | 2.0 |

The ranges, steps and defaults are SmartTHC's. The THC's own saved settings are the reference: while it is linked, the list shows the values the THC is using. **Enter** saves a value on the pendant and sends it to the THC, which checks it, uses it and saves it; a value sent while the THC is not heard goes when it is. V Correction is only accepted with the arc off; otherwise "THC busy: try after cut" shows at the top for a few seconds. The THC keeps its saved copy, so it also works without the pendant.

**Pair THC** (the last line) opens the pairing screen. If the THC is not paired, the search starts at once: power the THC on, or hold its BOOT button for 3 seconds, and it accepts pairing for 2 minutes after that. Its LED is cyan while it accepts pairing. Once paired, the screen shows the THC's address and firmware, with **Re-pair** (centre) and **Forget** (red, right). The pairing uses a P-256 key exchange and an encrypted ESP-NOW peer, and each setting change carries its own authentication tag, so it can't be replayed. The protocol is in [src/ThcLinkProtocol.h](src/ThcLinkProtocol.h); the same file is in the THC firmware.

<img src="docs/images/thcSetupScene.png" width="240" alt="THC Setup list: Set Voltage 110V, V Correction 1.00, Cut Speed 1300mm/m, Speed Thresh 80%, PID Kp 30, Ki 7.5, Kd 2.0; Back, Next and Select"> <img src="docs/images/thcSetVoltageScene.png" width="240" alt="Set Voltage setting screen: 110V, 1V a click, 50V to 200V">

### THC display

An optional 2.8" screen for the THC itself: an **ELEGOO 2.8" ESP32 display** (LCDWIKI E32R28T, resistive touch) running the `thcdisplay` build of this firmware. A resistive ESP32-2432S028R CYD has the same screen and touch pins. It has only the THC running screen and THC Setup, and works alongside the pendant. It has not been tested on hardware yet.

- **Wiring:** its serial socket goes to the THC controller board's DISPLAY socket with a 4-wire 1.25 mm cable, pin 1 to pin 1: 5 V, GND, TX, RX. Check the cable first: some are made with the order reversed, which would put 5 V on the wrong pin. The ESP32-2432S028R's P1 socket has another order (5 V, TX, RX, GND), so its cable must be re-pinned. There is no pairing.
- **Running screen:** the THC state, the measured arc voltage, the set voltage, Z correction and speed. **Setup** (centre) opens THC Setup when the THC is in Idle or Fault. When a cut starts, the display goes back to the running screen.
- **THC Setup:** tap a line to open it, then tap or hold **-** and **+**. They stop at each end of the range. **Enter** sends the value to the THC, which saves it. With no link, the value is not changed.

```sh
pio run -e thcdisplay -t upload      # firmware
pio run -e thcdisplay -t uploadfs    # button images
```

Switch the THC off and unplug the display cable before connecting USB: they share the serial port and the 5 V supply.

---

## Credits

This firmware is licensed under the GNU GPL v3 (see [LICENSE](LICENSE)). It builds on the work of:

- [FluidDial](https://github.com/bdring/FluidDial) by Barton Dring (bdring) and contributors: the pendant firmware this is a fork of (GPLv3).
- Figamore: the ESP-NOW link, pairing and connection screens, and the display and brightness settings (files marked "2026 - Figamore" in `src/`).
- [FigUI](https://github.com/figamore/FigUI) by Figamore (GPLv3): the Framing screen follows its Frame feature (`src/lib/gcodeOutline.ts`): cutting moves only, sampled arcs, and RECTangle / CONTour with a convex-hull fallback. The pendant code is a new implementation for the ESP32 (`src/FramingScene.cpp`).
- [dJOS1475/FluidDial-CYD](https://github.com/dJOS1475/FluidDial-CYD): the red-button power off (deep sleep) was ported from it, and the Wi-Fi removal followed its v2.2.0.
- [LovyanGFX](https://github.com/lovyan03/LovyanGFX) for the display and touch drivers, and [ESP Web Tools](https://esphome.github.io/esp-web-tools/) for the web installer.
- [SmartTHC](https://github.com/guiguijke/SmartTHC) by guiguijke (GPLv3): the torch height controller the THC screens are for; THC Setup uses its settings, ranges, steps and defaults.
- G-Code icon (`data/gcodetp.png`): [G-code icon vector image](https://www.freepik.com/premium-vector/g-code-icon-vector-image-can-be-used-3d-printing_229407047.htm) from Freepik, resized for the pendant and redrawn as a plain circle.

---

## Building and Flashing from Source

Requires [PlatformIO](https://platformio.org/), either the PlatformIO IDE extension for VS Code or the CLI. The pendant's environment is `cyddial`. It handles both resistive and capacitive CYDs, with the buttons and ESP-NOW enabled. A second one, `thcdisplay`, is only for the optional [THC display](#thc-display).

```sh
pio run -e cyddial -t upload             # build and flash the firmware
pio run -e cyddial -t uploadfs           # flash the screen icons (LittleFS image from data/)
pio run -e cyddial -t build_merged       # one merged image: .pio/build/cyddial/merged-flash.bin
```

- After adding or changing a PNG in `data/`, run `python tools/png2raw.py`, then `uploadfs`. The firmware draws the icons from the `.raw` files.
- Per-developer settings, such as the upload port, go in `platformio.local.ini`. This file is not committed to git.

For pin assignments and other build details, see [CLAUDE.md](CLAUDE.md).
