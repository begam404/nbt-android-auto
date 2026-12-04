// Host tests for REQ-091 B6: volume_osd (the NBT's volume popup above the picture) - osd.state, the hold, the flap
// guard, the z decision and the osd.map rules. Build and run on any PC:
//   sh tests/host/run.sh     (g++ / clang++ / zig c++, no QNX, no head unit)
// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/android_auto/volume_osd.h"

#include <stdio.h>
#include <string.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void testParse()
{
    int visible = -1;
    long long until = -1;
    const char up[] = "visible=1\nuntil_ms=123456\n";
    CHECK(volume_osd_parse(up, strlen(up), &visible, &until) == 1);
    CHECK(visible == 1);
    CHECK(until == 123456);

    const char down[] = "visible=0\n";
    CHECK(volume_osd_parse(down, strlen(down), &visible, &until) == 1);
    CHECK(visible == 0);
    CHECK(until == 0);

    // CRLF, spaces around, a comment line, and the visible line missing
    const char crlf[] = "# v\nvisible=1  \r\nuntil_ms=99\r\n";
    CHECK(volume_osd_parse(crlf, strlen(crlf), &visible, &until) == 1);
    CHECK(visible == 1);
    CHECK(until == 99);

    const char other[] = "until_ms=5\n";
    CHECK(volume_osd_parse(other, strlen(other), &visible, &until) == 0);
    CHECK(visible == 0);
    CHECK(until == 5);

    CHECK(volume_osd_parse(0, 0, &visible, &until) == 0);
    CHECK(volume_osd_parse("", 0, &visible, &until) == 0);
    // no trailing newline on the last line
    const char nonl[] = "visible=1";
    CHECK(volume_osd_parse(nonl, strlen(nonl), &visible, &until) == 1);
    CHECK(visible == 1);
}

static void testDecision()
{
    volume_osd_state s;
    volume_osd_init(&s);
    // nothing to show: front
    CHECK(volume_osd_decision(&s, 1, 0, 0, 1000) == 0);
    // popup up and until in the future: behind
    CHECK(volume_osd_decision(&s, 1, 1, 5000, 1000) == 1);
    CHECK(volume_osd_z(1) == VOLUME_OSD_BEHIND_Z);
    // the hold ran out: front again
    CHECK(volume_osd_decision(&s, 1, 1, 1500, 2000) == 0);
    CHECK(volume_osd_z(0) == VOLUME_OSD_FRONT_Z);
    // invisible but a future until: front (visible=0 wins)
    CHECK(volume_osd_decision(&s, 1, 0, 9000, 2000) == 0);
    // rollback: never behind, whatever the file says
    volume_osd_init(&s);
    CHECK(volume_osd_decision(&s, 0, 1, 9000, 2000) == 0);
    CHECK(volume_osd_decision(&s, 0, 1, 9000, 3000) == 0);
    // staying behind does not count as a switch
    volume_osd_init(&s);
    CHECK(volume_osd_decision(&s, 1, 1, 90000, 1000) == 1);
    for (int i = 1; i <= 30; ++i)
        CHECK(volume_osd_decision(&s, 1, 1, 90000, 1000 + i) == 1);
    CHECK(s.changes == 0);
}

static void testFlapGuard()
{
    volume_osd_state s;
    volume_osd_init(&s);
    long long now = 1000;
    // 13 switches inside the window: after VOLUME_OSD_FLAP_MAX the picture stays in front
    for (int i = 0; i < VOLUME_OSD_FLAP_MAX + 4; ++i) {
        const int up = (i % 2) == 0;
        volume_osd_decision(&s, 1, up, up ? now + 100000 : 0, now);
        now += 10;
    }
    CHECK(s.locked == 1);
    CHECK(volume_osd_decision(&s, 1, 1, now + 100000, now) == 0);   // locked: front
    // the next window starts clean
    now += VOLUME_OSD_FLAP_WINDOW_MS;
    CHECK(volume_osd_decision(&s, 1, 1, now + 100000, now) == 1);
    CHECK(s.locked == 0);
    CHECK(s.changes == 1);   // the switch from 'locked front' to 'behind' in the new window
}

static void testRules()
{
    unsigned fb = 0, fkt = 0, value = 0;
    int hold = 0;
    char cmp = 0;
    // "<value> <fkt> <value>" with hex numbers and a hold time
    CHECK(volume_osd_parse_rule("15 0C C07 1200\n", &fb, &fkt, &cmp, &value, &hold) == 1);
    CHECK(fb == 0x15 && fkt == 0x0C && value == 0xC07 && cmp == '=' && hold == 1200);
    // a comparison value
    CHECK(volume_osd_parse_rule("15 02 >80\n", &fb, &fkt, &cmp, &value, &hold) == 1);
    CHECK(cmp == '>');
    CHECK(value == 0x80);
    CHECK(hold == VOLUME_OSD_HOLD_MS);
    CHECK(volume_osd_parse_rule("15 02 <7F 800", &fb, &fkt, &cmp, &value, &hold) == 1);
    CHECK(cmp == '<');
    CHECK(value == 0x7F);
    CHECK(hold == 800);
    // comments and broken lines
    CHECK(volume_osd_parse_rule("# 15 0C C07\n", &fb, &fkt, &cmp, &value, &hold) == 0);
    CHECK(volume_osd_parse_rule("\n", &fb, &fkt, &cmp, &value, &hold) == 0);
    CHECK(volume_osd_parse_rule("15\n", &fb, &fkt, &cmp, &value, &hold) == 0);
    CHECK(volume_osd_parse_rule("15 0C\n", &fb, &fkt, &cmp, &value, &hold) == 0);
    CHECK(volume_osd_parse_rule("   \n", &fb, &fkt, &cmp, &value, &hold) == 0);
    CHECK(volume_osd_parse_rule(0, &fb, &fkt, &cmp, &value, &hold) == 0);
    // a hold outside 100..10000 falls back to the default
    CHECK(volume_osd_parse_rule("15 0C C07 50", &fb, &fkt, &cmp, &value, &hold) == 1);
    CHECK(hold == VOLUME_OSD_HOLD_MS);
    // matching
    CHECK(volume_osd_rule_matches('=', 0xC07, 0xC07) == 1);
    CHECK(volume_osd_rule_matches('=', 0xC07, 0xC08) == 0);
    CHECK(volume_osd_rule_matches('>', 0x80, 0x81) == 1);
    CHECK(volume_osd_rule_matches('>', 0x80, 0x80) == 0);
    CHECK(volume_osd_rule_matches('<', 0x80, 0x7F) == 1);
    CHECK(volume_osd_rule_matches('<', 0x80, 0x80) == 0);
}

int main()
{
    testParse();
    testDecision();
    testFlapGuard();
    testRules();
    printf("B6 volume osd: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
