// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#pragma once
#include "GrblParserC.h"

// Same states as FluidNC except for the last one
enum state_t {
    Idle = 0,   // Must be zero.
    Alarm,      // In alarm state. Locks out all g-code processes. Allows settings access.
    CheckMode,  // G-code check mode. Locks out planner and motion only.
    Homing,     // Performing homing cycle
    Cycle,      // Cycle is running or motions are being executed.
    Hold,       // Active feed hold
    Jog,        // Jogging mode.
    DoorOpen,
    DoorClosed,
    GrblSleep,     // Sleep state.
    ConfigAlarm,   // You can't do anything but fix your config file.
    Critical,      // You can't do anything but reset with CTRL-x or the reset button
    Disconnected,  // We can't talk to FluidNC
};

enum class JogFlowControl : uint8_t {
    Blocking,  // UART: send_jog_line() waits for the response itself
    Timed,     // Lossy networked (ESP-NOW): bound queued motion by estimated execution time
    Window,    // (unused: was for the removed Wi-Fi link) bound un-acked $J lines
};

// Variables and functions to model the state of the FluidNC controller

extern state_t     state;
extern state_t     previous_state;
extern const char* my_state_string;
// my_state_string as shown on screen (the Door:n states of a pause show as
// Paused / Parking / Resuming)
const char* state_label();
// Set by Simulate while it draws its status: Hold:0 shows as "Paused",
// Hold:1 as "Stopped"
extern bool hold_labels;

extern int                n_axes;
extern pos_t              myAxes[6];
extern bool               myLimitSwitches[6];
extern bool               myProbeSwitch;
extern const char*        myCtrlPins;
extern const char*        myFile;
extern file_percent_t     myPercent;
// SD job in the last status report: myJobActive while its "SD:" field is
// present, myJobPercent to 0.01% (myPercent is whole percent only),
// myJobFile the path FluidNC reports
extern bool               myJobActive;
extern float              myJobPercent;
extern char               myJobFile[96];
extern override_percent_t myFro;
extern override_percent_t mySro;
extern uint32_t           myFeed;
extern uint32_t           mySpeed;
extern int                lastAlarm;
extern int                lastError;
extern uint32_t           errorExpire;
// Pendant display units, set on the pendant (orange "mm/in" on the Status
// screen) and saved in NVS, independent of FluidNC: positions, jog
// distances / rates and their display. Jog commands carry their own G20/G21.
extern bool               inInches;
// FluidNC's own modal units (G20 = true), from its $G reply. Used where a
// command has no unit word and so runs in FluidNC's units (Pause Home).
extern bool               fncInches;
extern uint32_t           mySelectedTool;

int num_digits();

void send_line(const char* s, int timeout = 2000);
// Around the main loop's reading of FluidNC's replies: send_line() calls
// made meanwhile are held, and sent by fnc_rx_end()
void fnc_rx_begin();
void fnc_rx_end();

// A job is paused: feed hold, or parked by the safety-door command
// (PlasmaSettings.h), ready to resume
inline bool job_paused() { return state == Hold || state == DoorClosed; }
// In Hold, the machine has come to a stop ("Hold:0"; "Hold:1" while it
// slows down). A reset then keeps the position: no alarm.
extern bool hold_complete;
// The N number of the line FluidNC is running, from the last status report
// ("|Ln:"), or 0 if it gave none. (GrblParser reads the field but never
// passes it on, so observe_fnc_rx() picks it out of the report.)
extern int myLineNum;
void send_jog_line(const char* s);  // nonblocking network jog send
void send_linef(const char* fmt, ...);

JogFlowControl jog_flow_control();
void send_jog_cancel();

int  jog_window_outstanding();
void jog_window_reset();

const char* intToCStr(int val);
const char* axisNumToCStr(int axis);
char        axisNumToChar(int axis);

state_t     decode_state_string(const char* state_string);
const char* decode_error_number(int error_num);
const char* mode_string();
bool        alarm_is_homing();
bool        alarm_is_critical();

bool fnc_is_connected();
void set_disconnected_state();

void update_rx_time();

// Observe raw FluidNC receive bytes so probe reports can be delivered despite
// the pinned GrblParser release expecting the wrong separator in [PRB:] lines.
int observe_fnc_rx(int ch);

// Bounded boot-time probe over UART: discards bootloader noise then sends
// XON + status-report queries until FluidNC responds, or `budget_ms`
// elapses. Returns true on response. Bytes read here are discarded, NOT
// fed to the parser — current_scene may not be set yet at boot time.
bool pendant_wait_for_fluidnc_ready(uint32_t budget_ms);

extern pos_t toMm(pos_t position);
extern pos_t fromMm(pos_t position);
