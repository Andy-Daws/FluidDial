// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Preview: opened from Files with green "Load" on a file. Shows 7 lines of
// the G-code (fetched from FluidNC with $File/ShowSome), scrolled with the
// hand wheel; green "Run" starts the job and Status replaces this screen.

#include <string>
#include "Scene.h"
#include "FileParser.h"
#include "RunCode.h"
#include <map>
#include <cstring>

extern Scene          plasmaScene;
extern Scene          confirmScene;
extern const GFXfont* font[];  // Text.cpp

class FilePreviewScene : public Scene {
    std::string _error_string;
    std::string _filename;
    bool        _needlines  = false;  // a $File/ShowSome request is waiting for its reply
    int         _firstline  = 0;      // first line wanted (moves with the wheel)
    int         _shownfirst = 0;      // first line of the lines on screen
    bool        _at_end     = false;  // the shown lines reach the end of the file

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

    // Run first reads the whole file into RunCode (code lines only, for the
    // running-code display on Plasma), SCAN_CHUNK lines per request, and
    // only then sends $SD/Run. Purple cancels the reading.
    static const int      SCAN_CHUNK      = 50;  // lines per request: each chunk is held in RAM while added
    static const uint32_t SCAN_TIMEOUT_MS = 5000;  // no reply to a chunk
    bool                  _scanning       = false;
    int                   _scan_next      = 0;
    uint32_t              _scan_sent      = 0;
    uint32_t              _scan_shown     = 0;  // last progress redraw

public:
    FilePreviewScene() : Scene("Preview", 4) {}

    void scan_request() {
        _needlines = true;
        _scan_sent = millis();
        request_file_preview(_filename.c_str(), _scan_next, SCAN_CHUNK);
    }
    void scan_cancel() {
        _scanning  = false;
        _needlines = false;
        runcode_clear();
    }
    void get_lines() {
        _needlines  = true;
        _fetch_due  = false;
        _last_fetch = millis();
        request_file_preview(_filename.c_str(), _firstline, _nlines);
    }

    // Set while ConfirmScene asks about Delete, so its reply is not
    // mistaken for a new file name when it pops back here
    bool        _confirming_delete = false;
    std::string _confirm_msg;

    void onEntry(void* arg) {
        if (_confirming_delete) {
            _confirming_delete = false;
            if (arg && strcmp((const char*)arg, "Confirmed") == 0) {
                deleteAndReturn();
            }
            return;
        }
        if (arg) {
            // A new file: start at its top, with nothing left from the last one
            _filename = (char*)arg;
            _firstline = _shownfirst = 0;
            _at_end                  = false;
            _error_string.clear();
            _lines.clear();
            get_lines();
        } else {
            _needlines = false;
        }
    }
    void onFileLines(int firstline, const std::vector<std::string>& lines) {
        _needlines = false;
        if (_scanning) {
            for (auto const& line : lines) {
                runcode_add_line(line);
            }
            mem_mark("reading file");  // the chunk and the lines kept so far
            _scan_next += lines.size();
            if ((int)lines.size() < SCAN_CHUNK) {
                // Whole file read: start the job
                runcode_finish();
                _scanning = false;
                send_linef("$SD/Run=%s", _filename.c_str());
                reDisplay();
                return;
            }
            scan_request();
            if (millis() - _scan_shown > 250) {
                _scan_shown = millis();
                reDisplay();  // progress
            }
            return;
        }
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
        if (_needlines) {
            if (_scanning) {
                scan_cancel();  // nothing is run if the file cannot be read
            }
            _needlines    = false;
            _error_string = errstr;
            reDisplay();
        }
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
        if (_scanning) {
            if (millis() - _scan_sent > SCAN_TIMEOUT_MS) {
                scan_cancel();
                _error_string = "No reply";
                reDisplay();
            }
            return;
        }
        if (_fetch_due && (millis() - _last_fetch) >= FETCH_MS) {
            get_lines();
        }
    }

    // Orange = Delete: ask first, then remove the file from FluidNC's SD card
    void onDialButtonPress() {
        if (state != Idle || _scanning) {
            return;
        }
        size_t      slash = _filename.rfind('/');
        std::string base  = slash == std::string::npos ? _filename : _filename.substr(slash + 1);
        _confirm_msg       = "Delete file?\n" + base;
        _confirming_delete = true;
        ackBeep();
        push_scene(&confirmScene, (void*)_confirm_msg.c_str());
    }

    // Send the delete, then back to Files with its list read again
    void deleteAndReturn() {
        _needlines = false;
        _fetch_due = false;
        request_file_delete(_filename.c_str());
        fileVector.clear();  // Files' onEntry re-reads the folder when this is empty
        pop_scene();
    }

    void onEncoder(int delta) override {
        if (!_scanning) {
            scroll(delta);
        }
    }

    void onPurpleButtonPress() {
        if (_scanning) {
            scan_cancel();
            ackBeep();
            reDisplay();
            return;
        }
        if (state == Idle) {
            pop_scene();
            ackBeep();
        }
    }

    void onDROChange() { reDisplay(); }

    // Green = Run: read the file for the running-code display, then run it
    void onGreenButtonPress() {
        if (state == Idle && !_scanning) {
            ackBeep();
            _error_string.clear();
            _fetch_due = false;
            runcode_begin(_filename, fileInfo.fileSize);
            _scanning   = true;
            _scan_next  = 0;
            _scan_shown = millis();
            scan_request();
            reDisplay();
        }
    }

    // The job has started: Plasma (progress bar, Abort) takes this screen's
    // place; Back on Plasma goes to the main menu
    void onStateChange(state_t old_state) {
        if (state == Cycle) {
            activate_scene(&plasmaScene);
        }
    }

    void reDisplay() {
        background();
        drawMenuTitle(name());

        const char* grnLabel = "";
        const char* purpleLabel = "";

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
            } else if (_needlines) {
                text("Reading File", 120, 120, WHITE, TINY, middle_center);
            } else {
                text("Empty File", 120, 120, WHITE, SMALL, middle_center);
            }
            grnLabel = "Run";
            purpleLabel = "Back";
        } else {
            centered_text("Invalid State", 105, WHITE, SMALL);
            centered_text("File Preview", 145, WHITE, SMALL);
        }

        drawButtonLegends(purpleLabel, grnLabel, state == Idle ? "Delete" : "");
        drawStatusSmall(21);
        refreshDisplay();
    }
};
FilePreviewScene filePreviewScene;
