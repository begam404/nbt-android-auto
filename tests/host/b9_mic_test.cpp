// SPDX-License-Identifier: GPL-3.0-only
// Host test of REQ-091 B9: the car microphone's conversion to what the Android Auto session sends.
#include "../../src/android_auto/aa_mic.h"
#include "../../src/android_auto/aa_mic_pcm.hpp"
#include <stdio.h>

static int g_checks, g_failed;

static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failed;
        printf("FAIL %s\n", what);
    }
}

static void test_rate(unsigned in_rate, unsigned in_ch, size_t frames, size_t want_tolerance) {
    static short in[8000 * 4];
    static short out[8000 * 2];
    for (size_t i = 0; i < frames * in_ch; ++i)
        in[i] = 1000;
    aa_mic::Converter c(in_rate, in_ch, 16000, 1);
    const size_t n = c.feed(in, frames, out, sizeof(out) / sizeof(out[0]));
    const size_t want = (size_t)((unsigned long long)frames * 16000 / in_rate);
    const long diff = (long)n - (long)want;
    char buf[128];
    snprintf(buf, sizeof(buf), "%u Hz %u ch: %zu frames -> %zu samples (want %zu)", in_rate, in_ch, frames, n, want);
    check(diff >= -1 && diff <= (long)want_tolerance + (long)in_ch, buf);
    bool dc = true;
    for (size_t i = 0; i < n; ++i)
        if (out[i] < 999 || out[i] > 1001)
            dc = false;
    check(dc, "a constant input stays constant");
}

int main() {
    using namespace aa_mic;

    // rate conversion: the count follows the rates (linear interpolation, at most one sample off per pass)
    test_rate(22050, 4, 2205, 2);   // 0.1 s -> 1600
    test_rate(22050, 1, 4410, 2);   // 0.2 s -> 3200
    test_rate(16000, 1, 1600, 1);   // the echo-cancelled uplink: 1:1

    // two channels are averaged ((1000 + 3000) / 2 = 2000), extra channels are ignored
    {
        short in[2 * 4] = {1000, 3000, -9999, -9999, 1000, 3000, -9999, -9999};
        short out[8];
        Converter c(16000, 4, 16000, 1);
        const size_t n = c.feed(in, 2, out, 8);
        check(n == 2 && out[0] == 2000 && out[1] == 2000, "channels 0/1 averaged, channels 2/3 ignored");
    }
    // mono input: 1:1, one input frame of delay (the interpolation runs from the previous frame to the current one)
    {
        short in[3] = {-1234, 1234, 4321};
        short out[4];
        Converter c(16000, 1, 16000, 1);
        const size_t n = c.feed(in, 3, out, 4);
        check(n == 3 && out[0] == -1234 && out[1] == -1234 && out[2] == 1234,
              "mono passes through with one frame of delay");
    }
    // gain clips instead of wrapping
    check(gainValue(20000, 4) == 32767, "gain clips high");
    check(gainValue(-20000, 4) == -32768, "gain clips low");
    check(gainValue(1000, 4) == 4000, "gain multiplies");
    check(gainValue(0, 4) == 0, "gain keeps zero");
    // gain=0 falls back to 1 (a muted microphone would be a silent uplink nobody notices)
    {
        short in[1] = {1000};
        short out[4];
        Converter c(16000, 1, 16000, 0);
        c.feed(in, 1, out, 4);
        check(out[0] == 1000, "gain 0 is taken as 1");
    }
    // a small output buffer never overruns and the rest comes on the next pass
    {
        static short in[1000];
        static short out[3];
        for (int i = 0; i < 1000; ++i)
            in[i] = 500;
        Converter c(16000, 1, 16000, 1);
        size_t total = 0;
        for (int pass = 0; pass < 1200; ++pass) {
            const size_t n = c.feed(in + total, 1, out, 3);
            total += n;
            if (total >= 1000)
                break;
        }
        check(total == 1000, "a one-sample output buffer still yields every sample");
    }
    // silence detection
    {
        short quiet[8] = {0};
        short loud[8] = {0, 0, 0, 7, 0, 0, 0, 0};
        check(Converter::silent(quiet, 8), "zeros are silent");
        check(!Converter::silent(loud, 8), "one sample is not silent");
        check(Converter::silent(0, 0), "no samples is silent");
    }
    // enabled(): NBT_AA_MIC values and the rollback file
    check(enabled(NULL, false), "unset: on");
    check(enabled("1", false), "1: on");
    check(enabled("on", false), "on: on");
    check(!enabled("0", false), "0: off");
    check(!enabled("off", false), "off: off");
    check(!enabled("no", false), "no: off");
    check(!enabled("false", false), "false: off");
    check(!enabled(NULL, true), "mic.off: off even when unset");
    check(!enabled("1", true), "mic.off wins over NBT_AA_MIC=1");

    if (g_failed) {
        printf("B9 microphone: %d checks, %d failed\n", g_checks, g_failed);
        return 1;
    }
    printf("B9 microphone: %d checks, 0 failed\n", g_checks);
    return 0;
}
