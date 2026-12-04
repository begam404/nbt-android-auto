// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 NBT-Project
//
// The name of the Multimedia entry: "Android Auto" for an Android phone, "Apple CarPlay" for an iPhone, and the old
// "Android Auto / CarPlay" while no phone of either kind was seen. REQ-091 B8.
//
// One phone kind per start of the head unit is already known to native_service (find_phone(): an Apple device is
// PHONE_CARPLAY only while CarPlay mode is on). It writes the kind into /fs/ram3/nbt-aa-state:
//
//   state=running
//   phone=1
//   session=1
//   audio=session
//   kind=carplay          (kind=android | kind=carplay | kind=none)
//
// The plugin renames the entry with updateModel(3, TextID(id)): text id 1 is "Android Auto / CarPlay" in every
// language of NbtAndroidAuto_ALL_Texts.zip, 15 is "Android Auto", 16 "Apple CarPlay" (make_aa_entry_resources.py).
// The two brand names stay Latin in every language on purpose: the HMI's own font may not have the Korean glyphs,
// and a missing glyph turns the entry into boxes (car test does not exist yet).
//
// Pure C++98, no QNX and no HMI headers: built and tested on a PC (tests/host/b8_label_test.cpp).
#ifndef NBT_IDRIVE_ENTRY_LABEL_HPP
#define NBT_IDRIVE_ENTRY_LABEL_HPP

#include <stddef.h>
#include <string.h>

namespace entry_label {

enum Kind { kUnknown = 0, kAndroid = 1, kCarPlay = 2 };

// Text ids in NbtAndroidAuto_ALL_Texts.zip (make_aa_entry_resources.py)
enum TextId { kTextBoth = 1, kTextAndroid = 15, kTextCarPlay = 16 };

// The value of the "kind=" line of nbt-aa-state, or kUnknown when the file has none (old native_service, service
// not running, phone not seen yet). Full-line compare: "kind=androidx" is not android.
inline Kind parse(const char* status) {
    if (!status)
        return kUnknown;
    const char* p = status;
    while (*p) {
        const char* end = strchr(p, '\n');
        size_t len = end ? (size_t)(end - p) : strlen(p);
        if (len && p[len - 1] == '\r')
            --len;
        if (len == 12 && !strncmp(p, "kind=android", 12))
            return kAndroid;
        if (len == 12 && !strncmp(p, "kind=carplay", 12))
            return kCarPlay;
        if (!end)
            break;
        p = end + 1;
    }
    return kUnknown;
}

// Device names off (rollback file entry-label.off): the entry keeps its old combined name.
inline unsigned textId(Kind kind, bool device_names) {
    if (!device_names)
        return kTextBoth;
    if (kind == kAndroid)
        return kTextAndroid;
    if (kind == kCarPlay)
        return kTextCarPlay;
    return kTextBoth;
}

} // namespace entry_label

#endif // NBT_IDRIVE_ENTRY_LABEL_HPP
