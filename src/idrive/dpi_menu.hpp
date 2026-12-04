// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 NBT-Project
//
// The picture size (dpi) of the Android Auto page, as a button (REQ-091 B10).
//
// boot.sh sets the phone's dpi from two files in the package directory:
//   $P/vid.dpi    used for every picture mode (800x480 canvas)
//   $P/mode.dpi   wins while a picture mode is on (anamorph/center800/split800 - the default), where boot.sh
//                 otherwise forces 150
// and hands it to native_service as NBT_VID_DPI; a change applies from the next start of the service (the button on
// page 10 "Android Auto neu starten" does that; the head unit does not have to restart).
//
// The decoder picture path (nbt_decoder, 1280x720 -> 1280x480) has a fixed size: dpi does not reach the phone there.
// The button says so instead of writing a file that cannot work.
//
// Values 120/140/150/160, cycled. 140 is the default without a file, 150 the default of the picture modes; the button
// shows "default" until a file exists, writes both files (so the value holds in every picture mode), and shows the
// number from then on.
//
// Pure C++98, no QNX: built and tested on a PC (tests/host/b10_dpi_test.cpp).
#ifndef NBT_IDRIVE_DPI_MENU_HPP
#define NBT_IDRIVE_DPI_MENU_HPP

#include <stdlib.h>

namespace dpi_menu {

enum TextId {
    kText120 = 31,
    kText140 = 32,
    kText150 = 33,
    kText160 = 34,
    kTextDefault = 35,   // "DPI: default" (no file yet)
    kTextRestart = 36,   // page 31: a service restart applies it
    kTextNoDecoder = 37, // page 31: no effect with the decoder picture
    kTextOff = 38        // page 31: dpi-button.off
};

// 0 (no file) or an unknown value -> 120, else the next of 120 -> 140 -> 150 -> 160 -> 120
inline int next(int dpi) {
    switch (dpi) {
    case 120: return 140;
    case 140: return 150;
    case 150: return 160;
    case 160: return 120;
    default: return 120;
    }
}

// First integer of the file ("140\n"), 0 when there is none or it is not a plausible dpi.
inline int parse(const char* text) {
    if (!text)
        return 0;
    while (*text == ' ' || *text == '\t')
        ++text;
    int v = 0;
    int digits = 0;
    while (*text >= '0' && *text <= '9' && digits < 5) {
        v = v * 10 + (*text - '0');
        ++text;
        ++digits;
    }
    if (!digits || v < 80 || v > 300)
        return 0;
    return v;
}

inline unsigned textId(int dpi) {
    switch (dpi) {
    case 120: return kText120;
    case 140: return kText140;
    case 150: return kText150;
    case 160: return kText160;
    default: return kTextDefault;
    }
}

// The button does nothing while it is switched off, and says why on the decoder picture path.
inline bool changeable(bool decoder_mode, bool off_file) {
    return !decoder_mode && !off_file;
}

} // namespace dpi_menu

#endif // NBT_IDRIVE_DPI_MENU_HPP
