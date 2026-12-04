/* volume_osd - the head unit's volume popup above the Android Auto picture (REQ-091 B6).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 NBT-Project
 *
 * The original NBT draws its translucent volume popup in the HMI layer. The Android Auto picture is a WAL window in
 * front of that layer (nbt_hwvideo: window 0x41c at z = 1; the HMI window 256 has z = 256 and a SMALLER z is in
 * front), so while the picture is shown the popup is behind it and the driver does not see the volume.
 *
 * The popup's window/sprite ids and its visibility rule are not in this repository: they have to be read off the car
 * (docs/VOLUME-OSD.md has the dump commands). What is here is the mechanism, driven by one small RAM file:
 *
 *   /fs/ram3/nbt-aa-native/osd.state          written by nbt_knob (the osd.map rules) or by hand
 *     visible=1
 *     until_ms=<CLOCK_MONOTONIC milliseconds>  the popup is to be assumed on screen until then
 *
 * nbt_decoder and nbt_hwvideo poll that file every 50 ms and order their own window behind the HMI layer (z =
 * VOLUME_OSD_BEHIND_Z) while it says so, and back in front (z = VOLUME_OSD_FRONT_Z) afterwards. They never hide or
 * recreate anything: only the order of an existing window changes, which is one WAL message.
 *
 * The watcher: config/osd.map names the MOST message that means "the volume popup is up" for this car. nbt_knob already
 * receives copies of the panel messages; a matching line writes osd.state with a hold time.
 *
 * Rollback: volume-osd.off in the package directory (or NBT_AA_OSD=0): osd.state is ignored, the picture stays in front
 * exactly as before.
 */
#ifndef ANDROID_AUTO_VOLUME_OSD_H
#define ANDROID_AUTO_VOLUME_OSD_H

#include <stddef.h>

/* z the picture's window gets while the popup is to be seen: behind the HMI layer (256), in front of everything else
 * the HMI draws. The exact value is a car question; 300 is a first guess. */
#define VOLUME_OSD_BEHIND_Z 300
/* z the picture's window has when the popup is not to be seen (the proven value of nbt_hwvideo) */
#define VOLUME_OSD_FRONT_Z 1
/* default hold time of one "popup is up" notification, milliseconds */
#define VOLUME_OSD_HOLD_MS 1500
/* more switches than this in the window below mean the watcher or the popup rule is unstable: the picture stays in
 * front (a visible picture beats a visible popup) */
#define VOLUME_OSD_FLAP_MAX 12
#define VOLUME_OSD_FLAP_WINDOW_MS 60000

typedef struct {
    int last;              /* last decision (0 front, 1 behind), -1 not decided yet */
    long long changes;     /* switches so far in the current window */
    long long window_ms;   /* start of the current flap window */
    int locked;            /* flap guard tripped: stay in front until the window ends */
} volume_osd_state;

static inline void volume_osd_init(volume_osd_state* s)
{
    s->last = -1;
    s->changes = 0;
    s->window_ms = 0;
    s->locked = 0;
}

static inline int volume_osd_digit(char ch)
{
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    if (ch >= 'a' && ch <= 'f')
        return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F')
        return ch - 'A' + 10;
    return -1;
}

static inline int volume_osd_hex(const char* s, unsigned* value, int* used)
{
    int i = 0, digits = 0;
    unsigned v = 0;
    while (s[i] == ' ' || s[i] == '\t')
        ++i;
    while (volume_osd_digit(s[i]) >= 0) {
        v = (v << 4) | (unsigned)volume_osd_digit(s[i]);
        ++i;
        ++digits;
    }
    if (!digits)
        return 0;
    *value = v;
    *used = i;
    return 1;
}

/* "visible=1" / "until_ms=123" of osd.state. Returns 1 when the visible line was there (until_ms may be missing: the
 * caller then uses its own hold). */
