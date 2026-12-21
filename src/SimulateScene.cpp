// Copyright (c) 2023 - Barton Dring
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

// Simulate: a dry run of a G-code file with the torch kept off. Opened by
// orange "Simulate" on a file's Preview (which passes the file), or by the
// play icon on the main menu (the last file passed is kept).
//
// The pendant streams the file to FluidNC itself, line by line, instead of
// running it from the SD card, and leaves out every M3 / M4 (torch on) and
// S word, so the file cannot fire the torch; motion and M5 are kept. With
// Z Axis off on Plasma Setup (no powered Z), Z is left out too: probe
// lines (G38.x) are dropped and Z words removed (see dry_line()).
// Comments, spaces, '$' lines (FluidNC commands) and '%' lines are left out
// too. FluidNC answers $File/ShowSome only when Idle or in Alarm, so the
// lines are read (50 at a time) before they are sent, as many as fit in RAM
// down to DRY_MIN_FREE; a file that does not fit is run in parts, with a
// stop (wait for Idle) while the next part is read.
//
// When the Preview has put the file's code on the pendant's SD card
// (RunCode.h, RUNCODE_COPY), the lines are read from the card instead: a
// few at a time, topped up as they are sent, so there is no wait before
// the start and no stop between parts, however long the file.
//
// Every line is sent with a line number (N1, N2, ...), counted over the
// whole dry run. FluidNC takes lines well ahead of the motion (its "ok"
// means queued, not done) and names the line it is running in its status
// reports (Ln:), asked for every STATUS_MS; the code display and the
// progress bar follow that line, not the last one sent. FluidNC reports
// Ln only with its use_line_numbers setting on: Run turns it on first
// ($/use_line_numbers=true, not saved to its config file). If it is
// refused, the display follows the lines sent.
//
// Live run (dryrun_set_live(), from Strip Z: a copy of a file on the
// pendant's SD card, which FluidNC cannot run itself): the same streaming,
// titled "Run", with the torch commands kept, the plasma settings sent
// first (plasma_config_for_run(), as before a Run from FluidNC's card) and
// Pause by the safety-door command (parking) as the physical yellow button.
// It starts at once when opened (from the Preview, or Strip Z's Simulate or
// Run): there is no Run button here.
//
// Buttons: centre the speed while it runs; yellow (right) Pause / Resume (feed hold /
// cycle start); purple Back, a red Stop while the dry run goes. Stop holds
// first and resets once the machine has stopped (Hold:0): a reset during
// motion would raise an alarm (Abort during cycle) and lose the position. The dry run also stops at once on
// Alarm (a reset during motion), on the red Reset button, on an error reply
// to a line, or on losing the connection.

#include "Scene.h"
#include "FileParser.h"  // request_file_preview(), fileInfo
#include "DryRun.h"
#include "FluidNCModel.h"  // myFro (FluidNC's feed override)
#include "RunCode.h"       // the file's copy on the pendant's SD card
#include "Toolpath.h"      // the toolpath shown while it runs
#include "Settings.h"      // z_home_enable (Z Axis)
#include "PlasmaSettings.h"  // plasma_config_for_run()
#include <deque>
#include <string>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <esp_system.h>

extern "C" void fnc_putchar(uint8_t ch);

