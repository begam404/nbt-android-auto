/* audio_source.c: the one decision about which sound source is live (REQ-091 A1). See audio_source.h for why.
 *
 * Plain C, no QNX headers: the same file is compiled into nbt_aa_wms, nbt_ipod_tap, nbt_a2i_play and
 * nbt_native_service by scripts/build-qnx.sh and built and tested on a PC by tests/host/run.sh.
 * SPDX-License-Identifier: GPL-3.0-only (the code of this repository, see LICENSE.md and NOTICE.md)
 */
#include "audio_source.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* the settling time of the programs before this file (HOLD_MS in nbt_aa_wms.c): rollback keeps exactly this */
#define LEGACY_HOLD_MS 1500

const char* audio_source_name(int source)
{
    switch (source) {
    case AUDIO_SOURCE_SESSION:
        return "session";
    case AUDIO_SOURCE_PHONE:
        return "phone";
    case AUDIO_SOURCE_A2I:
        return "a2i";
    default:
        return "none";
    }
}

/* ---- settings --------------------------------------------------------------------------------------------------- */

void audio_config_defaults(audio_config* c)
{
    c->hold_ms = 1500;
    c->dwell_ms = 2000;
    c->entry_ms = 8000;
    c->release_ms = 1200;
    c->flap_ms = 20000;
    c->flap_max = 4;
    c->pin_ms = 10000;
}

static int number(const char* v)
{
    return (int)strtol(v, 0, 10);
}

static int at_least(int v, int lo)
{
    return v < lo ? lo : v;
}

int audio_config_load(audio_config* c, const char* path)
{
    FILE* f;
    char line[200];
    int n = 0;
    if (!path || !*path)
        return 0;
    f = fopen(path, "r");
    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f)) {
        char key[64], val[64];
        if (sscanf(line, "%63s %63s", key, val) != 2)
            continue;
        if (!strcmp(key, "audio.hold"))
            c->hold_ms = number(val);
        else if (!strcmp(key, "audio.dwell"))
            c->dwell_ms = number(val);
        else if (!strcmp(key, "audio.entry"))
            c->entry_ms = number(val);
        else if (!strcmp(key, "audio.release"))
            c->release_ms = number(val);
        else if (!strcmp(key, "audio.flap_ms"))
            c->flap_ms = number(val);
        else if (!strcmp(key, "audio.flap_max"))
            c->flap_max = number(val);
        else if (!strcmp(key, "audio.pin"))
            c->pin_ms = number(val);
        else
            continue; /* a newer setting file on an older program must not stop the sound */
        ++n;
    }
    fclose(f);
    c->hold_ms = at_least(c->hold_ms, 0);
    c->dwell_ms = at_least(c->dwell_ms, 0);
    c->entry_ms = at_least(c->entry_ms, 0);
    c->release_ms = at_least(c->release_ms, 0);
    c->flap_ms = at_least(c->flap_ms, 0);
    c->flap_max = at_least(c->flap_max, 0);
    c->pin_ms = at_least(c->pin_ms, 0);
    return n;
}

/* ---- the state machine ------------------------------------------------------------------------------------------ */

void audio_state_init(audio_state* s)
{
    memset(s, 0, sizeof(*s));
    s->source = AUDIO_SOURCE_NONE;
    s->candidate = AUDIO_SOURCE_NONE;
    s->released_at = -1;
    {
        int i;
        for (i = 0; i < 8; ++i)
            s->switch_at[i] = -1.0;
    }
    s->inited = 1;
}

static int recent(long age_ms, int window)
{
    return age_ms >= 0 && age_ms <= (long)window;
}

/* what iDrive and the phone seem to want now */
static int wanted(const audio_config* c, const audio_inputs* in)
{
    if (!in->mode) /* A2I: nbt_a2i_play holds the amplifier input while the session runs */
        return in->session ? AUDIO_SOURCE_A2I : AUDIO_SOURCE_NONE;
    if (!in->session) /* no session: the phone's own Bluetooth sound, if there is such a connection */
        return (in->phone_bt || in->claimed) ? AUDIO_SOURCE_PHONE : AUDIO_SOURCE_NONE;
    {
        /* A session runs and the head unit plays one of the two entries that can carry it. Which one it plays is
         * visible from the requests: the plain Bluetooth audio entry is polled through nbt_ipod_tap (avrcp.obs),
         * our iPod entry through nbt_aa_ipod (ipod.obs). Neither is polled yet right after a session starts. */
        const int ours = recent(in->our_entry_ms, c->entry_ms);
        const int stock = recent(in->stock_entry_ms, c->entry_ms);
        if (ours && stock)
            return in->our_entry_ms <= in->stock_entry_ms ? AUDIO_SOURCE_SESSION : AUDIO_SOURCE_PHONE;
        if (stock)
            return AUDIO_SOURCE_PHONE;
        return AUDIO_SOURCE_SESSION;
    }
}

