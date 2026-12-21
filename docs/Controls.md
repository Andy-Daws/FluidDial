# How the controls are wired

The CYD pendant takes input from on-screen buttons, three hard-wired push
buttons, the hand wheel and its push button.

## On-screen buttons (purple, orange, green)

These are the three buttons in the strip along the bottom of the touch screen. A
tap calls the current scene's handler for that button:

| On-screen button | Handler |
|---|---|
| Purple (left) | `onPurpleButtonPress()` |
| Orange (centre) | `onDialButtonPress()` |
| Green (right) | `onGreenButtonPress()` |

The home screen (main menu) has no on-screen buttons: the strip shows the
machine state instead, and taps on it are ignored (`showButtons()` returns
false, see `redrawButtons()` and `screen_button_touched()` in
`src/Hardware2432.cpp`).

Swipes (flicks) on the touch screen do nothing on any screen: going back is
always the purple Back button, so a stray swipe cannot change the screen.

## Hard-wired buttons and the hand wheel

The hard-wired buttons are read in `dispatch_events()` in `src/Scene.cpp` and
debounced (25 ms). They do the same thing on every screen and are not mapped
to the on-screen button handlers (`PHYSICAL_BUTTONS_DRIVE_SCENES` is 0).

| Button | Action | When |
|---|---|---|
| Red, GPIO4 | Reset (Ctrl-X) to FluidNC: motion stops, the machine goes into Alarm. Held for 5 s: power off (deep sleep); a press wakes it | Always, even when the UI is locked |
| Yellow, GPIO16 | While a job runs, the safety-door command: FluidNC parks (Z up, torch off). Cycle Start (resume) when held or parked. A scene can take the press instead (`onPauseButton()`): Backup uses it for Run, and Framing for a plain Feed Hold / resume, as parking would move Z | Pause always; resume not while locked |
| Blue, GPIO17 | Back to the saved Pause Home position (X / Y at rapid, Z at 1000 mm/min) | Idle only, not locked, and only after Pause Home or Home has been pressed |
| Hand-wheel push button, GPIO35 | Passed to the scene (`onRotaryButtonPress()`): on the home screen it opens the highlighted icon, including the centre plasma logo | Not while locked. Capacitive CYD only; needs an external pull-up |
| Hand wheel | Passed to the scene (`onEncoder()`): moves a selection, jogs, or changes a value, depending on the screen | Not while locked |

**Button Test screen** (Settings, More, More): the hard-wired buttons only
report to the screen (`capturesPhysicalButtons()`), so none of the actions
above happen there; each press is counted instead.

## Lockout switch

A switch on GPIO34 (the photoresistor pad) locks the UI while it is on.
Touch, the hand wheel and its push button, the blue button and resume are then
ignored. The red button and Feed Hold still work.

The red button is a software stop sent over the pendant link, not a
safety-rated hardware E-stop.
