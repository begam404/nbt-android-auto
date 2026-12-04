/* audio_source.h: which sound source of Android Auto / CarPlay is live, as one decision (REQ-091 A1).
 *
 * The car has three ways the phone's sound can reach the amplifier and they are all set up at the same time:
 *   1. the session's own PCM (Android Auto over USB) played by nbt_aa_wms as a Bluetooth-A2DP-like device
 *      (/dev/wms/nbtaa, the head unit's player for the "Android Auto" iPod entry) or, older, by nbt_a2i_play
 *      into the amplifier input,
 *   2. the phone's own Bluetooth (A2DP) stream, which the head unit plays on its normal Bluetooth audio entry
 *      (nbt_aa_wms hands it on while no session runs),
 *   3. the same phone's stream through the stock AVRCP driver in front of which nbt_ipod_tap sits.
 * When iDrive selects a different one than the program assumes, the result is silence (the entry whose player gets
 * nothing) or two streams at once (the session's sound under the phone's own). Before this file every program kept
 * its own half of the state (g_session in nbt_aa_wms, iap.claimed in the tap, sound.args in boot.sh), so a change in
 * one place did not stop the others.
 *
 * This file holds that decision once, as a small state machine without any QNX dependency, so it can be built and
 * tested on a PC: inputs are what a program can observe (files, /proc/mount, status.txt), outputs are what each
 * program must do. The programs (nbt_aa_wms.c, nbt_ipod_tap.c, nbt_a2i_play.c, nbt_native_service.c) only read the
 * inputs, call audio_policy_step() and follow the answer; none of them decides on its own any more.
 *
 * Invariants (checked by tests/host/a1_audio_test.cpp):
 *   - at most one source is active: emit_session, pass_phone and a2i_input are never true together,
 *   - after every change of the source nothing is handed out for hold_ms ("not streaming"), so the head unit's
 *     player drops the old stream before the new one starts,
 *   - the source only changes when the new one was seen for dwell_ms, and a source that flips more than flap_max
 *     times within flap_ms is pinned for pin_ms (a Bluetooth connection that comes and goes must not make the
 *     sound flap between the two players),
 *   - a phone call or guidance holds both sources silent and the old source comes back release_ms after it ended.
 *
 * SPDX-License-Identifier: GPL-3.0-only (the code of this repository, see LICENSE.md and NOTICE.md)
 *
 * Rollback: with audio-conflict.off in the runtime directory (nbt-aa-boot.sh copies it from the package directory)
 * the decision is the one of the programs before this file (session ? session sound : the phone's own), byte for byte
 * the old behaviour; audio_policy_step() then does no dwell, no entry observation and no hold on calls.
 */
#ifndef NBT_AA_AUDIO_SOURCE_H
#define NBT_AA_AUDIO_SOURCE_H

