// Copyright (c) 2023 - Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "FileParser.h"

#include "Scene.h"  // request_redisplay()
#include "Menu.h"
#include "GrblParserC.h"  // send_line()
#include "HomingScene.h"  // set_axis_homed()

#include <JsonStreamingParser.h>
#include <JsonListener.h>

fileinfo              fileInfo;
std::vector<fileinfo> fileVector;

JsonStreamingParser parser;

// This is necessary because of an annoying "feature" of JsonStreamingParser.
// After it issues an endDocument, it sets its internal state to STATE_DONE,
// in which it ignores everything.  You cannot reset the parser in the endDocument
// handler because it sets that state afterwards.  So we have to record the fact
// that an endDocument has happened and do the reset later, when new data comes in.
bool parser_needs_reset = true;

static bool fileinfoCompare(const fileinfo& f1, const fileinfo& f2) {
    // sort into filename order, with files first and folders second (same as on webUI)
    if (!f1.isDir() && f2.isDir()) {
        return true;
    }
    if (f1.isDir() && !f2.isDir()) {
        return false;
    }
    if (f1.fileName.compare(f2.fileName) < 0) {
        return true;
    }
    return false;
}

int fileFirstLine = 0;

std::vector<std::string> fileLines;

extern JsonListener* pInitialListener;

class FilesListListener : public JsonListener {
private:
    bool        haveNewFile;
    std::string current_key;

public:
    void whitespace(char c) override {}

    void startDocument() override {}
    void startArray() override {
        fileVector.clear();
        haveNewFile = false;
    }
    void startObject() override {}

    void key(const char* key) override {
        current_key = key;
        if (strcmp(key, "name") == 0) {
            haveNewFile = true;  // gets reset in endObject()
        }
    }

    void value(const char* value) override {
        if (current_key == "name") {
            fileInfo.fileName = value;
            return;
        }
        if (current_key == "size") {
            fileInfo.fileSize = atoi(value);
            //            fileInfo.isDir    = fileInfo.fileSize < 0;
        }
    }

    void endArray() override {
        std::sort(fileVector.begin(), fileVector.end(), fileinfoCompare);
        current_scene->onFilesList();
        parser.setListener(pInitialListener);
    }

    void endObject() override {
        if (haveNewFile) {
            fileVector.push_back(fileInfo);
            haveNewFile = false;
        }
    }

    //#define DEBUG_FILE_LIST
    void endDocument() override {
#ifdef DEBUG_FILE_LIST
        int ix = 0;
        for (auto const& vi : fileVector) {
            dbg_printf("[%d] type: %s:\"%s\", size: %d\r\n", ix++, (vi.isDir()) ? "file" : "dir ", vi.fileName.c_str(), vi.fileSize);
        }
#endif
        init_listener();
    }
} filesListListener;

class FileLinesListener : public JsonListener {
private:
    bool _in_array;
    bool _key_is_error;
    bool _key_is_firstline = false;

public:
    void whitespace(char c) override {}

    void startDocument() override {}
    void startArray() override {
        fileLines.clear();
        _in_array = true;
    }
    void endArray() override {
        _in_array = false;
        // init_listener();
    }

    void startObject() override {}

    void key(const char* key) override {
        if (strcmp(key, "firstline") == 0) {
            _key_is_firstline = true;
            return;
        }
    }

    void value(const char* value) override {
        if (_in_array) {
            fileLines.push_back(value);
        }
        if (_key_is_firstline) {
            fileFirstLine = atoi(value);
        }
    }

    void endObject() override {
        parser.setListener(pInitialListener);
        current_scene->onFileLines(fileFirstLine, fileLines);
    }
    void endDocument() override {}
} fileLinesListener;

class InitialListener : public JsonListener {
private:
    // Some keys are handled immediately and some have to wait
    // for the value.  key_t records the latter type.
    typedef enum {
        NONE,
        ERROR,
    } key_t;

    key_t _key;

public:
    void whitespace(char c) override {}
    void startDocument() override { _key = NONE; }
    void value(const char* value) override {
        if (_key == ERROR) {
            current_scene->onError(value);
        }
        _key = NONE;
    }

    void endArray() override {}
    void endObject() override { parser_needs_reset = true; }
    void endDocument() override { parser_needs_reset = true; }
    void startArray() override {}
    void startObject() override {}

    void key(const char* key) override {
        // Keys whose value is handled by a different listener
        if (strcmp(key, "files") == 0) {
            parser.setListener(&filesListListener);
            return;
        }
        if (strcmp(key, "file_lines") == 0) {
            parser.setListener(&fileLinesListener);
            return;
        }

        // Keys where we must wait for the value
        if (strcmp(key, "error") == 0) {
            _key = ERROR;
            return;
        }
    }
} initialListener;

JsonListener* pInitialListener = &initialListener;

void init_listener() {
    parser.setListener(pInitialListener);
    parser_needs_reset = true;
}

void request_file_list(const char* dirname) {
    send_linef("$Files/ListGCode=%s", dirname);
    // parser.reset();
    parser_needs_reset = true;
}

void init_file_list() {
    init_listener();
    request_file_list("/sd");
    parser.reset();
}

void request_file_delete(const char* path) {
    send_linef("$SD/Delete=%s", path);
}

void request_file_preview(const char* name, int firstline, int nlines) {
    send_linef("$File/ShowSome=%d:%d,%s", firstline, firstline + nlines, name);
    // parser.reset();
}

