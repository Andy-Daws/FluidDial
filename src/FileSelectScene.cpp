// Copyright (c) 2023 - Barton Dring
// Copyright (c) 2024 - Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "Scene.h"
#include "FileParser.h"
#include "polar.h"
#include <cstring>

// #define SMOOTH_SCROLL
#define WRAP_FILE_LIST

extern Scene filePreviewScene;
extern Scene confirmScene;
extern Scene stripScene;
extern Scene framingScene;

// The file to strip, for open_strip() (run after this screen's onEntry())
static std::string pending_strip_path;
static void        open_strip() { push_scene(&stripScene, (void*)pending_strip_path.c_str()); }


class FileSelectScene;
static FileSelectScene* pending_file_select_scene = nullptr;
static void request_current_file_list();

// Three file lists share this class:
//   fileSelectScene  Files (main menu): Load opens the Preview, Delete
//   stripFileScene   Strip Z Code (G-Code screen): Open asks "Strip Z code
//                    from file?" (Yes / No); no Delete
//   framingFileScene Framing (main menu): Open reads the file on the Framing
//                    screen (FramingScene.cpp); Back there comes back here
//                    to try another part; no Delete
class FileSelectScene : public Scene {
private:
    bool _strip;  // the Strip Z Code list
    bool _frame;  // the Framing list

    // Set while ConfirmScene asks about stripping, as for Delete below
    bool        _confirming_strip = false;
    std::string _strip_path;  // the file to strip
    int              _selected_file = 0;
    std::vector<int> prevSelect;
    std::string      dirName         = "/sd";
    int              dirLevel        = 0;
    bool             _selecting_file = false;

    // Set while ConfirmScene asks about Delete, so its reply is handled in
    // onEntry() when it pops back here
    bool        _confirming_delete = false;
    std::string _delete_path;  // the file to delete
    std::string _confirm_msg;  // kept alive while ConfirmScene shows it

    const char* format_size(size_t size) {
        const int   buflen = 30;
        static char buffer[buflen];
        if (size >= 1000000) {
            int mb      = size / 1000000;
            int residue = size % 1000000;
            snprintf(buffer, buflen, "%d.%03d MB", mb, residue / 1000);
        } else if (size > 1000) {
            int kb      = size / 1000;
            int residue = size % 1000;
            snprintf(buffer, buflen, "%d.%03d KB", kb, residue);
        } else {
            snprintf(buffer, buflen, "%d bytes", size);
        }
        return buffer;
    }

public:
    FileSelectScene(const char* name = "Files", bool strip = false, bool frame = false) :
        Scene(name, 4), _strip(strip), _frame(frame) {}

    void onEntry(void* arg) {
        // a first time only thing, because files are already loaded
        if (prevSelect.size() == 0) {
            prevSelect.push_back(0);
        }
        if (_confirming_strip) {
            _confirming_strip = false;
            if (arg && strcmp((const char*)arg, "Confirmed") == 0) {
                strip_z(_strip_path);
            }
        }
        if (_confirming_delete) {
            _confirming_delete = false;
            if (arg && strcmp((const char*)arg, "Confirmed") == 0) {
                // Delete on FluidNC's SD card, then read the list again
                // (below: the empty list is requested after the delete)
                request_file_delete(_delete_path.c_str());
                fileVector.clear();
            }
        }
        // Read the list again on every entry (files copied to the SD card
        // since show up), except when back from this screen's own Preview
        // or Delete question with the list unchanged: the highlight then
        // stays where it was. The list on screen is kept until the new one
        // arrives (onFilesList()).
        Scene* from     = previous_scene();
        bool   own_page = from == &filePreviewScene || from == &confirmScene || from == &framingScene;
        if (fileVector.empty() || !own_page) {
            prevSelect.back()         = _selected_file;  // stay near it in the new list
            pending_file_select_scene = this;
            schedule_action(request_current_file_list);
        }
    }

