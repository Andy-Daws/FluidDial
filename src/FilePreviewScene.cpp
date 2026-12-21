// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Preview: opened from Files with green "Load" on a file. Shows 7 lines of
// the G-code (fetched from FluidNC with $File/ShowSome), scrolled with the
// hand wheel; green "Run" starts the job and Plasma replaces this screen.
// Orange "Simulate" opens the Simulate screen (Back there returns here).
// (Delete is on the Files screen's orange button.)
//
// Before a job runs, the whole file is read once for RunCode.h (running
// code on Plasma, Backup). With the pendant's SD card fitted, that read
// starts as soon as the Preview opens and goes on in the background (in
// 50-line chunks between the screen's own reads) into files on the card;
// Run is greyed ("Loading" and the percentage) until it is done, then
// starts the job at once. Simulate can be used meanwhile: the loading
// pauses while Simulate is open. Back to Files drops the load and
// releases the card (its memory). Without a card the file is read into
// RAM when Run is pressed, as before.

#include <string>
#include "Scene.h"
#include "FileParser.h"
#include "RunCode.h"
#include "PlasmaSettings.h"  // plasma_config_for_run()
#include "GcodeState.h"     // header_apply()
#include "PendantSD.h"
#include <map>
#include <cstring>

extern Scene          plasmaScene;
extern Scene          simulateScene;
extern const GFXfont* font[];  // Text.cpp

class FilePreviewScene : public Scene {
    std::string _error_string;
    std::string _filename;
    int         _file_size  = 0;
    int         _firstline  = 0;      // first line wanted (moves with the wheel)
    int         _shownfirst = 0;      // first line of the lines on screen
    bool        _at_end     = false;  // the shown lines reach the end of the file
    bool        _got_lines  = false;  // a reply to the screen's own read has come

    // One $File/ShowSome request at a time; the reply belongs to it
    enum class Req { None, Show, Scan };
    Req      _req      = Req::None;
    uint32_t _req_sent = 0;
    int      _retries  = 0;  // a scan chunk asked again after no reply

    // The wheel only moves _firstline; the request is sent from onPoll() at
    // most every FETCH_MS, so fast scrolling sends one request, not dozens
    static const uint32_t FETCH_MS    = 120;
    bool                  _fetch_due  = false;
    uint32_t              _last_fetch = 0;

    std::map<int, std::string> _lines;

    static const int _nlines = 7;

    // Lines are left-aligned at LINE_X and cut with " ..." at the screen edge
    static const int LINE_X = 25;
    static const int LINE_W = 240 - LINE_X - 4;

    // Reading the whole file into RunCode, SCAN_CHUNK lines per request.
    //   _loading:  in the background, onto the SD card (Run greyed)
    //   _scanning: after Run without a card, into RAM ("Reading file"
    //              screen; Purple cancels); $SD/Run follows
    static const int      SCAN_CHUNK      = 75;     // lines per request: each chunk is held in RAM while added
    static const uint32_t REPLY_TIMEOUT   = 5000;  // no reply to a request
    static const int      SCAN_RETRIES    = 2;
    bool                  _loading        = false;
    bool                  _loaded         = false;  // RunCode holds this file, read from the card
    bool                  _scanning       = false;
    bool                  _sim_wanted     = false;  // Simulate pressed while a reply was due
    int                   _scan_next      = 0;
    uint32_t              _scan_shown     = 0;  // last progress redraw

    bool scan_active() { return _loading || _scanning; }

    void send_show() {
        _req        = Req::Show;
        _req_sent   = millis();
        _fetch_due  = false;
        _last_fetch = millis();
        request_file_preview(_filename.c_str(), _firstline, _nlines);
    }
    void send_scan() {
        _req      = Req::Scan;
        _req_sent = millis();
        request_file_preview(_filename.c_str(), _scan_next, SCAN_CHUNK);
    }
    void scan_cancel() {
        _scanning = _loading = _loaded = false;
        runcode_clear();
        update_button_states();
    }
    void start_scan() {
        runcode_begin(_filename, _file_size);
        _scan_next  = 0;
        _retries    = 0;
        _scan_shown = millis();
    }
    // The job, once the file is read
    void run_job() {
        plasma_config_for_run();  // parking and torch delay, from the pendant's settings
        send_linef("$SD/Run=%s", _filename.c_str());
    }
    // FluidNC answers $File/ShowSome only when Idle or in Alarm
    bool can_read() { return state == Idle || state == Alarm; }
    // Back works whenever nothing is moving: in Alarm too (a dry run
    // stopped by a failed probe, ...), so the screen can be left and the
    // alarm cleared
    bool can_leave() { return state != Cycle && state != Hold && state != Homing && state != Jog && state != DoorOpen && state != DoorClosed; }