#ifdef __cplusplus
extern "C" {
#endif

enum {
    AUDIO_SOURCE_NONE = 0, /* nothing of ours plays */
    AUDIO_SOURCE_SESSION,  /* the phone session's PCM (nbt_aa_wms SBC / nbt_a2i_play) */
    AUDIO_SOURCE_PHONE,    /* the phone's own Bluetooth stream, handed on unchanged */
    AUDIO_SOURCE_A2I       /* the session's PCM into the amplifier input (nbt_a2i_play, older route) */
};

/* What a program observes. Ages are ms, -1 = never seen. Filled by audio_inputs_read() from the runtime directory,
 * or by hand in the tests. */
typedef struct {
    int mode;            /* audio.mode: 1 = iPod over Bluetooth (nbt_aa_wms is the sound player), 0 = A2I */
    int session;         /* status.txt of native_service: connecting / starting_decoder / running */
    int phone_bt;        /* the phone's Bluetooth audio driver is there (/proc/mount/fs/avrcp0) */
    int claimed;         /* iap.claimed: this Bluetooth connection was made our iPod entry */
    long our_entry_ms;   /* last request on our iPod entry (ipod.obs, written by nbt_aa_ipod), -1 = none */
    long stock_entry_ms; /* last request on the plain Bluetooth audio entry (avrcp.obs, written by nbt_ipod_tap) */
    int call;            /* a phone call is on (phone.call) */
    int guidance;        /* guidance is speaking (nav.duck) */
    int rollback;        /* audio-conflict.off */
} audio_inputs;

/* Adjustable at runtime: audio.conf in the runtime directory ("audio.hold 1500" lines), defaults below. The values
 * that only the car can settle (how long a switch takes to be heard, how long the head unit's player needs before it
 * takes a new stream) are all here, so a car test does not need a new build. */
typedef struct {
    int hold_ms;     /* 1500: after a change neither source is handed out this long */
    int dwell_ms;    /* 2000: a source must be seen this long before it is taken */
    int entry_ms;    /* 8000: a request on an entry counts as "this entry is in use" this long */
    int release_ms;  /* 1200: after a call / guidance the old source comes back this much later */
    int flap_ms;     /* 20000: window of the flip counter */
    int flap_max;    /* 4: more changes than this within flap_ms pin the source */
    int pin_ms;      /* 10000: how long a pinned source is kept */
} audio_config;

/* The state the policy carries between steps (one per program, time = monotonic ms). */
typedef struct {
    int source;                /* the source in force */
    int candidate;             /* the source that is being seen but not taken yet */
    double candidate_since;
    double hold_until;         /* nothing is handed out before this */
    double pin_until;
    double released_at;        /* when the last call / guidance ended, -1 = none */
    int quiet;                 /* the last step was held silent by a call / guidance */
    double switch_at[8];       /* the last switches (ring), for the flip counter */
    int switch_next;
    int switches;
    int flips;                 /* how often the source was pinned */
    int inited;
} audio_state;

/* What the caller must do. */
typedef struct {
    int source;         /* AUDIO_SOURCE_*, the source in force */
    int emit_session;   /* nbt_aa_wms: encode the session's PCM and queue it */
    int pass_phone;     /* nbt_aa_wms: hand on the phone's own Bluetooth packets */
    int streaming;      /* nbt_aa_wms devctl 0x0520: the status says "streaming" (not "before streaming") */
    int a2i_input;      /* nbt_a2i_play: hold the amplifier input and play */
    int iap_supported;  /* nbt_ipod_tap: answer 0x0e8b with iap supported (this connection is ours) */
    int forward_stock;  /* nbt_ipod_tap: pass the stock driver's media answers unchanged */
    int paused;         /* answer the playback status as paused (nothing streams from here) */
    int changed;        /* the source changed in this step */
    int pinned;         /* the flip guard is in force */
    int quiet;          /* held silent by a call / guidance (or its release time) */
    double hold_until;
} audio_decision;

const char* audio_source_name(int source); /* "none" / "session" / "phone" / "a2i" */

void audio_config_defaults(audio_config* c);
/* "key value" lines, unknown keys and unreadable values ignored; returns the number of keys taken */
int audio_config_load(audio_config* c, const char* path);

void audio_state_init(audio_state* s);
/* One step. now_ms is monotonic milliseconds; the same inputs twice give the same answer (no side effects beyond s). */
audio_decision audio_policy_step(audio_state* s, const audio_config* c, const audio_inputs* in, double now_ms);

/* ---- observations in the runtime directory (plain file system, no QNX) ---------------------------------------- */

/* Fills in from <run_dir>: audio.mode, audio-conflict.off, status.txt, iap.claimed, ipod.obs, avrcp.obs,
 * phone.call, nav.duck, /proc/mount/fs/avrcp0. now_s is time(0). */
void audio_inputs_read(audio_inputs* in, const char* run_dir, long now_s);

/* <run_dir>/audio.mode: "iap" -> 1, "a2i" -> 0, missing -> 1 (the package default since 2026-11-26) */
int audio_mode_read(const char* run_dir);
/* <run_dir>/audio-conflict.off */
int audio_rollback(const char* run_dir);
/* <path> exists (any file) */
int audio_flag(const char* path);
/* status.txt: state= is connecting / starting_decoder / running and the file is at most 10 s old */
int audio_session_read(const char* path, long now_s);
/* a one-line observation "stock=<time(0)>" that nbt_ipod_tap and nbt_aa_ipod write, read by the others */
int audio_obs_write(const char* run_dir, const char* file, const char* key, long now_s);
long audio_obs_age_ms(const char* run_dir, const char* file, const char* key, long now_s);

#ifdef __cplusplus
}
#endif
#endif /* NBT_AA_AUDIO_SOURCE_H */
