// Copyright (c) 2026 - FluidDial plasma pendant
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Strip Z: writes a copy of a G-code file from FluidNC's SD card, without
// its Z moves, to the pendant's own SD card (PendantSD.h), as
// /pendant/noz/<file name>. Opened by Yes on "Strip Z code from file?"
// (G-Code > Strip 'Z' Code, FileSelectScene.cpp).
//
// The file is read with $File/ShowSome in chunks (FluidNC answers only when
// Idle), each line is changed by strip_z_line() and appended to the copy.
// Comments, the torch commands and everything else are kept as they are.
//
// The stripped lines are also scanned as a loaded file is (RunCode.h, with
// the copy's path), so the Simulate screen can stream them from the card.
// When done: orange Simulate (a dry run, torch off) and green Run (a real
// run, torch on, streamed from the pendant: FluidNC cannot run a file on
// the pendant's card). Both return here.

#include "Scene.h"
#include "FileParser.h"  // request_file_preview()
#include "PendantSD.h"
#include "RunCode.h"     // the scan of the stripped lines (for Simulate / Run)
#include "DryRun.h"      // dryrun_set_live()
#include <SD.h>
#include <string>
#include <vector>
#include <cctype>
#include <cmath>
#include <cstring>

extern Scene simulateScene;

// The line without its Z words. false: the line is left out:
//   a probe (G38.x): there is no Z to probe with
//   a line that had Z and no other axis word, with a G word that needs one
//   (G92, G10, G28, G30, G53): refused, or (G28 / G30) a move home of
//   every axis, without its Z
// (Its F word, if it has one, is kept on a line of its own: the feed
// applies to the lines after it.) A line left with no code (it was only a
// Z move) is left out too.
// z_words counts the Z words removed.
bool strip_z_line(const std::string& raw, std::string& out, int& z_words) {
    out.clear();
    bool   had_z = false, axis = false, needs_axis = false, code = false;
    std::string feed;  // its F word
    int    depth   = 0;      // inside ( ... )
    bool   comment = false;  // after ';': the rest is a comment
    size_t n       = raw.size();
    size_t i       = 0;
    while (i < n) {
        char c = raw[i];
        if (comment || depth) {
            if (depth && c == ')') {
                --depth;
            }
            out += c;
            ++i;
            continue;
        }
        if (c == ';') {
            comment = true;
            out += c;
            ++i;
            continue;
        }
        if (c == '(') {
            ++depth;
            out += c;
            ++i;
            continue;
        }
        if (!isalpha((unsigned char)c)) {
            out += c;
            ++i;
            continue;
        }
        // A word: the letter, any spaces, its number
        char   letter = (char)toupper((unsigned char)c);
        size_t j      = i + 1;
        while (j < n && raw[j] == ' ') {
            ++j;
        }
        size_t num = j;
        while (j < n && (isdigit((unsigned char)raw[j]) || raw[j] == '.' || raw[j] == '-' || raw[j] == '+')) {
            ++j;
        }
        if (j == num) {
            out += c;  // a letter with no number: kept as it is
            ++i;
            continue;
        }
        if (letter == 'Z') {
            had_z = true;
            ++z_words;
            while (!out.empty() && out.back() == ' ') {
                out.pop_back();  // and the spaces before it
            }
            i = j;
            continue;
        }
        if (letter == 'G') {
            const char* e;
            int g = (int)lroundf(gcode_num(raw.c_str() + num, &e) * 10);  // G38.2 -> 382 (not strtof(): "G0X1" is hex)
            if (g >= 380 && g < 390) {
                return false;
            }
            if (g == 920 || g == 100 || g == 280 || g == 300 || g == 530) {
                needs_axis = true;
            }
        }
        if (strchr("XYABCIJKR", letter)) {
            axis = true;
        }
        if (letter == 'F') {
            feed.assign(raw, i, j - i);
        }
        code = true;
        out.append(raw, i, j - i);
        i = j;
    }
    // Tidy the spaces a removed word left at either end
    while (!out.empty() && out.back() == ' ') {
        out.pop_back();
    }
    if (had_z && !raw.empty() && raw[0] != ' ') {
        while (!out.empty() && out[0] == ' ') {
            out.erase(0, 1);
        }
    }
    if (had_z && !axis && (needs_axis || !code)) {
        if (needs_axis && !feed.empty()) {
            out = feed;  // the feed is kept
            return true;
        }
        return false;
    }
    return true;
}

