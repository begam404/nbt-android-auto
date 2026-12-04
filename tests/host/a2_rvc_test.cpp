// Host tests for REQ-091 A2: rvc_return, the key-frame ask after the reversing camera (video focus NATIVE -> PROJECTED,
// at most maxAsks per return, never ending the session).  sh tests/host/run.sh   (g++ / clang++ / zig c++, no QNX)
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include "../../src/android_auto/rvc_return.hpp"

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
// ---------------------------------------------------------------- A2: RVC return state machine
static void testRvcNormalStream()
{
    using namespace nbt::aa;
    RvcReturn r;
    r.begin(0);
    long long t = 0;
    bool asked = false;
    for (int i = 0; i < 200; ++i) {
        t += 33;
        r.frame(t);
        if (r.tick(t, true, true) != RvcReturn::kNone)
            asked = true;
    }
    check(!asked, "rvc: a streaming picture is never interrupted");
}

static void testRvcReturnAsksKeyFrame()
{
    using namespace nbt::aa;
    RvcReturn r;
    r.begin(0);
    long long t = 1000;
    r.frame(t);
    check(r.tick(t, true, true) == RvcReturn::kNone, "rvc: nothing on the first visible tick");

    // the camera takes the screen: the phone stops sending. 8 s of camera, no frame.
    int hiddenAsks = 0;
    for (int i = 0; i < 80; ++i) {
        t += 100;
        if (r.tick(t, false, true) != RvcReturn::kNone)
            ++hiddenAsks;
    }
    check(hiddenAsks == 0, "rvc: no focus ping while the camera has the screen");

    // back to Android Auto, the phone stays silent
    const long long returned = t;
    RvcReturn::Action a = RvcReturn::kNone;
    long long nativeAt = -1, projectedAt = -1;
    int nNative = 0, nProjected = 0;
    while (t < returned + 20000) {
        t += 50;
        a = r.tick(t, true, true);
        if (a == RvcReturn::kFocusNative && nNative == 0) nativeAt = t;
        if (a == RvcReturn::kFocusNative) ++nNative;
        if (a == RvcReturn::kFocusProjected && nProjected == 0) projectedAt = t;
        if (a == RvcReturn::kFocusProjected) ++nProjected;
    }
    check(nNative == 3, "rvc: exactly maxAsks (3) key-frame asks while the phone stays silent");
    check(nativeAt >= returned + 500 && nativeAt <= returned + 800, "rvc: first ask after the return grace (~600 ms)");
    check(projectedAt > nativeAt && projectedAt - nativeAt <= 400, "rvc: PROJECTED follows the NATIVE (~300 ms)");
    check(nProjected == 3, "rvc: every ask gives the projection back");
    check(r.asks() == 3, "rvc: ask counter");
    check(r.gaveUp(), "rvc: episode used up its asks");
}

static void testRvcRecoversAfterOneAsk()
{
    using namespace nbt::aa;
    RvcReturn r;
    r.begin(0);
    long long t = 5000;
    r.frame(t);
    r.tick(t, true, true);
    // camera
    for (int i = 0; i < 30; ++i) { t += 100; r.tick(t, false, true); }
    // back, silent for 1 s, then the key frame arrives
    int natives = 0;
    for (int i = 0; i < 10; ++i) { t += 100; if (r.tick(t, true, true) == RvcReturn::kFocusNative) ++natives; }
    // the PROJECTED of that ask
    for (int i = 0; i < 10; ++i) { t += 50; r.tick(t, true, true); }
    check(natives == 1, "rvc: one ask is enough to start with");
    // the key frame comes, then streaming continues: no further ask
    int more = 0;
    for (int i = 0; i < 100; ++i) {
        t += 33;
        r.frame(t);
        if (r.tick(t, true, true) == RvcReturn::kFocusNative) ++more;
    }
    check(more == 0, "rvc: no further ask once the picture is back");
}

