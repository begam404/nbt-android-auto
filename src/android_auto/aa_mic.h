// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 NBT-Project
//
// Car microphone -> Android Auto: the capture side (REQ-091 B9).
//
// The Android Auto session (nbt::AASession, NBT-AAD core) has the phone-facing half already: channel 14, the phone's
// AVInputOpenRequest, nbt::AASession::postMicData() and the echo-cancelled uplink. What was missing in this project
// was the car side: nothing ever opened the NBT's microphone bus, so the phone's request was answered and then no
// audio followed (docs/AA-VOICE.md).
//
// This class opens the A2I microphone and hands 16 kHz mono S16LE to a sink (aa_mic_pcm.hpp does the conversion).
// Two endpoints are tried, in this order:
//   1. /output_mono_AirPlayUL  16 kHz mono - the factory echo-cancelled uplink (the CarPlay Siri path)
//   2. /output_multich_0       22050 Hz 4 ch - the plain NBT microphone bus (nbt_carplay takes it this way)
// NBT_AA_MIC_ENDPOINT / NBT_AA_MIC_RATE / NBT_AA_MIC_CHANNELS / NBT_AA_MIC_GAIN (default 4) override them.
//
// start() only starts a thread: the session thread (which sees the phone's request) must never wait for the audio
// manager. The thread opens the endpoint and reports through State (ok/why) from there. stop() is safe at any time;
// a stop that arrives while the endpoint is still being opened wins (the capture closes again at once).
//
// /fs/ram3/nbt-aa-mic exists while the capture runs (a car test reads it; the CarPlay microphone uses the same file
// name for the same purpose). Off: NBT_AA_MIC=0 or /var/opt/hmi/data/rw/NbtAndroidAutoRT/mic.off.
//
// The A2I library is the one of the head unit (/opt/sys/lib/liba2i_client.so), loaded at run time; the struct and the
// loader come from src/carplay/cp_a2i.h (GPL-3.0, Valentin Radu), which nbt_carplay uses as well.
#ifndef NBT_AA_MIC_H
#define NBT_AA_MIC_H

#include <stddef.h>
#include <string.h>

namespace aa_mic {

// 16 kHz mono S16LE, called on the capture thread
typedef void (*Sink)(const unsigned char* pcm, size_t bytes, void* user);

// Result of a start: ok, and the endpoint or the reason as text (points at a constant; called on the capture thread)
typedef void (*State)(bool ok, const char* why, void* user);

// NBT_AA_MIC (unset stays on) and no mic.off file. Pure: host-tested with the conversion.
inline bool enabled(const char* env_value, bool off_file) {
    if (off_file)
        return false;
    if (env_value && (!strcmp(env_value, "0") || !strcmp(env_value, "off") || !strcmp(env_value, "no") ||
                      !strcmp(env_value, "false")))
        return false;
    return true;
}

class Capture {
public:
    Capture();
    ~Capture();

    // Starts the capture thread; false only when no thread could be started. The result of opening the endpoint comes
    // through State, from the capture thread.
    bool start(Sink sink, void* user, State state, void* stateUser);
    void stop();
    bool running() const { return running_ != 0; }

private:
    Capture(const Capture&);
    Capture& operator=(const Capture&);

    static void* threadStub(void* self);
    void loop();

    struct State_;
    State_* s_;
    volatile int running_;   // the capture loop runs
    int started_;            // the thread exists (joined by stop())

};

} // namespace aa_mic

#endif // NBT_AA_MIC_H