static inline int volume_osd_parse(const char* text, size_t len, int* visible, long long* until_ms)
{
    int have_visible = 0;
    *visible = 0;
    *until_ms = 0;
    if (!text)
        return 0;
    size_t start = 0, i;
    for (i = 0; i <= len; ++i) {
        if (i != len && text[i] != '\n')
            continue;
        const char* line = text + start;
        size_t n = i - start;
        while (n && (line[n - 1] == '\r' || line[n - 1] == ' '))
            --n;
        if (n >= 9 && line[0] == 'v' && line[1] == 'i' && line[2] == 's' && line[3] == 'i' && line[4] == 'b' &&
            line[5] == 'l' && line[6] == 'e' && line[7] == '=') {
            *visible = (line[8] == '1');
            have_visible = 1;
        } else if (n >= 9 && line[0] == 'u' && line[1] == 'n' && line[2] == 't' && line[3] == 'i' && line[4] == 'l' &&
                   line[5] == '_' && line[6] == 'm' && line[7] == 's' && line[8] == '=') {
            long long v = 0;
            size_t k;
            for (k = 9; k < n && line[k] >= '0' && line[k] <= '9'; ++k)
                v = v * 10 + (line[k] - '0');
            *until_ms = v;
        }
        start = i + 1;
    }
    return have_visible;
}

/* The decision for this tick. visible/until_ms come from volume_osd_parse of osd.state; enabled is the rollback flag.
 * Between two changes the decision stays as it was, so the window is ordered once per change and not at every tick. */
static inline int volume_osd_decision(volume_osd_state* s, int enabled, int visible, long long until_ms, long long now)
{
    if (!enabled) {
        s->last = 0;
        return 0;
    }
    if (s->window_ms == 0 || now - s->window_ms >= VOLUME_OSD_FLAP_WINDOW_MS) {
        s->window_ms = now ? now : 1;
        s->changes = 0;
        s->locked = 0;
    }
    int want = (visible && until_ms > now) ? 1 : 0;
    if (want && s->locked)
        want = 0;
    if (want != s->last) {
        if (s->last >= 0) {
            ++s->changes;
            if (s->changes > VOLUME_OSD_FLAP_MAX)
                s->locked = 1;
        }
        s->last = want;
    }
    return s->last < 0 ? 0 : s->last;
}

/* z for the picture's window */
static inline int volume_osd_z(int decision)
{
    return decision ? VOLUME_OSD_BEHIND_Z : VOLUME_OSD_FRONT_Z;
}

/* One line of config/osd.map: "<fblock hex> <function hex> <value hex> [hold_ms]" (a value may be ">80" / "<80" for a
 * counter like the steering-wheel thumb wheel). Returns 1 for a rule, 0 for a comment or a broken line. */
static inline int volume_osd_parse_rule(const char* line, unsigned* fblock, unsigned* fkt, char* cmp, unsigned* value,
                                        int* hold_ms)
{
    if (!line)
        return 0;
    while (*line == ' ' || *line == '\t')
        ++line;
    if (!*line || *line == '#' || *line == '\n' || *line == '\r')
        return 0;
    int used = 0;
    unsigned fb = 0, fn = 0;
    if (!volume_osd_hex(line, &fb, &used))
        return 0;
    line += used;
    if (!volume_osd_hex(line, &fn, &used))
        return 0;
    line += used;
    while (*line == ' ' || *line == '\t')
        ++line;
    char c = '=';
    if (*line == '>' || *line == '<')
        c = *line++;
    unsigned v = 0;
    if (!volume_osd_hex(line, &v, &used))
        return 0;
    line += used;
    while (*line == ' ' || *line == '\t')
        ++line;
    int hold = VOLUME_OSD_HOLD_MS;
    if (*line >= '0' && *line <= '9') {
        int h = 0;
        while (*line >= '0' && *line <= '9')
            h = h * 10 + (*line++ - '0');
        if (h >= 100 && h <= 10000)
            hold = h;
    }
    *fblock = fb;
    *fkt = fn;
    *cmp = c;
    *value = v;
    *hold_ms = hold;
    return 1;
}

/* A rule matches a message value (exact, or above / below for a counter) */
static inline int volume_osd_rule_matches(char cmp, unsigned ruleValue, unsigned actual)
{
    if (cmp == '>')
        return actual > ruleValue;
    if (cmp == '<')
        return actual < ruleValue;
    return actual == ruleValue;
}

#endif
