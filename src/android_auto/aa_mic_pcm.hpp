// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 NBT-Project
//
// Car microphone -> Android Auto (Assistant, voice search): the PCM conversion (REQ-091 B9).
//
// The NBT's microphone bus is A2I /output_multich_0 at 22050 Hz with four channels (the way nbt_carplay takes it,
// docs/CARPLAY.md). The Android Auto session wants 16 kHz mono S16LE (nbt::AASession::postMicData). This class does
// the average of the first two channels, the resampling (linear, no libm) and the gain, in one pass and without QNX:
// built and tested on a PC (tests/host/b9_mic_test.cpp).
//
// The echo-cancelled uplink /output_mono_AirPlayUL (16 kHz mono, the factory CarPlay Siri path) needs no conversion;
// the capture picks whichever endpoint opens and configures this class for it.
#ifndef NBT_AA_MIC_PCM_HPP
#define NBT_AA_MIC_PCM_HPP

#include <stddef.h>

namespace aa_mic {

inline int gainValue(int v, int gain) {
    long x = (long)v * gain;
    if (x > 32767)
        return 32767;
    if (x < -32768)
        return -32768;
    return (int)x;
}

class Converter {
public:
    Converter(unsigned in_rate, unsigned in_channels, unsigned out_rate, int gain)
        : in_rate_(in_rate ? in_rate : 22050), in_ch_(in_channels ? in_channels : 1),
          out_rate_(out_rate ? out_rate : 16000), gain_(gain > 0 ? gain : 1), prev_(0), pos_(0), primed_(false) {}

    // Feeds frames of interleaved S16 input; writes up to out_cap samples and returns how many were written.
    size_t feed(const short* in, size_t frames, short* out, size_t out_cap) {
        size_t n = 0;
        for (size_t f = 0; f < frames; ++f) {
            const short* s = in + f * in_ch_;
            const int cur = in_ch_ > 1 ? ((int)s[0] + (int)s[1]) / 2 : (int)s[0];
            if (!primed_) {   // start at the first sample, not at zero (the first picture of a step)
                prev_ = cur;
                primed_ = true;
            }
            while (pos_ < out_rate_ && n < out_cap) {
                const int v = prev_ + (int)(((long long)(cur - prev_) * (long long)pos_) / (long long)out_rate_);
                out[n++] = (short)gainValue(v, gain_);
                pos_ += in_rate_;
            }
            if (pos_ >= out_rate_)
                pos_ -= out_rate_;
            prev_ = cur;
        }
        return n;
    }

    // All samples zero: a silent uplink (wrong endpoint, muted microphone) - worth a log line, not an error.
    static bool silent(const short* pcm, size_t samples) {
        for (size_t i = 0; i < samples; ++i)
            if (pcm[i])
                return false;
        return true;
    }

    unsigned outRate() const { return out_rate_; }

private:
    unsigned in_rate_, in_ch_, out_rate_;
    int gain_;
    int prev_;
    unsigned pos_;
    bool primed_;
};

} // namespace aa_mic

#endif // NBT_AA_MIC_PCM_HPP