/* the behaviour of the programs before this file: session ? session sound : the phone's own, one hold of 1500 ms */
static audio_decision legacy(const audio_state* s, const audio_inputs* in, double now_ms, double hold_until, int changed)
{
    audio_decision d;
    memset(&d, 0, sizeof(d));
    d.source = s->source;
    d.hold_until = hold_until;
    d.changed = changed;
    d.emit_session = s->source == AUDIO_SOURCE_SESSION && now_ms >= hold_until;
    d.pass_phone = s->source == AUDIO_SOURCE_PHONE && now_ms >= hold_until;
    d.streaming = d.emit_session || d.pass_phone;
    d.a2i_input = s->source == AUDIO_SOURCE_A2I; /* nbt_a2i_play never held */
    d.iap_supported = in->mode && in->claimed;
    d.forward_stock = !(in->claimed && in->session);
    d.paused = !d.streaming;
    return d;
}

audio_decision audio_policy_step(audio_state* s, const audio_config* c, const audio_inputs* in, double now_ms)
{
    audio_decision d;
    double hold = s->hold_until;
    int changed = 0, want;

    if (!s->inited)
        audio_state_init(s);

    if (in->rollback) { /* audio-conflict.off: exactly the old behaviour */
        const int src = in->session ? (in->mode ? AUDIO_SOURCE_SESSION : AUDIO_SOURCE_A2I)
                                    : ((in->phone_bt || in->claimed) ? AUDIO_SOURCE_PHONE : AUDIO_SOURCE_NONE);
        if (src != s->source) {
            s->source = src;
            hold = now_ms + LEGACY_HOLD_MS;
            changed = 1;
        }
        s->hold_until = hold;
        s->released_at = -1;
        s->quiet = 0;
        return legacy(s, in, now_ms, hold, changed);
    }

    want = wanted(c, in);
    if (want == s->source) {
        s->candidate = want;
        s->candidate_since = now_ms;
    } else {
        if (want != s->candidate) { /* first time this source is seen: it has to stay for dwell_ms */
            s->candidate = want;
            s->candidate_since = now_ms;
        }
        /* from nothing (start of a program) the source is taken at once: the old programs had no delay there */
        if ((s->source == AUDIO_SOURCE_NONE || now_ms - s->candidate_since >= (double)c->dwell_ms) &&
            now_ms >= s->pin_until) {
            int i, near = 0;
            s->source = want;
            hold = now_ms + (double)c->hold_ms;
            s->switch_at[s->switch_next] = now_ms;
            s->switch_next = (s->switch_next + 1) % 8;
            ++s->switches;
            s->hold_until = hold;
            changed = 1;
            for (i = 0; i < 8; ++i) /* a Bluetooth connection that comes and goes must not make the sound flap */
                if (s->switch_at[i] >= 0 && now_ms - s->switch_at[i] <= (double)c->flap_ms)
                    ++near;
            if (near > c->flap_max) {
                s->pin_until = now_ms + (double)c->pin_ms;
                ++s->flips;
            }
        }
    }

    if (in->call || in->guidance) {
        s->quiet = 1;
        s->released_at = -1;
    } else if (s->quiet) {
        s->quiet = 0;
        s->released_at = now_ms; /* the old source comes back release_ms later, not at the end of the call */
    }

    {
        const int releasing = s->released_at >= 0 && now_ms - s->released_at < (double)c->release_ms;
        const int mute = (in->call || in->guidance || releasing) ? 1 : 0;
        const int active = !mute && now_ms >= hold;
        memset(&d, 0, sizeof(d));
        d.source = s->source;
        d.hold_until = hold;
        d.changed = changed;
        d.quiet = mute;
        d.emit_session = active && s->source == AUDIO_SOURCE_SESSION;
        d.pass_phone = active && s->source == AUDIO_SOURCE_PHONE;
        d.streaming = active && (s->source == AUDIO_SOURCE_SESSION || s->source == AUDIO_SOURCE_PHONE);
        d.a2i_input = active && s->source == AUDIO_SOURCE_A2I;
        d.iap_supported = in->mode && in->claimed;
        d.forward_stock = !(in->claimed && in->session);
        d.paused = !d.streaming;
        d.pinned = now_ms < s->pin_until;
    }
    return d;
}

