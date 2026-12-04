// Host tests for REQ-091 A4: cluster_hud (text encodings, the 0x210 text packet, the cluster/HUD profile and its
// settings file). Build and run on any PC:  sh tests/host/run.sh     (g++ / clang++ / zig c++, no QNX, no head unit)
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include "../../src/android_auto/knob/cluster_hud.hpp"

#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int g_failures = 0;
static int g_checks = 0;

static void check(bool ok, const char* what)
{
    ++g_checks;
    if (!ok) {
        ++g_failures;
        printf("FAIL %s\n", what);
    }
}

static std::string hex(const std::string& s)
{
    static const char* d = "0123456789ABCDEF";
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i) o += ' ';
        o += d[(unsigned char)s[i] >> 4];
        o += d[(unsigned char)s[i] & 0xF];
    }
    return o;
}

static std::string hex(const std::vector<unsigned char>& v)
{
    return hex(std::string(v.begin(), v.end()));
}

// ---------------------------------------------------------------- A4: text encoding
static void testIso()
{
    using namespace cluster_hud;
    check(toIso("A66 Frankfurt") == "A66 Frankfurt", "iso: ASCII unchanged");
    // "Müllerstraße": ü = U+00FC = 0xFC, ß = U+00DF = 0xDF in ISO-8859-15
    check(toIso("M\xC3\xBCllerstra\xC3\x9F" "e") == "M\xFCllerstra\xDF" "e", "iso: Latin-1 letters");
    check(toIso("\xE2\x82\xAC") == "\xA4", "iso: euro sign is 0xA4");
    // Korean has no ISO-8859-15 code point: '?' per character (the old, documented behaviour)
    check(toIso("\xEA\xB0\x95\xEB\x82\xA8") == "??", "iso: Korean becomes '?'");
    check(toIso("") == "", "iso: empty");
    check(terminatorLength(kIso885915) == 1, "iso: 1-byte terminator");
}

static void testUtf16()
{
    using namespace cluster_hud;
    // 강남대로 = U+AC15 U+B0A8 U+B300 U+B85C -> AC 15 B0 A8 B3 00 B8 5C (big endian)
    const std::string kr = "\xEA\xB0\x95\xEB\x82\xA8\xEB\x8C\x80\xEB\xA1\x9C";
    check(hex(toUtf16Be(kr)) == "AC 15 B0 A8 B3 00 B8 5C", "utf16: Korean road name, big endian");
    check(toUtf16Be("A ") == std::string("\x00\x41\x00\x20", 4), "utf16: ASCII as 16 bit");
    check(hex(toUtf16Be("\xC3\xBC")) == "00 FC", "utf16: Latin-1 letter");
    check(toUtf16Be("\xF0\x9F\x98\x80") == std::string("\x00\x3F", 2), "utf16: character outside the BMP becomes '?'");
    check(toUtf16Be("\xC3") == std::string("\x00\x3F", 2), "utf16: broken sequence becomes '?'");
    check(terminatorLength(kUtf16) == 2, "utf16: 2-byte terminator");
}

static void testUtf8()
{
    using namespace cluster_hud;
    const std::string kr = "\xEA\xB0\x95\xEB\x82\xA8";
    check(encode(kUtf8, kr) == kr, "utf8: passed through unchanged");
    check(terminatorLength(kUtf8) == 1, "utf8: 1-byte terminator");
    check(encode(kIso885915, kr) == "??", "encode(iso) = toIso");
    check(encode(kUtf16, "A") == std::string("\x00\x41", 2), "encode(utf16) = toUtf16Be");
}