class StripScene : public Scene {
    enum class Phase { Reading, Done, Stopped };

    static constexpr int      CHUNK        = 75;  // lines per $File/ShowSome
    static constexpr uint32_t REPLY_MS     = 5000;
    static constexpr int      RETRIES      = 3;
    static constexpr const char* OUT_DIR   = PSD_DIR "/noz";

    Phase       _phase = Phase::Done;
    std::string _path;     // on FluidNC's card
    std::string _name;     // its file name
    std::string _out;      // the copy, on the pendant's card
    std::string _message;
    int         _next      = 0;  // next raw line to ask for
    uint32_t    _bytes     = 0;  // file bytes read (lines + 1 per line end), for the bar
    uint32_t    _size      = 0;  // the file's size (from the Files list), 0 if not known
    int         _z_words   = 0;
    int         _dropped   = 0;
    uint32_t    _req_ms    = 0;
    int         _retries   = 0;
    uint32_t    _drawn_ms  = 0;

    void stop(const char* why) {
        _phase   = Phase::Stopped;
        _message = why;
        if (!_out.empty() && psd_ready()) {
            SD.remove(_out.c_str());  // no half-written copy left
        }
        runcode_clear();  // the scan goes too, and the card's memory
        reDisplay();
    }

    // Done, and the stripped copy can be streamed (Simulate / Run)
    bool can_stream() { return _phase == Phase::Done && state == Idle && runcode_copy_size(_out) > 0; }

    void request() {
        _req_ms = millis();
        request_file_preview(_path.c_str(), _next, CHUNK);
    }

public:
    StripScene() : Scene("Strip Z Code", 4) {}

    void onEntry(void* arg) override {
        if (!arg) {
            return;  // back here from somewhere else: nothing new
        }
        _path    = (const char*)arg;
        size_t s = _path.rfind('/');
        _name    = s == std::string::npos ? _path : _path.substr(s + 1);
        _out.clear();
        _message.clear();
        _next = _z_words = _dropped = _retries = 0;
        _bytes = 0;
        _size  = fileInfo.fileSize > 0 ? (uint32_t)fileInfo.fileSize : 0;  // the file chosen on Files
        _phase = Phase::Reading;
        if (state != Idle) {
            stop("FluidNC must be Idle to read the file");
            return;
        }
        // A scan of the stripped lines, kept on the card for Simulate / Run.
        // (It replaces the scan of a file loaded earlier, read again when
        // that file is loaded.) It mounts the card.
        _out = std::string(OUT_DIR) + "/" + _name;
        runcode_begin(_out, 0);
        if (!runcode_on_sd()) {
            _out.clear();
            stop("No SD card in the pendant");
            return;
        }
        SD.mkdir(OUT_DIR);
        File f  = SD.open(_out.c_str(), FILE_WRITE);  // empty it
        bool ok = (bool)f;
        f.close();
        if (!ok) {
            _out.clear();
            psd_failed();
            stop("Could not write to the SD card");
            return;
        }
        request();
        reDisplay();
    }

