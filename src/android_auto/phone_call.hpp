// phone_call - what the phone reports about a call, for the cluster and the page (REQ-091 A3).
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 NBT-Project
//
// Android Auto carries call metadata on its phone status channel (service 13, message 0x8001 PhoneStatus): the phone's
// own caller name / number, the call state and its duration. patches/0004-nbt-aad-telephony-phone-status.patch adds that
// channel to NBT-AAD; aa_video_capture.cpp writes what arrives into /fs/ram3/nbt-aa-native/phone.state and nbt_cluster
// shows it in the cluster's text fields.
//
// THE CALL AUDIO IS NOT HERE. It stays on Bluetooth HFP between the phone and the TCB exactly as before; the phone keeps
// owning telephony and the Android Auto call screen of the phone draws the call. The iDrive's own telephone page (which
// the HMI opens from the TCB's HFP state) is the part that covers Android Auto; keeping Android Auto in front of it is
// the one thing that needs the head-unit side (REQ-091 A3 [승인요청]) - see docs/AA-CALL.md.
//
// phone.state (both directions are tested on the host, tests/host/a3_call_test.cpp):
//   call=0|1            a call the phone reports (the channel said so; 0 = none)
//   state=<n>           the phone's state enum, passed through unread (it differs between phone versions)
//   duration=<seconds>  as reported by the phone (0 while it does not know)
//   caller=<name>       the phone's caller id / contact name (UTF-8, control characters replaced by spaces)
//   number=<number>
//   seq=<n>             changes with every write
// Rollback: call.off (or NBT_AA_PHONE=0) in the package directory: no phone status channel, no phone.state, the
// cluster and the page behave as before REQ-091 A3.
#ifndef ANDROID_AUTO_PHONE_CALL_HPP
#define ANDROID_AUTO_PHONE_CALL_HPP

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace phone_call {

// How many characters the cluster's street field shows (the 6WB field is about 15, the HUD five; the profile decides).
const size_t kDefaultNameChars = 15;

struct Call {
    bool active;
    int state;         // the phone's enum, not interpreted here
    int duration_s;    // as the phone reported it
    std::string caller;
    std::string number;
    Call() : active(false), state(0), duration_s(0) {}
};

// control characters (and a NUL inside the string) would break a text field: replaced by spaces
inline std::string clean(const std::string& in)
{
    std::string s = in;
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x20 || c == 0x7f)
            s[i] = ' ';
    }
    return s;
}

// what to show as the caller: the phone's name for it, else the number
inline std::string displayName(const Call& c)
{
    if (!c.caller.empty())
        return c.caller;
    return c.number;
}

// "0:07", "12:34", "1:02:03" - the cluster's distance field has room for about five characters, so a call over an hour
// is shown as "1:02" hours:minutes and the log keeps the exact second count.
inline std::string durationText(int seconds)
{
    if (seconds < 0)
        seconds = 0;
    char buf[24];
    const int h = seconds / 3600, m = (seconds / 60) % 60, s = seconds % 60;
    if (h > 0)
        snprintf(buf, sizeof(buf), "%d:%02d", h, m);
    else
        snprintf(buf, sizeof(buf), "%d:%02d", m, s);
    return std::string(buf);
}

// Bytes of a UTF-8 sequence starting at i (1..4, 1 for a broken byte) - so a cut never splits a Korean character.
inline size_t utf8Step(const std::string& s, size_t i)
{
    const unsigned char c = (unsigned char)s[i];
    size_t n = 1;
    if ((c & 0xE0) == 0xC0) n = 2;
    else if ((c & 0xF0) == 0xE0) n = 3;
    else if ((c & 0xF8) == 0xF0) n = 4;
    if (i + n > s.size()) n = 1;
    return n;
}

inline size_t utf8Chars(const std::string& s)
{
    size_t n = 0;
    for (size_t i = 0; i < s.size();) { i += utf8Step(s, i); ++n; }
    return n;
}

// The name cut to maxChars characters (whole characters only): the cluster's field cuts from the left and a name must
// still be readable, so the cut is on a character boundary and spaces at the ends go.
inline std::string fitName(const std::string& in, size_t maxChars)
{
    std::string s = clean(in);
    if (!maxChars)
        maxChars = kDefaultNameChars;
    if (utf8Chars(s) > maxChars) {
        size_t i = 0, n = 0;
        while (i < s.size() && n < maxChars) { i += utf8Step(s, i); ++n; }
        s.erase(i);
    }
    while (!s.empty() && s[s.size() - 1] == ' ') s.erase(s.size() - 1);
    size_t b = 0;
    while (b < s.size() && s[b] == ' ') ++b;
    return b ? s.substr(b) : s;
}

// ---- phone.state ------------------------------------------------------------------------------------------------

inline void writeState(std::string& out, const Call& c, unsigned seq)
{
    char buf[64];
    out.clear();
    snprintf(buf, sizeof(buf), "seq=%u\n", seq);
    out += buf;
    out += c.active ? "call=1\n" : "call=0\n";
    snprintf(buf, sizeof(buf), "state=%d\n", c.state);
    out += buf;
    snprintf(buf, sizeof(buf), "duration=%d\n", c.duration_s < 0 ? 0 : c.duration_s);
    out += buf;
    out += "caller=" + clean(c.caller).substr(0, 120) + "\n";
    out += "number=" + clean(c.number).substr(0, 40) + "\n";
}

// Reads phone.state. Returns false when there is no readable content (the caller then behaves like "no call").
inline bool parse(const char* buf, size_t len, Call& out)
{
    out = Call();
    if (!buf || !len)
        return false;
    size_t start = 0;
    bool any = false;
    for (size_t i = 0; i <= len; ++i) {
        if (i != len && buf[i] != '\n')
            continue;
        size_t n = i - start;
        if (n && buf[start + n - 1] == '\r')
            --n;
        const char* line = buf + start;
        start = i + 1;
        if (n >= 6 && !strncmp(line, "call=1", 6))
            out.active = true;
        else if (n >= 5 && !strncmp(line, "call=", 5))
            out.active = false;
        else if (n >= 6 && !strncmp(line, "state=", 6))
            out.state = atoi(line + 6);
        else if (n >= 9 && !strncmp(line, "duration=", 9))
            out.duration_s = atoi(line + 9);
        else if (n >= 7 && !strncmp(line, "caller=", 7))
            out.caller.assign(line + 7, n - 7), any = true;
        else if (n >= 7 && !strncmp(line, "number=", 7))
            out.number.assign(line + 7, n - 7), any = true;
        else if (n >= 4 && !strncmp(line, "seq=", 4))
            any = true;
    }
    // a caller without call=1 is not a call (an old or half-written file)
    return any;
}

inline bool readFile(const char* path, Call& out)
{
    out = Call();
    FILE* f = fopen(path, "r");
    if (!f)
        return false;
    char buf[1024];
    const size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return parse(buf, n, out);
}

// The call display is on unless it was switched off: call.off in the package, or NBT_AA_PHONE=0 for one run.
inline bool enabled(const char* env, bool rollbackFile)
{
    if (rollbackFile)
        return false;
    if (env && env[0] == '0' && env[1] == 0)
        return false;
    return true;
}

// The duration to show: the phone's own value once it sends one, else the time since the call was first seen.
inline int elapsedSeconds(int reportedSeconds, long long activeMs)
{
    if (reportedSeconds > 0)
        return reportedSeconds;
    if (activeMs <= 0)
        return 0;
    long long s = activeMs / 1000;
    if (s > 24 * 3600)
        s = 24 * 3600;
    return (int)s;
}

} // namespace phone_call

#endif
