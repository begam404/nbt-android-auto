// Host tests for REQ-091 A1: audio_source (which sound source is live). Build and run on any PC:
//   sh tests/host/run.sh        (g++/gcc, clang++/clang or zig c++/zig cc; no QNX, no head unit)
// The module tested here is the one scripts/build-qnx.sh compiles into nbt_aa_wms, nbt_ipod_tap, nbt_a2i_play and
// nbt_native_service, so a green run means the decision those programs follow is the one tested.
// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/android_auto/audio_source.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <sys/types.h>
#include <unistd.h>

static int g_checks;
static int g_failures;

static void check(bool ok, const char* what)
{
    ++g_checks;
    if (!ok) {
        ++g_failures;
        printf("FAIL %s\n", what);
    }
}

static audio_inputs base(bool mode_iap, bool session)
{
    audio_inputs in;
    memset(&in, 0, sizeof(in));
    in.mode = mode_iap ? 1 : 0;
    in.session = session ? 1 : 0;
    in.our_entry_ms = -1;
    in.stock_entry_ms = -1;
    return in;
}

// runs the policy `steps` times, 500 ms apart, from *now; returns the last decision
static audio_decision run(audio_state* s, const audio_config* c, const audio_inputs& in, double* now, int steps)
{
    audio_decision d;
    memset(&d, 0, sizeof(d));
    for (int i = 0; i < steps; ++i) {
        d = audio_policy_step(s, c, &in, *now);
        *now += 500.0;
    }
    return d;
}

// ---------------------------------------------------------------- defaults and settings
static void testDefaults()
{
    audio_config c;
    audio_config_defaults(&c);
    check(c.hold_ms == 1500, "default: hold 1500 ms (the old HOLD_MS)");
    check(c.dwell_ms == 2000, "default: dwell 2000 ms");
    check(c.entry_ms == 8000, "default: entry window 8000 ms");
    check(c.release_ms == 1200, "default: release 1200 ms");
    check(c.flap_max == 4, "default: 4 switches before pinning");
    check(strcmp(audio_source_name(AUDIO_SOURCE_SESSION), "session") == 0, "name: session");
    check(strcmp(audio_source_name(AUDIO_SOURCE_PHONE), "phone") == 0, "name: phone");
    check(strcmp(audio_source_name(AUDIO_SOURCE_A2I), "a2i") == 0, "name: a2i");
    check(strcmp(audio_source_name(AUDIO_SOURCE_NONE), "none") == 0, "name: none");
}

static void testConfigFile()
{
    const char* path = "/tmp/a1_audio_test.conf";
    FILE* f = fopen(path, "w");
    audio_config c;
    audio_config_defaults(&c);
    check(audio_config_load(&c, "/tmp/a1_audio_test_missing.conf") == 0, "conf: missing file changes nothing");
    check(c.hold_ms == 1500, "conf: missing file keeps the defaults");
    if (!f) {
        check(false, "conf: cannot write");
        return;
    }
    fprintf(f, "# car test\n"
               "audio.hold 800\n"
               "audio.dwell 1000\n"
               "audio.flap_max -3\n"
               "audio.unknown 7\n"
               "audio.release abc\n");
    fclose(f);
    check(audio_config_load(&c, path) == 4, "conf: every known key is taken");
    check(c.hold_ms == 800, "conf: hold from the file");
    check(c.dwell_ms == 1000, "conf: dwell from the file");
    check(c.flap_max == 0, "conf: a negative value is clamped, not used as is");
    check(c.entry_ms == 8000, "conf: keys not in the file keep the default");
    check(c.release_ms == 0, "conf: a value that is not a number is 0");
    unlink(path);
}