// The file line with comments, spaces, M3 / M4 and S words removed, letters
// upper case; empty if nothing is left to send ('$' and '%' lines included).
// Without a powered Z (z_home_enable off): a probe line (G38.x) is dropped
// and Z words removed; a line that had Z and no other axis word keeps only
// its G0 / G1 and F words (the motion mode and feed for the lines after
// it), or is dropped: G92, G10 and others are refused with no axis word.
// live (a real run): M3, M4 and S are kept.
static std::string dry_line(const std::string& raw, bool live = false) {
    bool no_z = !z_home_enable;
    // Code part: comments removed, no spaces, upper case
    std::string code;
    int         depth = 0;
    for (char c : raw) {
        if (depth) {
            if (c == ')') {
                --depth;
            }
            continue;
        }
        if (c == ';') {
            break;
        }
        if (c == '(') {
            ++depth;
            continue;
        }
        if (isspace((unsigned char)c) || (unsigned char)c < ' ') {
            continue;
        }
        code += (char)toupper((unsigned char)c);
    }
    if (!code.empty() && code[0] == '/') {
        code.erase(0, 1);  // block delete: send the line
    }
    if (code.empty() || code[0] == '$' || code[0] == '%') {
        return "";
    }
    // Words: a letter and its number. Drop M3, M4 and S words.
    std::string out;
    std::string keep;          // the G0 / G1 and F words (for a Z-only line)
    bool        had_z  = false;
    bool        axis   = false;  // an axis word other than Z
    size_t      i = 0;
    while (i < code.size()) {
        size_t start = i++;
        while (i < code.size() && !isalpha((unsigned char)code[i])) {
            ++i;
        }
        char        letter = code[start];
        std::string word   = code.substr(start, i - start);
        if (letter == 'S' && !live) {
            continue;
        }
        if (no_z) {
            if (letter == 'Z') {
                had_z = true;
                continue;
            }
            if (letter == 'G' && strtof(word.c_str() + 1, nullptr) >= 38.0f && strtof(word.c_str() + 1, nullptr) < 39.0f) {
                return "";  // probing: no Z to probe with
            }
            if (strchr("XYABCIJK", letter)) {
                axis = true;
            }
            if (letter == 'F' || (letter == 'G' && (word == "G0" || word == "G00" || word == "G1" || word == "G01"))) {
                keep += word;
            }
        }
        if (letter == 'M') {
            float v = strtof(word.c_str() + 1, nullptr);
            if ((v == 3.0f || v == 4.0f) && !live) {
                continue;  // torch on: never sent in a dry run
            }
        }
        out += word;
    }
    if (had_z && !axis) {
        return keep;  // Z only: the motion mode and feed, or nothing
    }
    // A line of only a G or M word is fine; a line left as nothing is not sent
    return out;
}

class SimulateScene : public Scene {
public:
    static bool s_next_live;   // dryrun_set_live(): the next file opened runs live
    static bool s_next_start;  // dryrun_set_live(): ... and starts on entry

private:
    enum class Phase { Ready, Loading, Streaming, Draining, Finishing, Done, Stopped };

    static constexpr int      CHUNK         = 50;     // lines per $File/ShowSome
    static constexpr int      WINDOW        = 4;      // lines sent ahead of FluidNC's "ok"
    static constexpr size_t   MAX_BYTES     = 40000;  // lines held, at most
    static constexpr uint32_t DRY_MIN_FREE  = 28000;  // heap left free while reading
    static constexpr uint32_t READ_TIMEOUT  = 5000;   // no reply to a chunk
    static constexpr uint32_t ACK_LOST_MS   = 3000;   // Idle with lines un-acked this long: count them done
    static constexpr int      RX_BYTES      = 200;    // bytes sent ahead of "ok" (FluidNC's serial RX holds 256)
    static constexpr int      IDLE_REPORTS  = 2;      // fresh Idle status reports before a part counts as done
    static constexpr uint32_t DRAW_MS       = 150;    // redraw at most this often while sending

    // Reading from the card copy (see the top of the file)
    static constexpr size_t   CARD_HOLD     = 3000;   // bytes of lines held
    static constexpr int      CARD_LOW      = 24;     // top up when fewer lines than this are left to send
    static constexpr int      KEEP_BEHIND   = 8;      // sent lines kept (shown; more than WINDOW: an error names one)
    static constexpr int      RUN_BEHIND    = 4;      // lines kept before the running one (shown above it)
    static constexpr size_t   CARD_MAX      = 4000;   // bytes held in all: past this, lines not yet run are dropped too
    static constexpr uint32_t CARD_MIN_FREE = 18000;  // free heap below this: no more lines read (FluidNC queues far ahead)
    bool     _card      = false;  // this run reads the card copy
    bool     _tp_feed   = false;  // the toolpath is built here, from the lines read (no scan before)
    uint32_t _card_pos  = 0;      // next byte of the copy to read
    uint32_t _card_size = 0;      // bytes in the copy

    std::string _file;            // the file to dry-run, as for $SD/Run
    int         _file_size = 0;   // bytes (for the progress bar)
    Phase       _phase     = Phase::Ready;
    std::string _message;         // shown under the code

    // Lines held (part of the file): text, where each starts in _text, and
    // the file bytes up to the end of each (raw, for progress)
    std::deque<char>     _text;
    std::deque<uint32_t> _start;
    std::deque<uint32_t> _raw_end;