    // Button layout: purple (left) = Up.. inside a folder, else Back;
    // orange (centre) = Delete (files only, asks first);
    // green = Load / Down.. (unchanged).
    // Before: purple was Back, orange Refresh (top level) or Up.., and
    // Delete was on the Preview.
    // Yes on "Strip Z code from file?": the Strip Z screen writes a copy
    // without its Z moves to the pendant's card (StripScene.cpp). Opened
    // once this screen has finished coming back from the question.
    void strip_z(const std::string& path) {
        pending_strip_path = path;
        schedule_action(open_strip);
    }

    // Strip Z Code list: the centre is an orange "Next", stepping to the next
    // file (wrapping round, as the hand wheel); there is no Delete there
    bool next_shown() { return (_strip || _frame) && fileVector.size() > 1; }
    ButtonLook buttonLook(int i) override {
        if ((_strip || _frame) && i == 1) {
            return next_shown() ? ButtonLook::Normal : ButtonLook::Blanked;
        }
        return ButtonLook::Normal;
    }

    void onDialButtonPress() {
        if (_strip || _frame) {
            if (next_shown()) {
                scroll(1);
            }
            return;
        }
        if (state != Idle || fileVector.empty() || fileVector[_selected_file].isDir()) {
            return;
        }
        const std::string& name = fileVector[_selected_file].fileName;
        _delete_path            = dirName + "/" + name;
        _confirm_msg            = "Delete file?\n" + name;
        _confirming_delete      = true;
        prevSelect.back()       = _selected_file;  // stay near it when the list comes back
        ackBeep();
        push_scene(&confirmScene, (void*)_confirm_msg.c_str());
    }

    void onGreenButtonPress() {
        if (state != Idle) {
            return;
        }
        if (fileVector.size()) {
            fileInfo                                 = fileVector[_selected_file];
            prevSelect[(int)(prevSelect.size() - 1)] = _selected_file;
            if (fileInfo.isDir()) {
                prevSelect.push_back(0);
                dirName += "/";
                dirName += fileInfo.fileName;
                ++dirLevel;
                request_file_list(dirName.c_str());
            } else if (_frame) {
                // Open: the Framing screen reads it (Back there returns here)
                std::string path = dirName + "/" + fileInfo.fileName;
                push_scene(&framingScene, (void*)path.c_str());
            } else if (_strip) {
                // Open: ask before stripping (the answer comes back in onEntry())
                _strip_path       = dirName + "/" + fileInfo.fileName;
                _confirm_msg      = "Strip Z code from file?\n" + fileInfo.fileName;
                _confirming_strip = true;
                push_scene(&confirmScene, (void*)_confirm_msg.c_str());
            } else {
                std::string path(dirName);
                path += "/";
                path += fileInfo.fileName;
                push_scene(&filePreviewScene, (void*)path.c_str());
            }
        }
        ackBeep();
    }

    // Inside a folder: up one level. At the top level: back to the menu.
    void onPurpleButtonPress() {
        if (dirLevel == 0) {
            pop_scene();
            return;
        }
        if (state != Idle) {
            return;
        }
        prevSelect.pop_back();
        auto pos = dirName.rfind('/');
        dirName  = dirName.substr(0, pos);
        --dirLevel;
        request_file_list(dirName.c_str());
        ackBeep();
    }

    void onTouchPress() { _selecting_file = true; }
    void onTouchRelease() {
        if (_selecting_file) {
            _selecting_file = false;
            onGreenButtonPress();
        }
    }
    void onFilesList() override {
        _selected_file = prevSelect.back();
        // The list may have shrunk (a file deleted)
        if (_selected_file >= (int)fileVector.size()) {
            _selected_file = fileVector.empty() ? 0 : (int)fileVector.size() - 1;
        }
        prevSelect.back() = _selected_file;
        reDisplay();
    }

    void onEncoder(int delta) override { scroll(delta); }

    void onMessage(char* command, char* arguments) override {
        dbg_printf("FileSelectScene::onMessage(\"%s\", \"%s\")\r\n", command, arguments);
        // now just need to know what to do with messages
    }