// ---------------------------------------------------------------- the source choice
static void testPlainChoice()
{
    audio_config c;
    audio_state s;
    audio_inputs in;
    audio_decision d;
    double now = 1000.0;

    audio_config_defaults(&c);
    audio_state_init(&s);

    // no session, the phone is connected by Bluetooth: the phone's own sound
    in = base(true, false);
    in.phone_bt = 1;
    d = run(&s, &c, in, &now, 6);
    check(d.source == AUDIO_SOURCE_PHONE, "plain: no session -> the phone's own sound");
    check(d.pass_phone && !d.emit_session && !d.a2i_input, "plain: only the phone's packets are handed on");
    check(d.streaming && !d.paused, "plain: the phone's stream counts as streaming");

    // nothing connected at all
    in = base(true, false);
    now += 30000.0;
    d = run(&s, &c, in, &now, 6);
    check(d.source == AUDIO_SOURCE_NONE, "plain: nothing connected -> no source");
    check(!d.streaming && d.paused, "plain: no source answers 'not streaming'");

    // a session starts while no entry was seen: the session sound (as before)
    in = base(true, true);
    d = run(&s, &c, in, &now, 6);
    check(d.source == AUDIO_SOURCE_SESSION, "plain: session without an observed entry -> the session sound");
    check(d.emit_session && !d.pass_phone && d.streaming, "plain: the session sound is encoded and queued");

    // A2I package (no iPod-over-Bluetooth): the amplifier input, never the Bluetooth device
    {
        audio_state t;
        audio_state_init(&t);
        now += 30000.0;
        in = base(false, true);
        d = run(&t, &c, in, &now, 6);
        check(d.source == AUDIO_SOURCE_A2I && d.a2i_input, "a2i: session with A2I -> the amplifier input");
        check(!d.emit_session && !d.pass_phone, "a2i: the Bluetooth device stays silent");
        in = base(false, false);
        now += 30000.0;
        d = run(&t, &c, in, &now, 6);
        check(d.source == AUDIO_SOURCE_NONE && !d.a2i_input, "a2i: no session -> the amplifier input is released");
    }
}

static void testEntryChoice()
{
    audio_config c;
    audio_state s;
    audio_inputs in;
    audio_decision d;
    double now = 1000.0;

    audio_config_defaults(&c);

    // iDrive is on the plain Bluetooth audio entry: it polls its playback status, so the phone's own stream is
    // what the car plays - the session's sound must stay off (that is the double sound / silence of REQ-091 A1)
    audio_state_init(&s);
    in = base(true, true);
    in.phone_bt = 1;
    in.stock_entry_ms = 500;
    d = run(&s, &c, in, &now, 8);
    check(d.source == AUDIO_SOURCE_PHONE, "entry: session + plain Bluetooth entry -> the phone's own stream");
    check(!d.emit_session && d.pass_phone, "entry: the session sound stays off then");

    // iDrive is on our iPod entry
    audio_state_init(&s);
    now += 30000.0;
    in = base(true, true);
    in.phone_bt = 1;
    in.our_entry_ms = 500;
    d = run(&s, &c, in, &now, 8);
    check(d.source == AUDIO_SOURCE_SESSION && d.emit_session, "entry: session + our entry -> the session sound");

    // both are polled (a short visit in iDrive): the more recent one counts
    audio_state_init(&s);
    now += 30000.0;
    in = base(true, true);
    in.phone_bt = 1;
    in.our_entry_ms = 2000;
    in.stock_entry_ms = 300;
    d = run(&s, &c, in, &now, 8);
    check(d.source == AUDIO_SOURCE_PHONE, "entry: both polled, the plain entry more recently -> the phone's stream");
    audio_state_init(&s);
    now += 30000.0;
    in.our_entry_ms = 300;
    in.stock_entry_ms = 2000;
    d = run(&s, &c, in, &now, 8);
    check(d.source == AUDIO_SOURCE_SESSION, "entry: both polled, our entry more recently -> the session sound");

    // an old observation does not count (the window is entry_ms)
    audio_state_init(&s);
    now += 30000.0;
    in = base(true, true);
    in.stock_entry_ms = 20000;
    d = run(&s, &c, in, &now, 8);
    check(d.source == AUDIO_SOURCE_SESSION, "entry: an observation older than the window is ignored");
}

