// Host tests for REQ-091 A3: phone_call (phone.state written by the AA session, read by nbt_cluster) - the call parser,
// the display name, the duration, the character-safe cut and the rollback flag. Build and run on any PC:
//   sh tests/host/run.sh     (g++ / clang++ / zig c++, no QNX, no head unit)
// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/android_auto/phone_call.hpp"

#include <stdio.h>
#include <string.h>
#include <string>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define EQ(a, b) do { ++g_checks; if (!((a) == (b))) { ++g_failures; printf("FAIL %s:%d: %s != %s\n", __FILE__, __LINE__, #a, #b); } } while (0)

static void testParseAndWrite()
{
    phone_call::Call c;
    c.active = true;
    c.state = 3;
    c.duration_s = 42;
    c.caller = "엄마";
    c.number = "+82 10-1234-5678";
    std::string text;
    phone_call::writeState(text, c, 7);
    CHECK(text.find("call=1\n") != std::string::npos);
    CHECK(text.find("state=3\n") != std::string::npos);
    CHECK(text.find("duration=42\n") != std::string::npos);
    CHECK(text.find("caller=엄마\n") != std::string::npos);
    CHECK(text.find("seq=7\n") != std::string::npos);

    phone_call::Call back;
    CHECK(phone_call::parse(text.data(), text.size(), back));
    CHECK(back.active);
    EQ(back.state, 3);
    EQ(back.duration_s, 42);
    EQ(back.caller, std::string("엄마"));
    EQ(back.number, std::string("+82 10-1234-5678"));

    // no call
    phone_call::Call none;
    phone_call::writeState(text, none, 8);
    CHECK(phone_call::parse(text.data(), text.size(), back));
    CHECK(!back.active);
    EQ(back.state, 0);
    EQ(back.duration_s, 0);

    // CRLF, a missing call= line (old file) and an empty buffer
    const char crlf[] = "seq=1\r\ncaller=Kim\r\nnumber=010\r\n";
    CHECK(phone_call::parse(crlf, strlen(crlf), back));
    CHECK(!back.active);              // a caller without call=1 is not a call
    EQ(back.caller, std::string("Kim"));
    CHECK(!phone_call::parse("", 0, back));
    CHECK(!phone_call::parse(0, 5, back));
    CHECK(!back.active);
}

static void testDisplayName()
{
    phone_call::Call c;
    EQ(phone_call::displayName(c), std::string(""));
    c.number = "010-0000-0000";
    EQ(phone_call::displayName(c), std::string("010-0000-0000"));
    c.caller = "이진주";
    EQ(phone_call::displayName(c), std::string("이진주"));
    // control characters inside a name would break the text field
    c.caller = std::string("A\tB\nC");
    EQ(phone_call::displayName(c), std::string("A\tB\nC"));   // displayName itself does not clean, fitName does
    EQ(phone_call::fitName(c.caller, 10), std::string("A B C"));
}

static void testDuration()
{
    EQ(phone_call::durationText(0), std::string("0:00"));
    EQ(phone_call::durationText(7), std::string("0:07"));
    EQ(phone_call::durationText(59), std::string("0:59"));
    EQ(phone_call::durationText(60), std::string("1:00"));
    EQ(phone_call::durationText(754), std::string("12:34"));
    EQ(phone_call::durationText(3599), std::string("59:59"));
    EQ(phone_call::durationText(3600), std::string("1:00"));     // hours:minutes from an hour on
    EQ(phone_call::durationText(3723), std::string("1:02"));
    EQ(phone_call::durationText(-5), std::string("0:00"));
    // the phone's own value wins; without one the time since the call was first seen counts
    EQ(phone_call::elapsedSeconds(42, 900000), 42);
    EQ(phone_call::elapsedSeconds(0, 5000), 5);
    EQ(phone_call::elapsedSeconds(0, 0), 0);
    EQ(phone_call::elapsedSeconds(0, -1), 0);
}

static void testFitName()
{
    // Latin names are cut to the field width, the ends are trimmed
    EQ(phone_call::fitName("Alexandra Montgomery", 15), std::string("Alexandra Montg"));
    EQ(phone_call::fitName("  Kim  ", 15), std::string("Kim"));
    // Korean: three bytes per character, the cut is on a character boundary
    const std::string korean = "강남대로주변도로이름";   // 10 characters, 30 bytes
    const std::string cut = phone_call::fitName(korean, 5);
    EQ(phone_call::utf8Chars(cut), (size_t)5);
    EQ(cut, std::string("강남대로주"));
    EQ(phone_call::utf8Step(korean, 0), (size_t)3);
    EQ(phone_call::utf8Chars(korean), (size_t)10);
    // a shorter name stays as it is, an empty maximum falls back to the default 15
    EQ(phone_call::fitName("엄마", 15), std::string("엄마"));
    EQ(phone_call::fitName(korean, 0), phone_call::fitName(korean, phone_call::kDefaultNameChars));
    // a broken byte does not hang the character counter, and the cut still lands on a boundary
    std::string broken = "AB";
    broken += (char)0xED;
    broken += "CD";
    EQ(phone_call::fitName(broken, 2), std::string("AB"));
}

static void testEnabled()
{
    CHECK(phone_call::enabled(0, false));
    CHECK(!phone_call::enabled(0, true));          // call.off
    CHECK(!phone_call::enabled("0", false));       // NBT_AA_PHONE=0
    CHECK(phone_call::enabled("1", false));
    CHECK(!phone_call::enabled("0", true));
    CHECK(phone_call::enabled("", false));
}

int main()
{
    testParseAndWrite();
    testDisplayName();
    testDuration();
    testFitName();
    testEnabled();
    printf("A3 phone call: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