static void testChars()
{
    using namespace cluster_hud;
    const std::string kr = "\xEA\xB0\x95\xEB\x82\xA8\xEB\x8C\x80\xEB\xA1\x9C"; // 4 characters, 12 bytes
    check(charCount(kr) == 4, "charCount: counts characters, not bytes");
    check(charCount("A66") == 3, "charCount: ASCII");
    check(cutChars(kr, 2) == kr.substr(0, 6), "cutChars: cuts on a character boundary");
    check(cutChars(kr, 99) == kr, "cutChars: shorter string unchanged");
    check(cutChars("A\xC3\xBC" "B", 2) == "A\xC3\xBC", "cutChars: 2-byte character");
    // 15 characters is about what the 6WB field shows; 20 Korean characters must not be cut inside a byte
    std::string twenty;
    for (int i = 0; i < 20; ++i) twenty += "\xEA\xB0\x80"; // 가
    const std::string cut = cutChars(twenty, 15);
    check(charCount(cut) == 15 && cut.size() == 45, "cutChars: 20 Korean -> 15 characters / 45 bytes");
}

// ---------------------------------------------------------------- A4: packets, profile, settings
static void testTextParams()
{
    using namespace cluster_hud;
    // [inst u16][encoding u8][text][terminator] - the old car-verified packet for "A", byte for byte
    std::vector<unsigned char> p = textParams(0x1A, kIso885915, "A");
    check(hex(p) == "00 1A 01 41 00", "text: ISO packet layout [inst][01][text][00]");
    p = textParams(0x1B, kUtf16, "\xEA\xB0\x95"); // 강
    check(hex(p) == "00 1B 00 AC 15 00 00", "text: UTF-16 packet layout [inst][00][BE][00 00]");
    p = textParams(0x1C, kUtf8, "\xEA\xB0\x95");
    check(hex(p) == "00 1C 02 EA B0 95 00", "text: UTF-8 packet layout [inst][02][utf8][00]");
    check(textParams(0x1A, kIso885915, "").size() == 4, "text: empty string is inst + encoding + terminator");

    const Profile wb = defaultProfile();
    check(hex(fieldTextParams(wb, 0, "A")) == "00 1A 01 41 00", "field: street on the 6WB profile");
    check(hex(fieldTextParams(wb, 1, "5")) == "00 1B 01 35 00", "field: distance on the 6WB profile");
    check(hex(fieldTextParams(wb, 2, "km")) == "00 1C 01 6B 6D 00", "field: unit on the 6WB profile");
    const Profile hud = sixWaHudProfile();
    check(fieldTextParams(hud, 2, "km").empty(), "field: HUD has no separate unit field");
    // block instance reaches the MOST header only (send()), never the payload: the payload stays 0x1A
    check(fieldTextParams(hud, 0, "A")[1] == 0x1A, "field: HUD street payload instance");
}

static void testProfiles()
{
    using namespace cluster_hud;
    const Profile wb = defaultProfile();
    check(wb.blockInst == 0x00 && wb.enc == kIso885915 && wb.streetInst == 0x1A && wb.distInst == 0x1B &&
              wb.unitInst == 0x1C && wb.icons && wb.lanes && wb.bar && wb.areaInst == 0x17,
          "profile 6wb = the car-verified behaviour");
    const Profile hud = sixWaHudProfile();
    check(hud.blockInst == 0x02 && hud.enc == kUtf16 && hud.distUnitCombined, "profile 6wa-hud = 0x82/02, UTF-16");
    check(!hud.icons && !hud.lanes && !hud.bar && hud.areaInst == 0,
          "profile 6wa-hud: no icon/lane/bar/container presumed");

    Profile p;
    std::string err;
    check(parseProfileName("6wa-hud", &p) && p.blockInst == 0x02, "profile name 6wa-hud");
    check(parseProfileName("6WB", &p) && p.blockInst == 0x00 && p.enc == kIso885915, "profile name 6wb (case)");
    check(!parseProfileName("f31", &p), "profile name: unknown refused");

    TextEncoding e = kIso885915;
    check(parseEncoding("utf16", &e) && e == kUtf16, "encoding name utf16");
    check(parseEncoding("0x02", &e) && e == kUtf8, "encoding name 0x02");
    check(parseEncoding("iso-8859-15", &e) && e == kIso885915, "encoding name iso-8859-15");
    check(!parseEncoding("utf32", &e) && e == kIso885915, "encoding name: unknown refused, value kept");
    check(!strcmp(encodingName(kUtf16), "utf16"), "encodingName");

    unsigned char inst = 0xAA;
    check(parseBlockInst("02", &inst) && inst == 0x02, "fblock 02");
    check(parseBlockInst("0x00", &inst) && inst == 0x00, "fblock 0x00");
    check(!parseBlockInst("0x100", &inst) && inst == 0x00, "fblock > 0xFF refused");
}