static void testHoldAndDwell()
{
    audio_config c;
    audio_state s;
    audio_inputs in;
    audio_decision d;
    double now = 1000.0;

    audio_config_defaults(&c);
    audio_state_init(&s);
    in = base(true, true);
    d = run(&s, &c, in, &now, 4);
    check(d.source == AUDIO_SOURCE_SESSION && d.streaming, "hold: the session sound runs");

    // one look at the plain entry must not interrupt the sound (dwell)
    in.stock_entry_ms = 100;
    d = run(&s, &c, in, &now, 1);
    check(d.source == AUDIO_SOURCE_SESSION && d.emit_session, "dwell: one observation keeps the current source");

    // the plain entry stays: after dwell the source changes and nothing is handed out for hold_ms
    d = run(&s, &c, in, &now, 4);
    check(d.source == AUDIO_SOURCE_PHONE, "dwell: the new source is taken after dwell_ms");
    check(d.changed, "hold: the step that changes the source says so");
    check(!d.emit_session && !d.pass_phone && !d.streaming && d.paused,
          "hold: right after a change neither source streams (the player drops the old stream)");
    d = run(&s, &c, in, &now, 4);
    check(d.pass_phone && d.streaming, "hold: after hold_ms the new source streams");

    // going back
    in.stock_entry_ms = -1;
    in.our_entry_ms = 100;
    now += 30000.0;
    d = run(&s, &c, in, &now, 10);
    check(d.source == AUDIO_SOURCE_SESSION && d.emit_session, "hold: back to the session sound");
}

// ---------------------------------------------------------------- call and guidance
static void testQuiet()
{
    audio_config c;
    audio_state s;
    audio_inputs in;
    audio_decision d;
    double now = 1000.0;

    audio_config_defaults(&c);
    audio_state_init(&s);
    in = base(true, true);
    d = run(&s, &c, in, &now, 4);
    check(d.emit_session, "quiet: sound before the call");

    in.call = 1;
    d = run(&s, &c, in, &now, 1);
    check(d.source == AUDIO_SOURCE_SESSION, "quiet: a call does not change the source");
    check(!d.emit_session && !d.pass_phone && !d.streaming && d.quiet, "quiet: a call stops both sources");
    d = run(&s, &c, in, &now, 20);
    check(!d.streaming, "quiet: the sources stay stopped through the call");

    in.call = 0;
    d = run(&s, &c, in, &now, 1);
    check(!d.streaming && d.quiet, "quiet: release_ms of silence after the call (no burst into the call end)");
    d = run(&s, &c, in, &now, 4);
    check(d.source == AUDIO_SOURCE_SESSION && d.emit_session && !d.quiet, "quiet: the old source comes back by itself");

    // guidance behaves the same way
    in.guidance = 1;
    d = run(&s, &c, in, &now, 1);
    check(!d.streaming && d.quiet, "quiet: guidance stops the sources too");
    in.guidance = 0;
    d = run(&s, &c, in, &now, 6);
    check(d.emit_session && !d.quiet, "quiet: back after the guidance released");

    // a call in the A2I package releases the amplifier input
    {
        audio_state t;
        audio_config_defaults(&c);
        audio_state_init(&t);
        now += 30000.0;
        in = base(false, true);
        in.call = 1;
        d = run(&t, &c, in, &now, 4);
        check(!d.a2i_input && d.quiet, "quiet: a call releases the amplifier input (A2I)");
    }
}

// ---------------------------------------------------------------- the flip guard
static void testFlapGuard()
{
    audio_config c;
    audio_state s;
    audio_inputs in;
    audio_decision d;
    double now = 1000.0;
    int switches = 0;

    audio_config_defaults(&c);
    c.dwell_ms = 0;
    c.flap_ms = 20000;
    c.flap_max = 3;
    c.pin_ms = 20000;
    audio_state_init(&s);
    // a Bluetooth connection that keeps coming and going: the plain entry and our entry alternate every 1 s
    for (int i = 0; i < 60; ++i) {
        in = base(true, true);
        in.phone_bt = 1;
        if (i & 1) {
            in.stock_entry_ms = 100;
        } else {
            in.our_entry_ms = 100;
        }
        d = audio_policy_step(&s, &c, &in, now);
        if (d.changed)
            ++switches;
        now += 1000.0;
        if (i == 8)
            check(s.flips > 0, "flap: the flip counter fires");
    }
    check(switches <= 20, "flap: the source stops following a connection that comes and goes");
    check(s.source == AUDIO_SOURCE_SESSION || s.source == AUDIO_SOURCE_PHONE, "flap: a playing source is kept");
}