/* ---- observations ----------------------------------------------------------------------------------------------- */

int audio_flag(const char* path)
{
    struct stat st;
    return path && *path && !stat(path, &st);
}

static void joined(char* out, size_t room, const char* dir, const char* name)
{
    snprintf(out, room, "%s/%s", dir, name);
}

int audio_mode_read(const char* run_dir)
{
    char path[256], line[32];
    FILE* f;
    if (!run_dir || !*run_dir)
        return -1;
    joined(path, sizeof(path), run_dir, "audio.mode");
    f = fopen(path, "r");
    if (!f)
        return -1; /* a package from before REQ-091 A1 has no mode file */
    if (!fgets(line, sizeof(line), f)) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return !strncmp(line, "a2i", 3) ? 0 : 1;
}

int audio_rollback(const char* run_dir)
{
    char path[256];
    if (!run_dir || !*run_dir)
        return 0;
    joined(path, sizeof(path), run_dir, "audio-conflict.off");
    return audio_flag(path);
}

int audio_session_read(const char* path, long now_s)
{
    struct stat st;
    FILE* f;
    char line[80];
    int on = 0;
    if (!path || !*path || stat(path, &st) || now_s - (long)st.st_mtime > 10)
        return 0; /* status.txt is rewritten at least every 2 s: an older one means the service is gone */
    f = fopen(path, "r");
    if (!f)
        return 0;
    while (fgets(line, sizeof(line), f))
        if (!strncmp(line, "state=", 6))
            on = !strncmp(line + 6, "running", 7) || !strncmp(line + 6, "starting_decoder", 16) ||
                 !strncmp(line + 6, "connecting", 10);
    fclose(f);
    return on;
}

int audio_obs_write(const char* run_dir, const char* file, const char* key, long now_s)
{
    char path[256], tmp[280];
    FILE* f;
    if (!run_dir || !*run_dir)
        return 0;
    joined(path, sizeof(path), run_dir, file);
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "w");
    if (!f)
        return 0;
    fprintf(f, "%s=%ld\n", key, now_s);
    fclose(f);
    chmod(tmp, 0644);
    return rename(tmp, path) == 0;
}

long audio_obs_age_ms(const char* run_dir, const char* file, const char* key, long now_s)
{
    char path[256], line[80];
    FILE* f;
    size_t k;
    long v = -1;
    if (!run_dir || !*run_dir || !key)
        return -1;
    joined(path, sizeof(path), run_dir, file);
    f = fopen(path, "r");
    if (!f)
        return -1;
    k = strlen(key);
    while (fgets(line, sizeof(line), f)) {
        if (!strncmp(line, key, k) && line[k] == '=') {
            v = strtol(line + k + 1, 0, 10);
            break;
        }
    }
    fclose(f);
    if (v <= 0)
        return -1;
    if (now_s - v < 0)
        return 0; /* the clock was put back: treat as just now instead of a source that is never taken */
    return (now_s - v) * 1000L;
}

void audio_inputs_read(audio_inputs* in, const char* run_dir, long now_s)
{
    char path[256];
    const int mode = audio_mode_read(run_dir);
    memset(in, 0, sizeof(*in));
    in->mode = mode < 0 ? 1 : mode; /* without a mode file nbt_aa_wms is the player (the package default) */
    joined(path, sizeof(path), run_dir, "status.txt");
    in->session = audio_session_read(path, now_s);
    in->phone_bt = audio_flag("/proc/mount/fs/avrcp0");
    joined(path, sizeof(path), run_dir, "iap.claimed");
    in->claimed = audio_flag(path);
    in->our_entry_ms = audio_obs_age_ms(run_dir, "ipod.obs", "our", now_s);
    in->stock_entry_ms = audio_obs_age_ms(run_dir, "avrcp.obs", "stock", now_s);
    joined(path, sizeof(path), run_dir, "phone.call");
    in->call = audio_flag(path);
    joined(path, sizeof(path), run_dir, "nav.duck");
    in->guidance = audio_flag(path);
    in->rollback = audio_rollback(run_dir);
}