    void onFileLines(int firstline, const std::vector<std::string>& lines) override {
        if (_phase != Phase::Reading || firstline != _next) {
            return;
        }
        std::string buf, line;
        for (auto const& raw : lines) {
            _bytes += raw.size() + 1;
            if (strip_z_line(raw, line, _z_words)) {
                buf += line;
                buf += '\n';
                runcode_add_line(line);
            } else {
                ++_dropped;
            }
        }
        File f  = SD.open(_out.c_str(), FILE_APPEND);
        bool ok = f && f.write((const uint8_t*)buf.data(), buf.size()) == buf.size();
        f.close();
        if (!ok) {
            psd_failed();
            stop("Could not write to the SD card");
            return;
        }
        _next += lines.size();
        _retries = 0;
        if ((int)lines.size() < CHUNK) {
            runcode_finish();
            _phase = Phase::Done;
            if (!runcode_on_sd()) {
                _message = "The copy is saved, but cannot be run";  // the card failed in the scan
            }
            reDisplay();
            return;
        }
        request();
        if (millis() - _drawn_ms > 250) {
            reDisplay();  // progress
        }
    }

    void onError(const char* errstr) override {
        if (_phase == Phase::Reading) {
            stop("Could not read the file");
        }
    }

    void onPoll() override {
        if (_phase == Phase::Reading && millis() - _req_ms > REPLY_MS) {
            if (++_retries > RETRIES) {
                stop("No reply reading the file");
            } else {
                request();  // ask again
            }
        }
    }

    // Purple (left): Cancel while reading (the half-written copy is
    // removed), Back after; both back to the file list. The scan is given
    // back (the card's memory with it); the copy stays on the card.
    void onPurpleButtonPress() override {
        if (_phase == Phase::Reading) {
            stop("Cancelled");
        }
        runcode_clear();
        pop_scene();
    }

    // Centre (orange): Simulate the stripped copy, a dry run
    void onDialButtonPress() override {
        if (can_stream()) {
            ackBeep();
            dryrun_set_live(false);
            push_scene(&simulateScene, (void*)_out.c_str());
        }
    }

    // Right (green): Run the stripped copy for real, torch on, streamed
    // from the pendant (the Simulate screen, titled Run)
    void onGreenButtonPress() override {
        if (can_stream()) {
            ackBeep();
            dryrun_set_live(true);
            push_scene(&simulateScene, (void*)_out.c_str());
        }
    }

    ButtonLook buttonLook(int i) override {
        if (i == 0) {
            return ButtonLook::Normal;
        }
        return can_stream() ? ButtonLook::Normal : ButtonLook::Blanked;
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }

    static const int NAME_Y = 96, BAR_Y = 118, INFO_Y = 152;  // as the Preview

    int percent() {
        if (_size == 0) {
            return 0;
        }
        uint32_t p = (uint32_t)((uint64_t)_bytes * 100 / _size);
        return p > 100 ? 100 : (int)p;  // line ends may be CRLF: the count is approximate
    }

    void reDisplay() override {
        background();
        drawMenuTitle(current_scene->name());
        drawStatus();
        auto_text(_name, 120, NAME_Y, 224, WHITE, SMALL, middle_center);
        char buf[48];
        switch (_phase) {
            case Phase::Reading:
                // The loading bar, as on the Preview
                drawProgressBar(BAR_Y, percent());
                snprintf(buf, sizeof(buf), "Loading: %d lines", _next);
                centered_text(buf, INFO_Y, LIGHTGREY, TINY);
                break;
            case Phase::Done:
                drawProgressBar(BAR_Y, 100);
                snprintf(buf, sizeof(buf), "Loaded: %d lines", _next);
                centered_text(buf, INFO_Y, LIGHTGREY, TINY);
                if (!_message.empty()) {
                    centered_text(_message.c_str(), INFO_Y + 30, RED, TINY);
                }
                break;
            case Phase::Stopped:
                centered_text(_message.c_str(), 140, RED, TINY);
                break;
        }
        // Simulate and Run always labelled; greyed until the copy can be run
        bool go = can_stream();
        drawButtonLegends(_phase == Phase::Reading ? "Cancel" : "Back", "Run", "Simulate", go ? ORANGE : DARKGREY, go ? GREEN : DARKGREY);
        drawError();
        refreshDisplay();
        _drawn_ms = millis();
    }
};

StripScene stripScene;