    int      _next_raw    = 0;      // next file line to read
    uint32_t _raw_bytes   = 0;      // file bytes up to _next_raw (lines + 1 per line end)
    bool     _eof         = false;  // the whole file has been read
    int      _sent        = 0;      // lines of the part held that have been sent
    int      _outstanding = 0;      // sent, not yet answered
    std::deque<uint8_t> _out_len;   // their lengths (with the line end), oldest first
    int      _out_bytes   = 0;      // their total
    uint32_t _last_ack    = 0;
    uint32_t _req_ms      = 0;
    int      _total_sent  = 0;      // over all parts
    uint32_t _sent_bytes  = 0;      // file bytes up to the last line sent (progress)
    int      _idle_seen   = 0;      // Idle status reports since the last line was answered
    std::string _bad_line;           // the line FluidNC rejected (shown after an error stop)
    bool     _await_ok    = false;  // a part is read: start sending once the read's "ok" is in
    uint32_t _last_draw   = 0;
    uint32_t _status_req  = 0;      // last status report asked for at the end of a part
    bool     _stopping    = false;  // Stop pressed: holding, reset once the machine has stopped
    uint32_t _stop_ms     = 0;
    int      _stop_reports = 0;     // status reports since Stop (the first may be from before the hold)
    static constexpr uint32_t STOP_TIMEOUT = 10000;  // not stopped by then: reset anyway
    static constexpr uint32_t STATUS_MS = 300;

    // The running line (see the top of the file)
    int  _n_base = 1;      // N number of held line 0
    int  _run_n  = 0;      // N of the running line, from the last report that named one
    bool _ln_seen = false; // FluidNC has named a running line this dry run
    int  _await_setting = 0;      // Run: answers still due to the settings sent first
    bool _live          = false;  // a real run, torch on (dryrun_set_live())

    // Held line shown as the current one: the running line once FluidNC
    // names one, otherwise the last one sent
    int shown_line() const {
        if (_ln_seen) {
            int i = _run_n - _n_base;
            return i < 0 ? 0 : i >= count() ? count() - 1 : i;
        }
        return _sent - 1;
    }

    // Speed: FluidNC's feed override, set with the hand wheel while the dry
    // run goes and shown in place of the centre button: 25% steps from 25%
    // to 200%; past either end the wheel does nothing. 200% is FluidNC's
    // ceiling (FeedOverride::Max; the figure is a byte, so never above 255).
    // FluidNC itself steps by 10% and 1%: a 25% step is 2 x 10% + 5 x 1%.
    static constexpr int      SPEED_STEP    = 25;
    static constexpr int      SPEED_MIN     = 25;
    static constexpr int      SPEED_MAX     = 200;
    static constexpr uint32_t SPEED_SYNC_MS = 1500;  // after a wheel change, trust our figure this long
    int      _speed         = 100;
    uint32_t _speed_changed = 0;

    static SimulateScene* _self;  // for drawCodeRows()'s line source

public:
    SimulateScene() : Scene("Simulate", 4) { _self = this; }

    bool active() const { return _phase == Phase::Loading || _phase == Phase::Streaming || _phase == Phase::Draining || _phase == Phase::Finishing; }
    bool streaming() const { return _phase == Phase::Streaming || _phase == Phase::Draining || _phase == Phase::Finishing; }

    int count() const { return (int)_start.size(); }

    static std::string line_text(int i) {
        auto& s = *_self;
        if (i < 0 || i >= s.count()) {
            return "";
        }
        uint32_t a = s._start[i];
        uint32_t b = (i + 1 < s.count()) ? s._start[i + 1] : (uint32_t)s._text.size();
        return std::string(s._text.begin() + a, s._text.begin() + b);
    }

    void clear_lines() {
        std::deque<char>().swap(_text);
        std::deque<uint32_t>().swap(_start);
        std::deque<uint32_t>().swap(_raw_end);
        _sent = 0;
    }

    void reset_window() {
        _outstanding = 0;
        _out_bytes   = 0;
        _out_len.clear();
        _idle_seen = 0;
    }