// ── Streaming JSON receiver ───────────────────────────────────────────────────
// Large payloads can arrive split across ESP-NOW messages (each is ended with
// a line end, PeerLink.cpp), so GrblParserC delivers them as separate lines to
// handle_other(). Rather than accumulating the whole document into a std::string
// (which fragments the heap for big file lists), feed each chunk into the
// streaming JSON parser as it arrives and track outer-brace depth so we know
// when a document is complete and when the parser is safe to reset.

static int  s_json_depth  = 0;
static bool s_json_in_str = false;
static bool s_json_esc    = false;

bool json_in_progress() {
    return s_json_depth > 0;
}

void json_reset_depth() {
    s_json_depth       = 0;
    s_json_in_str      = false;
    s_json_esc         = false;
    parser_needs_reset = true;
}

// Feed a chunk into the parser one char at a time, counting outer-brace
// depth as we go. Tracks string state (incl. backslash escapes) across
// chunk boundaries so '{' and '}' inside JSON string values — for
// example a G-code string like "G92 Z{z}" — don't inflate the counter
// and prevent the document from ever returning to depth 0.
static void parser_feed_line(const char* line) {
    char c;
    while ((c = *line++) != '\0') {
        if (s_json_esc) {
            s_json_esc = false;
        } else if (s_json_in_str) {
            if (c == '\\') {
                s_json_esc = true;
            } else if (c == '"') {
                s_json_in_str = false;
            }
        } else {
            if (c == '"') {
                s_json_in_str = true;
            } else if (c == '{') {
                s_json_depth++;
            } else if (c == '}') {
                if (s_json_depth > 0) {
                    s_json_depth--;
                }
            }
        }
        parser.parse(c);
    }
}

extern "C" void handle_json(const char* line) {
#ifdef FNC_RX_TRACE
    // Print depth + the leading 60 chars of the chunk so we can SEE the
    // wire format. Truncated to avoid drowning the monitor on large
    // documents.
    size_t len = strlen(line);
    char   peek[61];
    size_t pn = len < 60 ? len : 60;
    memcpy(peek, line, pn);
    peek[pn] = '\0';
    dbg_printf("[json] len=%u d=%d | %s%s\n", (unsigned)len, s_json_depth,
               peek, len > 60 ? "..." : "");
#endif
    // Only reset the parser at a document boundary, never mid-stream — a reset
    // in the middle of a multi-chunk document loses the in-flight state and
    // the document comes back incomplete.
    if (parser_needs_reset && s_json_depth == 0) {
        parser_needs_reset = false;
        parser.setListener(pInitialListener);
        parser.reset();
    }
    parser_feed_line(line);
}

std::string wifi_mode;
std::string wifi_ssid;
std::string wifi_connected;
std::string wifi_ip;
// e.g. SSID=fooStatus=Connected:IP=192.168.0.67:MAC=40-F5-20-57-CE-64
void parse_wifi(char* arguments) {
    char* key = arguments;
    char* value;
    while (*key) {
        char* next;
        split(key, &next, ':');
        split(key, &value, '=');
        if (strcmp(key, "SSID") == 0) {
            wifi_ssid = value;
        } else if (strcmp(key, "Status") == 0) {
            wifi_connected = value;
        } else if (strcmp(key, "IP") == 0) {
            wifi_ip = value;
            // } else if (strcmp(key, "MAC") == 0) {
            //    mac = value;
        }
        key = next;
    }
}

// command is "Mode=STA" - or AP or No Wifi
//
// FluidNC re-emits [MSG:Mode=...] periodically as a heartbeat. Forcing a
// full reDisplay every time hammers the heap (every PNG decode allocates
// & frees, and the LGFX/pngle allocator fragments over time -> mDNS OOMs
// after a minute). We now only reDisplay when something the UI shows has
// actually changed.
void handle_radio_mode(char* command, char* arguments) {
    char* value;
    split(command, &value, '=');

    static std::string last_mode;
    static std::string last_ssid;
    static std::string last_connected;
    static std::string last_ip;

    wifi_mode = value;
    if (strcmp(value, "No Wifi") == 0) {
        if (last_mode != wifi_mode) {
            last_mode = wifi_mode;
            request_redisplay();
        }
        return;
    }

    parse_wifi(arguments);

    if (last_mode != wifi_mode || last_ssid != wifi_ssid || last_connected != wifi_connected || last_ip != wifi_ip) {
        last_mode      = wifi_mode;
        last_ssid      = wifi_ssid;
        last_connected = wifi_connected;
        last_ip        = wifi_ip;
        dbg_printf("Mode %s %s\n", command, arguments);
        request_redisplay();
    }
}

extern "C" void handle_msg(char* command, char* arguments) {
    if (strcmp(command, "Homed") == 0) {
        char c;
        while ((c = *arguments++) != '\0') {
            const char* letters = "XYZABCUVW";
            const char* pos     = strchr(letters, c);
            if (pos) {
                set_axis_homed(pos - letters);
            }
        }
    }
    if (strcmp(command, "RST") == 0) {
        dbg_println("FluidNC Reset");
        state = Disconnected;
        act_on_state_change();
    }
    if (strcmp(command, "Files changed") == 0) {
        schedule_action(init_file_list);
    }
    if (strcmp(command, "JSON") == 0) {
        handle_json(arguments);
    }
    if (strncmp(command, "Mode=", strlen("Mode=")) == 0) {
        handle_radio_mode(command, arguments);
    }
}
