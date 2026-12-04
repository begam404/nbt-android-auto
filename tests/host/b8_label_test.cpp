// SPDX-License-Identifier: GPL-3.0-only
// Host test of REQ-091 B8: the entry name follows the phone kind native_service reports.
//   g++ -std=c++98 -Wall -Wextra -Werror tests/host/b8_label_test.cpp -o b8 && ./b8
#include "../../src/idrive/entry_label.hpp"
#include <stdio.h>
#include <string.h>

static int g_checks, g_failed;

static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        printf("FAIL %s\n", what);
    }
}

static void check_kind(const char* status, entry_label::Kind want, const char* what) {
    check(entry_label::parse(status) == want, what);
}

int main() {
    using namespace entry_label;

    // what native_service writes (LF), both kinds, and the file without a kind line (old service)
    check_kind("state=running\nphone=1\nsession=1\naudio=session\nkind=android\n", kAndroid, "android phone");
    check_kind("state=running\nphone=1\nsession=1\naudio=iphone\nkind=carplay\n", kCarPlay, "iphone in CarPlay mode");
    check_kind("state=waiting_for_phone\nphone=0\nsession=0\naudio=none\nkind=none\n", kUnknown, "no phone");
    check_kind("state=running\nphone=1\nsession=1\naudio=session\n", kUnknown, "no kind line: old native_service");
    check_kind("", kUnknown, "empty file");
    check_kind(NULL, kUnknown, "no buffer");
    // a CRLF copy (a Windows editor on the car) and a trailing line without newline
    check_kind("state=running\r\nphone=1\r\nkind=carplay\r\n", kCarPlay, "CRLF file");
    check_kind("state=running\nkind=android", kAndroid, "last line without newline");
    // full-line compare: a longer token is not a kind, and a line may not be glued to the next one
    check_kind("state=running\nkind=androidx\n", kUnknown, "kind=androidx is not android");
    check_kind("state=running\nxkind=carplay\n", kUnknown, "xkind=carplay is not a line");
    check_kind("state=running\nkind=carplayx", kUnknown, "kind=carplayx is not carplay");
    check_kind("state=running\nkind=Android\n", kUnknown, "value is case sensitive");

    // the name: combined until a phone is seen, then the brand; device names off keeps the combined name
    check(textId(kUnknown, true) == kTextBoth, "unknown: combined name");
    check(textId(kAndroid, true) == kTextAndroid && kTextAndroid == 15, "android: text id 15");
    check(textId(kCarPlay, true) == kTextCarPlay && kTextCarPlay == 16, "carplay: text id 16");
    check(textId(kAndroid, false) == kTextBoth, "rollback keeps the combined name (android)");
    check(textId(kCarPlay, false) == kTextBoth, "rollback keeps the combined name (carplay)");
    check(kTextBoth == 1, "combined name is text id 1");

    if (g_failed) {
        printf("B8 entry label: %d checks, %d failed\n", g_checks, g_failed);
        return 1;
    }
    printf("B8 entry label: %d checks, 0 failed\n", g_checks);
    return 0;
}