    void stop(const char* why, bool reset) {
        if (reset) {
            fnc_realtime(Reset);
        }
        clear_lines();
        reset_window();
        speed_reset();
        _stopping    = false;
        _await_ok    = false;
        _phase       = Phase::Stopped;
        _message     = why;
        request_redisplay();
    }

    // ── Reading ─────────────────────────────────────────────────────────────
    void request_chunk() {
        _req_ms = millis();
        request_file_preview(_file.c_str(), _next_raw, CHUNK);
    }

    void onFileLines(int firstline, const std::vector<std::string>& lines) override {
        if (_phase != Phase::Loading || _await_ok) {
            return;
        }
        bool full = false;
        for (auto const& raw : lines) {
            std::string d    = dry_line(raw, _live);
            size_t      used = _start.size() * 2 * sizeof(uint32_t) + _text.size();
            if (!d.empty() && (used + d.size() + 8 > MAX_BYTES || esp_get_free_heap_size() < DRY_MIN_FREE + 512)) {
                full = true;  // this line starts the next part
                break;
            }
            _raw_bytes += raw.size() + 1;
            ++_next_raw;
            if (_tp_feed) {
                toolpath_add(raw);
            }
            if (!d.empty()) {
                _start.push_back((uint32_t)_text.size());
                _text.insert(_text.end(), d.begin(), d.end());
                _raw_end.push_back(_raw_bytes);
            }
        }
        mem_mark("dry run reading");
        if (!full && (int)lines.size() < CHUNK) {
            _eof = true;
        }
        if (full || _eof) {
            if (count() == 0) {
                if (_eof) {
                    _phase   = Phase::Done;
                    speed_reset();
                    _message = _total_sent ? "" : "No G-code lines to run";
                    if (_total_sent) {
                        finished();  // the dry run ran to the end
                        return;
                    }
                } else {
                    stop("Not enough memory to read the file", false);
                }
                request_redisplay();
                return;
            }
            // Send nothing until FluidNC's "ok" ending this read is in:
            // counted as the answer to a dry-run line, it would let one
            // line too many go ahead (begin_streaming(), from ack() or
            // onPoll() after AWAIT_OK_MS)
            _await_ok = true;
            _req_ms   = millis();
            return;
        }
        request_chunk();
        if ((_next_raw / CHUNK) % 4 == 0) {
            reDisplay();  // reading progress
        }
    }

    // Card: drop lines sent a while ago, then read lines from the copy until
    // CARD_HOLD bytes are held or the copy ends. _raw_end holds positions in
    // the copy (progress is through the copy). false if the card failed.
    bool card_refill() {
        int drop = _sent - KEEP_BEHIND;
        if (_ln_seen && _text.size() < CARD_MAX) {
            int run = _run_n - _n_base;  // keep the running line and a few before it
            drop    = drop < run - RUN_BEHIND ? drop : run - RUN_BEHIND;
        }
        if (drop > 0) {
            uint32_t cut = _start[drop];
            _text.erase(_text.begin(), _text.begin() + cut);
            _start.erase(_start.begin(), _start.begin() + drop);
            _raw_end.erase(_raw_end.begin(), _raw_end.begin() + drop);
            for (auto& s : _start) {
                s -= cut;
            }
            _sent -= drop;
            _n_base += drop;
        }
        char buf[512];
        // CARD_HOLD bytes of lines not yet sent (the ones sent and not yet
        // run are kept too)
        auto ahead = [this]() { return _sent < count() ? _text.size() - _start[_sent] : (size_t)0; };
        while (!_eof && ahead() < CARD_HOLD && _text.size() < CARD_MAX + CARD_HOLD && esp_get_free_heap_size() >= CARD_MIN_FREE) {
            if (_card_pos >= _card_size) {
                _eof = true;
                break;
            }
            size_t n = _card_size - _card_pos < sizeof(buf) ? _card_size - _card_pos : sizeof(buf);
            if (!runcode_copy_read(_card_pos, buf, n)) {
                return false;
            }
            size_t from = 0;  // start of the next line in buf
            for (size_t k = 0; k < n; k++) {
                if (buf[k] != '\n') {
                    continue;
                }
                std::string d = dry_line(std::string(buf + from, k - from), _live);
                if (!d.empty()) {
                    _start.push_back((uint32_t)_text.size());
                    _text.insert(_text.end(), d.begin(), d.end());
                    _raw_end.push_back(_card_pos + k + 1);
                }
                ++_next_raw;
                from = k + 1;
            }
            // A line longer than buf (never in the copy) or one with no
            // line end is skipped
            _card_pos += from ? from : n;
        }
        return true;
    }