// ---------------------------------------------------------------- invariants over a long run
static void testInvariants()
{
    audio_config c;
    audio_state s;
    audio_inputs in;
    double now = 1000.0;
    unsigned seed = 12345;
    int broken = 0, changes = 0;

    audio_config_defaults(&c);
    audio_state_init(&s);
    for (int i = 0; i < 4000; ++i) {
        seed = seed * 1103515245u + 12345u;
        in = base((seed >> 8) & 1, (seed >> 9) & 1);
        in.phone_bt = (seed >> 10) & 1;
        in.claimed = (seed >> 11) & 1;
        in.our_entry_ms = ((seed >> 12) & 3) == 0 ? 1000 : -1;
        in.stock_entry_ms = ((seed >> 14) & 3) == 0 ? 1000 : -1;
        in.call = ((seed >> 16) & 7) == 0;
        in.guidance = ((seed >> 19) & 7) == 0;
        in.rollback = ((seed >> 22) & 15) == 0;
        {
            const audio_decision d = audio_policy_step(&s, &c, &in, now);
            const int on = d.emit_session + d.pass_phone + d.a2i_input;
            if (on > 1)
                ++broken;
            if (d.streaming != (d.emit_session || d.pass_phone))
                ++broken;
            if (d.emit_session && s.source != AUDIO_SOURCE_SESSION)
                ++broken;
            if (d.pass_phone && s.source != AUDIO_SOURCE_PHONE)
                ++broken;
            if (d.a2i_input && s.source != AUDIO_SOURCE_A2I)
                ++broken;
            if (d.changed)
                ++changes;
        }
        now += 250.0;
    }
    check(broken == 0, "invariant: at most one source is active, streaming means exactly one");
    check(changes > 0, "invariant: a changing car makes the policy switch");
}

// ---------------------------------------------------------------- rollback
static void testRollback()
{
    audio_config c;
    audio_state s;
    audio_inputs in;
    audio_decision d;
    double now = 1000.0;

    audio_config_defaults(&c);
    audio_state_init(&s);
    in = base(true, true);
    in.rollback = 1;
    d = run(&s, &c, in, &now, 4);
    check(d.source == AUDIO_SOURCE_SESSION && d.emit_session, "rollback: session -> the session sound as before");
    check(!d.pinned && d.hold_until > 0, "rollback: the old 1500 ms hold, no new logic");

    // the entry observation of A1 must not matter with the flag
    in.stock_entry_ms = 100;
    d = run(&s, &c, in, &now, 10);
    check(d.source == AUDIO_SOURCE_SESSION && d.emit_session, "rollback: the entry observation is ignored");

    // no session: the phone's own sound, with the hold of the old code
    in.session = 0;
    in.phone_bt = 1;
    now += 30000.0;
    d = run(&s, &c, in, &now, 1);
    check(d.changed && !d.pass_phone, "rollback: a change holds the stream for 1500 ms");
    d = run(&s, &c, in, &now, 4);
    check(d.source == AUDIO_SOURCE_PHONE && d.pass_phone, "rollback: then the phone's own sound as before");

    // A2I package
    {
        audio_state t;
        audio_state_init(&t);
        now += 30000.0;
        in = base(false, true);
        in.rollback = 1;
        d = run(&t, &c, in, &now, 4);
        check(d.source == AUDIO_SOURCE_A2I && d.a2i_input, "rollback: A2I package plays the amplifier input");
    }

    // a call has no effect with the flag (the old programs did not know one)
    in = base(true, true);
    in.rollback = 1;
    in.call = 1;
    d = run(&s, &c, in, &now, 6);
    check(d.emit_session && !d.quiet, "rollback: no call handling, as before");
}

// ---------------------------------------------------------------- the files the programs share
static void writeText(const char* path, const char* text)
{
    FILE* f = fopen(path, "w");
    if (f) {
        fputs(text, f);
        fclose(f);
    }
}