    void buttonLegends() {
        const char* grnLabel    = "";
        const char* dialLabel   = "";
        const char* purpleLabel = dirLevel ? "" : "Back";

        if (state == Idle) {
            if (dirLevel) {
                purpleLabel = "Up..";
            }
            if (fileVector.size()) {
                bool dir  = fileVector[_selected_file].isDir();
                grnLabel  = dir ? "Down.." : (_strip || _frame) ? "Open" : "Load";
                dialLabel = (_strip || _frame) ? "" : dir ? "" : "Delete";
            }
        }
        if (next_shown()) {
            dialLabel = "Next";  // in any state: it only moves the highlight
        }

        drawButtonLegends(purpleLabel, grnLabel, dialLabel);
    }

    // The number of filenames that can be displayed at once.
    // It should be odd.
    static const int N_DISPLAYED_FILENAMES = 3;

    // Height of the highlight box for the selected file.
    // This must be large enough for the big filename
    // font size plus the two info font sizes.
    static const int big_height = 80;

    // Y position of file type info above the big filename
    // This depends on the font sizes of the big filename and
    // the file type
    static const int type_offset = 26;

    // Y position of file size info below the big filename
    // This depends on the font sizes of the big filename and
    // the file size
    static const int size_offset = -26;

    // Separation between big filename + info and small filenames
    // This depends on big_height and the small filename font size
    int y_distance = 40;
    int y_inc      = 18;

    // Offsets the x position to account for the scroll indicator on the right
    static const int big_width = 225;  // display_short_size() - scroll_width * 2

    static const int x_offset = -7;  // - scroll_width

    struct layout {
        int _w;
    };
    // clang-format off
    // The widths change because the display is circular so you have less
    // space as the you go farther from the center.
    struct layout fnlayouts[N_DISPLAYED_FILENAMES] = {
        // _w,
        {  190 }, // file[0] fileName
        {  225 }, // file[1] fileName
        {  200 }  // file[2] fileName
    };
    // clang-format on


    void requestCurrentDirectory() {
        if (dirLevel == 0) {
            init_file_list();
        } else {
            request_file_list(dirName.c_str());
        }
    }