    // Start loading the file onto the card, if there is one
    void start_loading() {
        _loaded = false;
        if (runcode_ready() && runcode_on_sd() && runcode_path() == _filename && runcode_file_size() == _file_size) {
            _loaded = true;  // read already (this file, opened again)
            return;
        }
        start_scan();  // (runcode_begin() mounts the card)
        if (!runcode_on_sd()) {
            runcode_clear();  // the card cannot be written: Run reads the file into RAM
            return;
        }
        _loading = true;
    }

    // Send whatever is due: the screen's own lines first, then the next chunk
    void pump() {
        if (_req != Req::None || _sim_wanted) {
            return;
        }
        if (_fetch_due && millis() - _last_fetch >= FETCH_MS) {
            send_show();
            return;
        }
        if (scan_active() && can_read()) {
            send_scan();
        }
    }

public:
    FilePreviewScene() : Scene("Preview", 4) {}

    void onEntry(void* arg) {
        _req        = Req::None;  // a reply due before leaving is not waited for
        _sim_wanted = false;
        if (arg) {
            // A new file: start at its top, with nothing left from the last one
            _filename  = (char*)arg;
            _file_size = fileInfo.fileSize;
            _firstline = _shownfirst = 0;
            _at_end                  = false;
            _got_lines               = false;
            _error_string.clear();
            _lines.clear();
            _scanning = _loading = false;
            send_show();
            start_loading();
        } else if (_loading) {
            _retries = 0;  // back from Simulate: carry on loading
        }
        update_button_states();
    }

    void onFileLines(int firstline, const std::vector<std::string>& lines) {
        Req req = _req;
        _req    = Req::None;
        if (req == Req::Scan && firstline == _scan_next && scan_active()) {
            for (auto const& line : lines) {
                runcode_add_line(line);
            }
            mem_mark("reading file");  // the chunk and the lines kept so far
            _scan_next += lines.size();
            _retries = 0;
            if ((int)lines.size() < SCAN_CHUNK) {
                // Whole file read
                runcode_finish();
                if (_scanning) {
                    _scanning = false;
                    run_job();
                } else {
                    _loading = false;
                    _loaded  = runcode_on_sd();  // (the card failed part-way: read again at Run)
                    if (!_loaded) {
                        runcode_clear();
                    }
                    update_button_states();
                }
                reDisplay();
            } else if (millis() - _scan_shown > 250) {
                _scan_shown = millis();
                reDisplay();  // progress
            }
        } else if (req == Req::Show) {
            show_lines(firstline, lines);
        }
        if (_sim_wanted) {
            open_simulate();
            return;
        }
        pump();
    }
    void show_lines(int firstline, const std::vector<std::string>& lines) {
        _got_lines = true;
        if (lines.empty() && firstline > 0) {
            // Scrolled past the end: keep the last lines on screen
            _at_end    = true;
            _firstline = _shownfirst;
            reDisplay();
            return;
        }
        _error_string.clear();
        _lines.clear();
        _shownfirst = firstline;
        _at_end     = (int)lines.size() < _nlines;
        for (auto const& line : lines) {
            _lines[firstline++] = line;
        }
        reDisplay();
    }
    // Only errors that answer this screen's own file request are shown
    void onError(const char* errstr) {
        if (_req == Req::None) {
            return;
        }
        Req req = _req;
        _req    = Req::None;
        if (req == Req::Scan) {
            bool was_scanning = _scanning;
            scan_cancel();  // nothing is run if the file cannot be read
            if (!was_scanning) {
                pump();
                return;  // background load: Run reads the file again
            }
        }
        _error_string = errstr;
        reDisplay();
    }
    void scroll(int updown) {
        if (updown == 0 || (updown > 0 && _at_end)) {
            return;  // no further down than the end of the file
        }
        int fl = _firstline + updown;
        if (fl < 0) {
            fl = 0;
        }
        if (fl != _firstline) {
            _firstline = fl;
            _fetch_due = true;
        }
    }

    void onPoll() override {
        if (_req != Req::None && millis() - _req_sent > REPLY_TIMEOUT) {
            Req req = _req;
            _req    = Req::None;
            if (req == Req::Scan) {
                if (++_retries > SCAN_RETRIES) {
                    bool was_scanning = _scanning;
                    scan_cancel();
                    if (was_scanning) {
                        _error_string = "No reply";
                        reDisplay();
                    }
                }
            }
            if (_sim_wanted) {
                open_simulate();
                return;
            }
        }
        pump();
    }