static void testFiles()
{
    char dir[64], path[160];
    audio_inputs in;
    const long now = (long)time(0);

    snprintf(dir, sizeof(dir), "/tmp/a1_audio_dir.%d", (int)getpid());
    mkdir(dir, 0700);

    // nothing there: the package default (nbt_aa_wms), no session, no phone
    audio_inputs_read(&in, dir, now);
    check(in.mode == 1, "files: without audio.mode the Bluetooth device is the player (package default)");
    check(!in.session && !in.claimed && !in.rollback, "files: an empty runtime directory means nothing at all");
    check(in.our_entry_ms < 0 && in.stock_entry_ms < 0, "files: no observation yet");

    snprintf(path, sizeof(path), "%s/audio.mode", dir);
    writeText(path, "a2i\n");
    audio_inputs_read(&in, dir, now);
    check(in.mode == 0, "files: audio.mode a2i");
    writeText(path, "iap\n");
    audio_inputs_read(&in, dir, now);
    check(in.mode == 1, "files: audio.mode iap");

    snprintf(path, sizeof(path), "%s/audio-conflict.off", dir);
    writeText(path, "");
    audio_inputs_read(&in, dir, now);
    check(in.rollback == 1, "files: audio-conflict.off is the rollback");

    snprintf(path, sizeof(path), "%s/iap.claimed", dir);
    writeText(path, "");
    audio_inputs_read(&in, dir, now);
    check(in.claimed == 1, "files: iap.claimed says this connection is ours");

    // status.txt: rewritten every 2 s, so "running" and a fresh mtime is a session
    snprintf(path, sizeof(path), "%s/status.txt", dir);
    writeText(path, "pid=1\nstate=running\nsession=1\nphone=1\n");
    audio_inputs_read(&in, dir, now);
    check(in.session == 1, "files: status.txt running is a session");
    writeText(path, "pid=1\nstate=waiting_for_phone\nphone=1\n");
    audio_inputs_read(&in, dir, now);
    check(!in.session, "files: waiting_for_phone is no session");

    // an observation the two programs write and the policy reads
    check(audio_obs_write(dir, "ipod.obs", "our", now - 3) == 1, "files: ipod.obs written");
    check(audio_obs_write(dir, "avrcp.obs", "stock", now - 5) == 1, "files: avrcp.obs written");
    audio_inputs_read(&in, dir, now);
    check(in.our_entry_ms == 3000, "files: our entry 3 s old");
    check(in.stock_entry_ms == 5000, "files: the plain entry 5 s old");
    check(audio_obs_age_ms(dir, "avrcp.obs", "sto", now) < 0, "files: a key is matched whole (" "sto" " is not stock)");
    check(audio_obs_age_ms(dir, "nothing.obs", "our", now) < 0, "files: a missing observation file is -1");
    check(audio_obs_age_ms(dir, "ipod.obs", "our", now - 100) == 0,
          "files: a clock put back reads as just now, not as a source that is never taken");

    // and the decision follows those files
    writeText(path, "pid=1\nstate=running\nsession=1\n");
    audio_inputs_read(&in, dir, now);
    {
        audio_config c;
        audio_state s;
        audio_decision d;
        double t = 1000.0;
        audio_config_defaults(&c);
        audio_state_init(&s);
        d = run(&s, &c, in, &t, 10);
        check(d.source == AUDIO_SOURCE_SESSION, "files: both entries in use, ours more recently -> the session sound");
    }

    // clean up
    snprintf(path, sizeof(path), "%s/status.txt", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/audio.mode", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/audio-conflict.off", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/iap.claimed", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/ipod.obs", dir);
    unlink(path);
    snprintf(path, sizeof(path), "%s/avrcp.obs", dir);
    unlink(path);
    rmdir(dir);
}

int main()
{
    testDefaults();
    testConfigFile();
    testPlainChoice();
    testEntryChoice();
    testHoldAndDwell();
    testQuiet();
    testFlapGuard();
    testInvariants();
    testRollback();
    testFiles();
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