    // Card: the next lines held, and sending (again)
    void card_part() {
        if (!card_refill()) {
            stop("Could not read the SD card", false);
            return;
        }
        if (count() == 0 && _eof) {
            _phase = Phase::Done;
            speed_reset();
            if (_total_sent) {
                _message.clear();
                finished();  // the dry run ran to the end
                return;
            }
            _message = "No G-code lines to run";
            request_redisplay();
            return;
        }
        begin_streaming();
    }

    void onError(const char* errstr) override {
        if (_phase == Phase::Loading) {
            stop("Could not read the file", false);
        }
    }

    static constexpr uint32_t AWAIT_OK_MS = 1000;  // start sending anyway if the read's "ok" is not seen

    void begin_streaming() {
        _await_ok = false;
        _phase    = Phase::Streaming;
        _sent     = 0;
        _n_base   = _total_sent + 1;  // the held lines are numbered on from the last part
        reset_window();
        _last_ack = millis();
        _message.clear();
        reDisplay();
    }

    // ── Sending ─────────────────────────────────────────────────────────────
    // Send the next line if FluidNC has room for it: at most WINDOW lines
    // and RX_BYTES bytes un-answered (one line always goes when none are)
    bool send_next() {
        std::string s   = "N" + std::to_string(_n_base + _sent) + line_text(_sent);
        int         len = (int)s.size() + 1;
        if (_outstanding && (_outstanding >= WINDOW || _out_bytes + len > RX_BYTES)) {
            return false;
        }
        for (char c : s) {
            fnc_putchar((uint8_t)c);
        }
        fnc_putchar('\n');
        _sent_bytes = _raw_end[_sent];
        ++_sent;
        ++_total_sent;
        ++_outstanding;
        _out_bytes += len;
        _out_len.push_back((uint8_t)(len > 255 ? 255 : len));
        _idle_seen = 0;
        return true;
    }

    void ack(bool ok, int error) {
        if (_phase == Phase::Loading && _await_setting > 0) {
            if (--_await_setting == 0) {
                after_setting();  // refused or not, the run goes ahead
            }
            return;
        }
        if (_phase == Phase::Loading && _await_ok) {
            if (ok) {
                begin_streaming();  // the read is answered: the lines can go
            } else {
                stop(("Could not read the file: error:" + std::to_string(error)).c_str(), false);
            }
            return;
        }
        if (!streaming() || _outstanding == 0) {
            return;  // not an answer to a dry-run line
        }
        int answered = _sent - _outstanding;  // FluidNC answers lines in order: the oldest un-answered
        --_outstanding;
        if (!_out_len.empty()) {
            _out_bytes -= _out_len.front();
            _out_len.pop_front();
        }
        _idle_seen = 0;
        _last_ack  = millis();
        if (!ok) {
            // FluidNC rejected a line: stop sending (lines already queued
            // run out). Shown: the error number and the line, as sent.
            _bad_line = line_text(answered);
            stop(("Stopped: error:" + std::to_string(error)).c_str(), false);
        }
    }

    // The dry run ran to the end: back to the screen it was opened from (the
    // file's Preview, or the home menu from the play icon). (A stop, an error
    // or an alarm stays here, with its message.)
    void finished() {
        pop_scene();
    }