    void open_simulate() {
        _sim_wanted = false;
        push_scene(&simulateScene, (void*)_filename.c_str());  // the file to dry-run
    }

    // Orange = Simulate: open the Simulate screen; its Back returns here.
    // While a chunk is being read it opens when the reply has come (the
    // reply would otherwise go to Simulate).
    void onDialButtonPress() override {
        if (state != Idle || _scanning || _sim_wanted) {
            return;
        }
        ackBeep();
        if (_req != Req::None) {
            _sim_wanted = true;
            return;
        }
        open_simulate();
    }

    void onEncoder(int delta) override {
        if (!_scanning) {
            scroll(delta);
        }
    }

    void onPurpleButtonPress() {
        if (_scanning) {
            // Cancel while the file is read for Run: nothing is run, and
            // the screen goes back to Files (as Back would), not the Preview
            scan_cancel();
            ackBeep();
            pop_scene();
            return;
        }
        if (can_leave()) {
            if (_loading || _loaded) {
                scan_cancel();  // another file may be chosen; the card's memory back
            }
            _sim_wanted = false;
            pop_scene();
            ackBeep();
        }
    }

    void onDROChange() { reDisplay(); }

    ButtonLook buttonLook(int i) override {
        if (i == 2 && _loading) {
            return ButtonLook::Blanked;  // Run waits for the file to be on the card
        }
        return ButtonLook::Normal;
    }

    // Green = Run: with the file on the card, run it; otherwise read it for
    // the running-code display, then run it
    void onGreenButtonPress() {
        if (state != Idle || scan_active()) {
            return;
        }
        ackBeep();
        _error_string.clear();
        _fetch_due = false;
        if (_loaded && runcode_ready() && runcode_path() == _filename) {
            header_apply();  // the file's plasma settings, as read when loading
            run_job();
            reDisplay();
            return;
        }
        _loaded   = false;
        _scanning = true;
        start_scan();
        pump();
        reDisplay();
    }

    // The job has started: Plasma (progress bar, Abort) takes this screen's
    // place; Back on Plasma goes to the main menu
    void onStateChange(state_t old_state) {
        if (state == Cycle) {
            activate_scene(&plasmaScene);
            return;
        }
        pump();  // (Idle again: carry on loading)
    }

    void reDisplay() {
        background();
        drawMenuTitle(name());

        const char* grnLabel    = "";
        const char* purpleLabel = "";
        int         grnColor    = GREEN;
        std::string loading;

        if (_scanning) {
            text("Reading file", 120, 110, WHITE, SMALL, middle_center);
            text(std::to_string(_scan_next) + " lines", 120, 140, LIGHTGREY, TINY, middle_center);
            drawButtonLegends("Cancel", "", "");
            drawStatusSmall(21);
            refreshDisplay();
            return;
        }
        if (state == Idle) {
            if (_error_string.length()) {
                text(_error_string, 120, 120, WHITE, SMALL, middle_center);
            } else if (_lines.size()) {
                int y  = 48;
                int tl = 0;
                canvas.setFont(font[TINY]);  // auto_text() measures with the current font
                for (auto const& entry : _lines) {
                    auto_text(entry.second, LINE_X, y + tl * 22, LINE_W, WHITE, TINY, top_left, false, false);
                    ++tl;
                }
            } else if (!_got_lines) {
                text("Reading File", 120, 120, WHITE, TINY, middle_center);
            } else {
                text("Empty File", 120, 120, WHITE, SMALL, middle_center);
            }
            if (_loading) {
                loading  = "Loading\n" + std::to_string(runcode_percent_read()) + "%";
                grnLabel = loading.c_str();
                grnColor = DARKGREY;
            } else {
                grnLabel = "Run";
            }
            purpleLabel = "Back";
        } else if (state == Alarm) {
            centered_text("Alarm", 105, RED, SMALL);
            centered_text("Clear it to preview", 145, WHITE, SMALL);
        } else {
            centered_text("Invalid State", 105, WHITE, SMALL);
            centered_text("File Preview", 145, WHITE, SMALL);
        }
        if (!_scanning && state != Idle && can_leave()) {
            purpleLabel = "Back";
        }

        drawButtonLegends(purpleLabel, grnLabel, state == Idle ? "Simulate" : "", ORANGE, grnColor);
        drawStatusSmall(21);
        refreshDisplay();
    }
};
FilePreviewScene filePreviewScene;