    void showFiles() {
        // canvas.createSprite(240, 240);
        // drawBackground(BLACK);
        background();
        drawMenuTitle(current_scene->name());
        std::string fName;

        int fdIter = _selected_file - 1;  // first file in display list

        for (int display_slot = 0; display_slot < N_DISPLAYED_FILENAMES; display_slot++, fdIter++) {
            auto fnlayout = fnlayouts[display_slot];

#ifdef WRAP_FILE_LIST
            if (fileVector.size() > 2) {
                if (fdIter < 0) {
                    // last file first in list
                    fdIter = fileVector.size() - 1;
                } else if (fdIter > fileVector.size() - 1) {
                    // first file last in list
                    fdIter = 0;
                }
            }
#endif
            if (fdIter < 0) {
                continue;
            }

            fName = "< no files >";
            if (fileVector.size()) {
                fName = fileVector[fdIter].fileName;
            }
            int middle_slot = (N_DISPLAYED_FILENAMES - 1) / 2;
            int offset      = middle_slot - display_slot;
            if (offset == 0) {
                int tcolor = BLACK;
                drawRect(Point(x_offset, 0), big_width, big_height, big_height * 45 / 100, LIGHTGREY);

                std::string fInfoT = "";  // file info top line
                std::string fInfoB = "";  // File info bottom line
                int         ext    = fName.rfind('.');
                if (fileVector.size()) {
                    if (fileVector[_selected_file].isDir()) {
                        fInfoB = "Folder";
                        tcolor = BLUE;
                    } else {
                        if (ext > 0) {
                            fInfoT = fName.substr(ext, fName.length());
                            fInfoT += " file";
                            fName.erase(ext);
                        }
                        fInfoB = format_size(fileVector[_selected_file].fileSize);
                    }
                }

                // Scroll indicator showing the position of the displayed files
                // in the larger list of files.
                // If there are at most three files, all are displayed, without
                // a scroll indicator.
                if (fileVector.size() > 3) {
                    int width  = 8;
                    int radius = width / 2;
                    if (round_display) {
                        for (int i = 0; i < width; i++) {
                            canvas.drawArc(120, 120, 119 - i, 115 - i, -50, 50, DARKGREY);
                        }

                        int x, y;
                        int arc_degrees = 100;
                        int divisor     = fileVector.size() - 1;
                        int increment   = arc_degrees / divisor;
                        int start_angle = (arc_degrees / 2);
                        int angle       = start_angle - (_selected_file * arc_degrees) / divisor;
                        r_degrees_to_xy(114, angle, &x, &y);
                        drawFilledCircle(Point(x - 1, y), radius + 2, LIGHTGREY);
                    } else {
                        int x            = display_short_side() - width;
                        int height       = display_short_side() - 30;
                        int inner_height = height - width;
                        int middle       = inner_height / 2;
                        int divisor      = fileVector.size() - 1;
                        int y            = width + inner_height * _selected_file / divisor;
                        drawRect(x - radius, radius, width + 2, height, radius, DARKGREY);
                        drawFilledCircle(x, y, radius + 1, LIGHTGREY);
                    }
                }

                text(fInfoT.c_str(), Point(x_offset, type_offset), BLUE, SMALL, middle_center);
                text(fInfoB.c_str(), Point(x_offset, size_offset), BLACK, TINY, middle_center);

                auto_text(fName, Point(x_offset, 0), fnlayout._w, tcolor, MEDIUM, middle_center);

#ifdef WRAP_FILE_LIST
                if (fileVector.size() >= N_DISPLAYED_FILENAMES) {
                    continue;
                }
#endif
                if (fdIter >= (int)(fileVector.size() - 1)) {
                    break;
                }
            } else {
                int y_offset = offset * y_inc;
                y_offset += (offset > 0) ? y_distance : -y_distance;
                // printf("y_offset %d\n", y_offset);
                int width = big_width;
                if (round_display) {
                    // If the display is round, we need to reduce the width available
                    // for filename display when we are off-center.
                    // This is a one-term approximation for
                    //   delta_width = 2 * half_width * (1 - cos(arcsin(y_offset/half_width)))
                    // The first term of arcsin(x) is x and the first term of cos(x) is 1-x*x/2
                    // so 2*h*(1 - cos(arcsin(y/h))
                    // ~= 2*h**(1 - (1 - y*y/2*h*h))
                    // = 2*h*(y*y/2*h*h)
                    // = y*y/h
                    int half_width  = width / 2;
                    int delta_width = y_offset * y_offset / half_width;
                    width -= delta_width;
                }
                auto_text(fName, Point(x_offset, y_offset), width, WHITE, SMALL, middle_center);
            }
        }  // for(display_slot)
        buttonLegends();
        drawStatusSmall(21);
        refreshDisplay();
    }

    void scroll(int updown) {
        int nextSelect = _selected_file + updown;
#ifdef WRAP_FILE_LIST
        // The knob loops round the list both ways, whenever there is more
        // than one entry: past the last goes to the first, and back. (The
        // list on screen only shows the wrapped neighbours with 3 or more.)
        int n = (int)fileVector.size();
        if (n < 2) {
            return;
        }
        nextSelect = ((nextSelect % n) + n) % n;
#else
        if (nextSelect < 0 || nextSelect > (int)(fileVector.size() - 1)) {
            return;
        }
#endif

        _selected_file = nextSelect;
        showFiles();
    }

    void reDisplay() {
        showFiles();
    }
};

static void request_current_file_list() {
    if (pending_file_select_scene) {
        pending_file_select_scene->requestCurrentDirectory();
        pending_file_select_scene = nullptr;
    }
}

FileSelectScene fileSelectScene;
FileSelectScene stripFileScene("Strip Z Code", true);
FileSelectScene framingFileScene("Framing", false, true);