    void onPoll() override {
        if (!active()) {
            return;
        }
        if (state == Alarm || state == Disconnected) {
            stop(state == Alarm ? "Stopped: Alarm" : "Stopped: disconnected", false);
            return;
        }
        uint32_t now = millis();
        if (_phase == Phase::Loading) {
            if (_await_setting) {
                if (now - _req_ms > AWAIT_OK_MS) {
                    after_setting();
                }
                return;
            }
            if (_await_ok) {
                if (now - _req_ms > AWAIT_OK_MS) {
                    begin_streaming();
                }
                return;
            }
            if (now - _req_ms > READ_TIMEOUT) {
                stop("No reply reading the file", false);
            }
            return;
        }
        if (_stopping) {
            // Stop: nothing more is sent; reset once the hold has brought
            // the machine to a stop (or it had already finished)
            if (now - _status_req >= STATUS_MS) {
                _status_req = now;
                fnc_realtime(StatusReport);
            }
            bool stopped = _stop_reports >= 2 && ((state == Hold && hold_complete) || state == Idle);
            if (stopped || now - _stop_ms > STOP_TIMEOUT) {
                stop("Stopped", true);
            }
            return;
        }
        // Lines un-acked while FluidNC sits Idle: the answers were lost
        if (_outstanding && state == Idle && now - _last_ack > ACK_LOST_MS) {
            reset_window();
        }
        if (_card && _phase == Phase::Streaming && !_eof && count() - _sent < CARD_LOW && !card_refill()) {
            stop("Could not read the SD card", true);
            return;
        }
        bool redraw = false;
        while (_phase == Phase::Streaming && _sent < count() && send_next()) {
            redraw = true;
        }
        if (_phase == Phase::Streaming && _sent >= count()) {
            _phase = _eof ? Phase::Finishing : Phase::Draining;
        }
        // Part (or file) done once every line is answered and fresh status
        // reports show the machine stopped: a report from before the motion
        // started could still say Idle
        if ((_phase == Phase::Draining || _phase == Phase::Finishing) && _outstanding == 0 && _idle_seen >= IDLE_REPORTS) {
            if (_phase == Phase::Finishing) {
                clear_lines();
                _phase   = Phase::Done;
                speed_reset();
                _message.clear();
                finished();  // the dry run ran to the end
                return;
            } else {
                // Part done and the machine stopped: read the next part
                clear_lines();
                _phase = Phase::Loading;
                if (_card) {
                    card_part();  // (only if the lines could not be topped up)
                    return;
                }
                _message = "Reading the next part...";
                request_chunk();
            }
            reDisplay();
            return;
        }
        // Status reports while the dry run goes: the running line, and the
        // Idle ones that end the part come at once (FluidNC sends none of
        // its own while Idle, and the regular ones are 4 s apart)
        if (now - _status_req >= STATUS_MS) {  // (streaming: the running line too)
            _status_req = now;
            fnc_realtime(StatusReport);
        }
        if (redraw && now - _last_draw >= DRAW_MS) {
            reDisplay();
        }
    }

    // ── Buttons ─────────────────────────────────────────────────────────────
    void start() {
        clear_lines();
        _next_raw    = 0;
        _raw_bytes   = 0;
        _eof         = false;
        reset_window();
        _total_sent  = 0;
        _sent_bytes  = 0;
        _bad_line.clear();
        _await_ok    = false;
        _run_n       = 0;
        _ln_seen     = false;
        _n_base      = 1;
        speed_reset();  // start at 100%
        _phase       = Phase::Loading;
        _card_size   = runcode_copy_size(_file);
        _card        = _card_size > 0;
        _card_pos    = 0;
        // The toolpath: from the scan before Run (made with the card copy),
        // otherwise built here as the file is read, a part at a time
        _tp_feed     = !(runcode_ready() && toolpath_matches(_file));
        if (_tp_feed) {
            toolpath_begin(_file);
        }
        _message     = "Reading file...";
        // FluidNC names the running line only with line numbers on; its
        // answer is not one to a dry-run line (ack()). A live run sends the
        // plasma settings first (parking, torch delay), answered the same way.
        _await_setting = _live ? plasma_config_for_run() : 0;
        send_line("$/use_line_numbers=true");
        _await_setting += 1;
        _req_ms        = millis();
    }
    // The setting is answered (or not, after AWAIT_OK_MS): the first lines
    void after_setting() {
        _await_setting = 0;
        if (_card) {
            card_part();
            return;
        }
        request_chunk();
    }

    // Purple: Back; while the dry run goes it is a red Stop (a Reset
    // once lines are being sent: it halts the motion at once)
    void onPurpleButtonPress() override {
        if (_stopping) {
            return;  // already stopping
        }
        if (active()) {
            ackBeep();
            if (!streaming()) {
                stop("Stopped", false);  // reading between parts: the machine is stopped
                return;
            }
            // Hold first: the reset follows once the machine has stopped
            // (onPoll()), so it keeps its position and raises no alarm
            fnc_realtime(FeedHold);
            fnc_realtime(StatusReport);
            _stopping     = true;
            _stop_reports = 0;
            _stop_ms      = millis();
            _status_req = millis();
            _message    = "Stopping...";
            request_redisplay();
            return;
        }
        pop_scene();
    }

