// SPDX-License-Identifier: GPL-3.0-only
// Host test of REQ-091 B10: the dpi button's cycle, the file value it reads and the text it shows.
#include "../../src/idrive/dpi_menu.hpp"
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

int main() {
    using namespace dpi_menu;

    // the cycle the button performs; no file (0) and a value nobody wrote fall back to 120
    check(next(120) == 140, "120 -> 140");
    check(next(140) == 150, "140 -> 150");
    check(next(150) == 160, "150 -> 160");
    check(next(160) == 120, "160 wraps to 120");
    check(next(0) == 120, "no file -> 120");
    check(next(137) == 120, "unknown value -> 120");
    // four presses return to the start
    int v = 140;
    for (int i = 0; i < 4; ++i)
        v = next(v);
    check(v == 140, "four presses from 140 return to 140");

    // what boot.sh wrote: first line, blanks, CRLF
    check(parse("140\n") == 140, "parse 140");
    check(parse("150\r\n") == 150, "parse 150 CRLF");
    check(parse("  120 ") == 120, "parse with blanks");
    check(parse("") == 0, "empty file");
    check(parse("\n") == 0, "newline only");
    check(parse("abc") == 0, "text is not a value");
    check(parse("12") == 0, "12 is not a plausible dpi");
    check(parse("999") == 0, "999 is not a plausible dpi");
    check(parse(NULL) == 0, "no buffer");

    // the label the button shows
    check(textId(120) == kText120 && kText120 == 31, "120 shows text 31");
    check(textId(140) == kText140 && kText140 == 32, "140 shows text 32");
    check(textId(150) == kText150 && kText150 == 33, "150 shows text 33");
    check(textId(160) == kText160 && kText160 == 34, "160 shows text 34");
    check(textId(0) == kTextDefault && kTextDefault == 35, "no file shows 'default' (35)");

    // where a change is allowed: not on the decoder picture, not with the rollback file
    check(changeable(false, false), "normal picture: changeable");
    check(!changeable(true, false), "decoder picture: not changeable");
    check(!changeable(false, true), "dpi-button.off: not changeable");
    check(!changeable(true, true), "both: not changeable");
    check(kTextNoDecoder == 37 && kTextOff == 38 && kTextRestart == 36, "page notes are 36/37/38");

    if (g_failed) {
        printf("B10 dpi menu: %d checks, %d failed\n", g_checks, g_failed);
        return 1;
    }
    printf("B10 dpi menu: %d checks, 0 failed\n", g_checks);
    return 0;
}