static void testRvcRollbackAndGuards()
{
    using namespace nbt::aa;
    // rollback flag: off = old behaviour (never an ask)
    RvcReturn r;
    r.configure(false);
    r.begin(0);
    long long t = 0;
    r.frame(t);
    int asks = 0;
    for (int i = 0; i < 300; ++i) {
        t += 100;
        if (r.tick(t, true, true) != RvcReturn::kNone) ++asks;
    }
    check(asks == 0, "rvc: switched off = never an ask");

    // session not active: no focus messages at all
    RvcReturn s;
    s.begin(0);
    long long u = 0;
    s.frame(u);
    int n = 0;
    for (int i = 0; i < 300; ++i) {
        u += 100;
        if (s.tick(u, true, false) != RvcReturn::kNone) ++n;
    }
    check(n == 0, "rvc: no ask without a running session");

    // a still Android Auto screen sends no pictures: the first visible period (session start) must never ask
    RvcReturn g;
    g.begin(0);
    int still = 0;
    long long v = 0;
    for (int i = 0; i < 600; ++i) { v += 100; if (g.tick(v, true, true) != RvcReturn::kNone) ++still; }
    check(still == 0, "rvc: a still screen in the first visible period never asks (60 s)");
    // a return inside the first 3 s of the session stays inside the start grace
    RvcReturn gr;
    gr.begin(0);
    long long w = 0;
    gr.frame(w);
    gr.tick(w, true, true);
    for (int i = 0; i < 5; ++i) { w += 100; gr.tick(w, false, true); }    // camera, 0.5 s in
    int early = 0;
    for (int i = 0; i < 10; ++i) { w += 100; if (gr.tick(w, true, true) != RvcReturn::kNone) ++early; }
    check(early == 0, "rvc: the session-start grace also holds after a very early return");

    // a fresh episode after the next camera trip: the ask budget is back
    RvcReturn e;
    e.begin(0);
    long long w2 = 0;
    e.frame(w2);
    e.tick(w2, true, true);                                    // the first visible period (session start)
    int total = 0;
    for (int episode = 0; episode < 2; ++episode) {
        for (int i = 0; i < 30; ++i) { w2 += 100; e.tick(w2, false, true); } // camera
        for (int i = 0; i < 200; ++i) { w2 += 50; if (e.tick(w2, true, true) == RvcReturn::kFocusNative) ++total; }
    }
    check(total == 6, "rvc: the ask budget is per return (3 per episode)");
}

static void testRvcStaticScreenAfterReturn()
{
    using namespace nbt::aa;
    RvcReturn r;
    r.begin(0);
    long long t = 0;
    r.frame(t);
    // first visible period: still screen, no frame for 30 s -> nothing
    for (int i = 0; i < 300; ++i) { t += 100; if (r.tick(t, true, true) != RvcReturn::kNone) { check(false, "rvc: no ask on a still first screen"); break; } }
    // a page change (MEDIA, camera, ...) and back: now the silence is suspicious, but a still screen is bounded to 3 asks
    for (int i = 0; i < 10; ++i) { t += 100; r.tick(t, false, true); }
    int asks = 0;
    for (int i = 0; i < 600; ++i) { t += 100; if (r.tick(t, true, true) == RvcReturn::kFocusNative) ++asks; }
    check(asks == 3, "rvc: after a return a still screen is asked for at most 3 times, then left alone");
}

static void testRvcAgedSessionAsks()
{
    using namespace nbt::aa;
    // a return well after the session start (the normal case: driving, camera, back) asks after the start grace
    RvcReturn r;
    r.begin(0);
    long long t = 60000;
    r.frame(t);
    r.tick(t, true, true);
    for (int i = 0; i < 10; ++i) { t += 100; r.tick(t, false, true); }   // camera
    int natives = 0;
    for (int i = 0; i < 100; ++i) { t += 50; if (r.tick(t, true, true) == RvcReturn::kFocusNative) ++natives; }
    check(natives >= 1, "rvc: a return during a drive asks for a key frame");
}

int main()
{
    testRvcNormalStream();
    testRvcStaticScreenAfterReturn();
    testRvcAgedSessionAsks();
    testRvcReturnAsksKeyFrame();
    testRvcRecoversAfterOneAsk();
    testRvcRollbackAndGuards();

    printf("A2 rvc_return: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
