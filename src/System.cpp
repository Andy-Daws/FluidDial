// Copyright (c) 2023 Mitch Bradley
// Use of this source code is governed by a GPLv3 license that can be found in the LICENSE file.

#include "System.h"
#include "FluidNCModel.h"


void dbg_printf(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
}

void dbg_print(const std::string& s) {
    dbg_print(s.c_str());
}

void dbg_println(const std::string& s) {
    dbg_println(s.c_str());
}

void dbg_println(const char* s) {
    dbg_print(s);
    dbg_print("\r\n");
}