    // Centre (green): Run
    // Centre: no Run (the dry run starts when the screen opens); the speed
    // is shown in its place while it runs
    void onDialButtonPress() override {}

    // Right (yellow): Pause / Resume
    void onGreenButtonPress() override {
        if (!streaming() || _stopping) {
            return;
        }
        if (job_paused()) {
            fnc_realtime(CycleStart);
        } else if (state == Cycle) {
            // A live run parks (Z up, torch off) as the physical yellow button
            fnc_realtime(_live ? SafetyDoorEvent : FeedHold);
        } else {
            return;
        }
        fnc_realtime(StatusReport);
        ackBeep();
    }

    // Back to 100%, so a later Plasma run is not left at a dry run's speed
    void speed_reset() {
        fnc_realtime(FeedOvrReset);
        _speed         = 100;
        _speed_changed = millis();
    }

    // The hand wheel sets the speed while the dry run goes
    void onEncoder(int delta) override {
        if (!active()) {
            return;
        }
        int target = _speed + delta * SPEED_STEP;
        target     = target < SPEED_MIN ? SPEED_MIN : target > SPEED_MAX ? SPEED_MAX : target;
        if (target == _speed) {
            return;  // at the end of the range: no effect
        }
        int change = target - _speed;
        int sign   = change < 0 ? -1 : 1;
        int coarse = (change * sign) / 10;
        int fine   = (change * sign) % 10;
        for (int i = 0; i < coarse; ++i) {
            fnc_realtime(sign > 0 ? FeedOvrCoarsePlus : FeedOvrCoarseMinus);
        }
        for (int i = 0; i < fine; ++i) {
            fnc_realtime(sign > 0 ? FeedOvrFinePlus : FeedOvrFineMinus);
        }
        _speed         = target;
        _speed_changed = millis();
        update_button_states();  // the figure in place of the centre button
        request_redisplay();
    }

    // Shown in place of the centre button while it is Hidden
    std::string buttonValue(int i) override {
        return i == 1 ? std::to_string(_speed) + "%" : "";
    }

    ButtonLook buttonLook(int i) override {
        if (i == 1) {
            return active() ? ButtonLook::Hidden : ButtonLook::Blanked;  // speed in its place; no Run
        }
        if (i == 2) {
            return ButtonLook::Yellow;
        }
        if (i == 0 && active()) {
            return ButtonLook::Red;  // Stop
        }
        return ButtonLook::Normal;
    }

    void onEntry(void* arg) override {
        if (arg && !active()) {
            _live      = s_next_live;  // set just before (Strip Z's Run)
            s_next_live = false;
            s_next_start = false;  // (always starts now)
            _file      = (const char*)arg;  // from the Preview
            _file_size = fileInfo.fileSize > 0 ? fileInfo.fileSize : 0;
            _phase     = Phase::Ready;
            _message.clear();
            if (_file.empty()) {
                return;
            }
            if (state == Idle) {
                start();  // at once: no Run press
            } else {
                _phase   = Phase::Stopped;
                _message = "FluidNC must be Idle";
            }
        }
    }

    void onExit() override {
        if (active()) {
            stop("Stopped", false);  // left the screen: send nothing more
        }
        if (_tp_feed) {
            toolpath_clear();  // built here: its memory back
            _tp_feed = false;
        }
    }

    void onStateChange(state_t old_state) override { request_redisplay(); }
    // Status reports arrive here: count fresh Idle ones while the last lines
    // of a part run out (see onPoll())
    void onDROChange() override {
        if (_stopping) {
            ++_stop_reports;
        }
        if (streaming() && myLineNum > 0) {
            _run_n   = myLineNum;
            _ln_seen = true;
        }
        // FluidNC's own figure, once the wheel has been still a while
        if (active() && myFro != _speed && millis() - _speed_changed > SPEED_SYNC_MS) {
            _speed = myFro;
        }
        if ((_phase == Phase::Draining || _phase == Phase::Finishing) && _outstanding == 0) {
            _idle_seen = state == Idle ? _idle_seen + 1 : 0;
        }
        request_redisplay();  // merged with other redraws (~30 ms)
    }