static void testSettings()
{
    using namespace cluster_hud;
    Profile p = defaultProfile();
    std::string err;
    const std::string conf =
        "# F10 6WA + windshield HUD\n"
        "profile = 6wa-hud\n"
        "\n"
        "fblock=0x02\n"
        "encoding = utf16\n"
        "street=0x1a\n"
        "dist_unit=1\n"
        "bar=0\n"
        "future_key=1\n";
    const int applied = parseSettings(conf, p, &err);
    check(applied == 6, "settings: six keys applied, comment/blank/unknown ignored");
    check(!p.bar, "settings: bar=0 applied");
    check(p.blockInst == 0x02 && p.enc == kUtf16 && p.streetInst == 0x1A && p.distUnitCombined,
          "settings: HUD profile from the file");
    check(err.empty(), "settings: valid file has no error");

    Profile wb = defaultProfile();
    check(parseSettings("profile=6wb\nencoding=iso\n", wb, &err) == 2 && wb.enc == kIso885915,
          "settings: rollback file restores the 6WB profile");

    Profile q = defaultProfile();
    std::string e2;
    check(parseSettings("encoding=utf32\n", q, &e2) == 0 && q.enc == kIso885915, "settings: bad value keeps the default");
    check(!e2.empty(), "settings: bad value is reported");

    // a newer settings file must not stop an older program: unknown keys are skipped without an error
    Profile r = defaultProfile();
    std::string e3;
    check(parseSettings("hud_wake=1\nnew_thing=abc\n", r, &e3) == 0 && e3.empty(),
          "settings: unknown keys ignored silently");

    // no trailing newline
    Profile s = defaultProfile();
    check(parseSettings("fblock=02", s, &err) == 1 && s.blockInst == 0x02, "settings: last line without newline");

    // CRLF (a settings file copied from Windows)
    Profile t = defaultProfile();
    check(parseSettings("fblock=02\r\nencoding=utf16\r\n", t, &err) == 2 && t.blockInst == 0x02 && t.enc == kUtf16,
          "settings: CRLF line ends");

    // a comment behind a value (that is how config/cluster-f10-6wa-hud.conf is written)
    Profile c = defaultProfile();
    std::string e4;
    check(parseSettings("profile = 6wa-hud   # 0x82/02, UTF-16\nfblock = 0x02\t# HUD\n", c, &e4) == 2 &&
              c.blockInst == 0x02 && c.enc == kUtf16 && e4.empty(),
          "settings: a comment behind a value is stripped");

    // the shipped sample must parse completely: a wrong value there would silently fall back to the defaults
    FILE* f = fopen("config/cluster-f10-6wa-hud.conf", "r");
    check(f != 0, "settings: config/cluster-f10-6wa-hud.conf is present");
    if (f) {
        std::string text;
        char buf[256];
        size_t n;
        while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
        fclose(f);
        Profile s2 = defaultProfile();
        std::string e5;
        const int applied = parseSettings(text, s2, &e5);
        check(e5.empty(), "settings: the shipped F10 sample has no bad value");
        check(applied == 12, "settings: every key of the shipped sample is applied");
        check(s2.blockInst == 0x02 && s2.enc == kUtf16 && s2.distUnitCombined && s2.unitInst == 0 && !s2.icons &&
                  !s2.lanes && !s2.bar && s2.areaInst == 0 && s2.streetInst == 0x1A && s2.distInst == 0x1B,
              "settings: the shipped sample selects the F10 6WA+HUD profile");
    }
}


int main()
{
    testIso();
    testUtf16();
    testUtf8();
    testChars();
    testTextParams();
    testProfiles();
    testSettings();

    printf("A4 cluster_hud: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