    // ── Display ─────────────────────────────────────────────────────────────
    static const int BAR_Y  = 66;   // just below the status bar
    static const int CODE_Y = 90;   // top of the first code row
    static const int PATH_X = 8, PATH_Y = 86, PATH_W = 224, PATH_H = 118;  // toolpath box
    static const int MSG_Y  = 211;  // message line, above the legends

    int percent() {
        if (_phase == Phase::Done) {
            return 100;
        }
        uint32_t total = _card ? _card_size : (uint32_t)_file_size;  // _sent_bytes counts through the copy, or the file
        if (!active() || (int)total <= 0) {
            return 0;
        }
        int      at    = shown_line();
        uint32_t bytes = (_ln_seen && at >= 0 && at < count()) ? _raw_end[at] : _sent_bytes;
        uint32_t p     = (uint32_t)((uint64_t)bytes * 100 / total);
        return p > 100 ? 100 : (int)p;  // line ends may be CRLF: the count is approximate
    }

    void reDisplay() override {
        background();
        drawMenuTitle(_live ? "Run" : current_scene->name());
        hold_labels = true;  // Hold:0 "Paused", Hold:1 "Stopped"
        drawStatus();
        hold_labels = false;
        drawProgressBar(BAR_Y, percent());

        int mid = CODE_Y + 55;
        if (streaming() && toolpath_matches(_file) && toolpath_any()) {
            // The toolpath, with the torch as a green dot (as Framing)
            drawToolpath(PATH_X, PATH_Y, PATH_W, PATH_H, YELLOW, true);
        } else if (streaming() && count()) {
            drawCodeRows(CODE_Y, shown_line(), count(), line_text, (_eof || _card) ? nullptr : "(next part follows)");
        } else if (_phase == Phase::Loading) {
            centered_text(_message.c_str(), mid - 10, WHITE, SMALL);
            centered_text((std::to_string(_next_raw) + " lines").c_str(), mid + 14, LIGHTGREY, TINY);
        } else if (_phase == Phase::Stopped && !_bad_line.empty()) {
            centered_text("FluidNC rejected the line:", mid - 12, LIGHTGREY, TINY);
            extern const GFXfont* font[];
            canvas.setFont(font[TINY]);
            auto_text(_bad_line, 120, mid + 12, 224, WHITE, TINY, middle_center);
        } else if (_file.empty()) {
            centered_text("No file chosen", mid - 10, DARKGREY, TINY);
            centered_text("Files > Load > Simulate", mid + 12, DARKGREY, TINY);
        } else {
            size_t      slash = _file.rfind('/');
            std::string base  = slash == std::string::npos ? _file : _file.substr(slash + 1);
            extern const GFXfont* font[];
            canvas.setFont(font[SMALL]);
            auto_text(base, 120, mid, 220, WHITE, SMALL, middle_center);
        }
        if (!_message.empty() && _phase != Phase::Loading) {
            centered_text(_message.c_str(), MSG_Y, _phase == Phase::Stopped ? RED : LIGHTGREY, TINY);
        }

        const char* back  = active() ? "Abort" : "Back";
        const char* run   = active() ? "Speed" : "";
        const char* pause = (streaming() && !_stopping) ? (job_paused() ? "Resume" : "Pause") : "";
        drawButtonLegends(back, pause, run, active() ? WHITE : GREEN, YELLOW, active() ? RED : PURPLE);
        drawError();
        refreshDisplay();
        update_button_states();  // Back <-> red Stop, Run <-> speed, as the dry run starts / ends
        _last_draw = millis();
    }
};

SimulateScene* SimulateScene::_self = nullptr;
bool           SimulateScene::s_next_live = false;
bool           SimulateScene::s_next_start = false;

void dryrun_set_live(bool live) {
    SimulateScene::s_next_live  = live;
    SimulateScene::s_next_start = true;  // Strip Z: start on entry
}

SimulateScene simulateScene;

void dryrun_ack(bool ok, int error) {
    simulateScene.ack(ok, error);
}
bool dryrun_active() {
    return simulateScene.active();
}
void dryrun_abort() {
    if (simulateScene.active()) {
        simulateScene.stop("Stopped: Reset", false);  // the Reset itself was just sent
    }
}
