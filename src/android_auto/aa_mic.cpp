// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 NBT-Project
// Car microphone -> Android Auto, capture thread (REQ-091 B9). See aa_mic.h.
//
// The A2I protocol here is the one nbt_carplay proved on this head unit: A2I_Client_Open(&h, &cfg) with direction 1,
// Start, then GetNotification (0 = a buffer is filled) and GetBuffer; Stop + Close at the end. The struct and the
// loader are taken from src/carplay/cp_a2i.h / cp_audio.c (GPL-3.0, Copyright (C) 2026 Valentin Radu).
#include "aa_mic.h"
#include "aa_mic_pcm.hpp"
#include "../carplay/cp_a2i.h"
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

namespace aa_mic {

namespace {

const char* const kFlag = "/fs/ram3/nbt-aa-mic";

int loadA2I(struct a2i* a) {
    void* lib = dlopen("/opt/sys/lib/liba2i_client.so", RTLD_NOW);
    if (!lib)
        lib = dlopen("liba2i_client.so", RTLD_NOW);
    if (!lib)
        return -1;
    a->open = (int (*)(void**, const struct a2i_config*))dlsym(lib, "A2I_Client_Open");
    a->close = (int (*)(void**))dlsym(lib, "A2I_Client_Close");
    a->start = (int (*)(void*))dlsym(lib, "A2I_Client_Start");
    a->stop = (int (*)(void*))dlsym(lib, "A2I_Client_Stop");
    a->notification = (int (*)(void*))dlsym(lib, "A2I_Client_GetNotification");
    a->buffer = (int (*)(void*, void**, size_t*))dlsym(lib, "A2I_Client_GetBuffer");
    a->write = (int (*)(void*, const void*, size_t, uint32_t))dlsym(lib, "A2I_Client_Out_Write");
    a->error = (const char* (*)(int))dlsym(lib, "A2I_Client_GetErrorDescription");
    return a->open && a->close && a->start && a->stop && a->notification && a->buffer ? 0 : -1;
}

void touch(const char* path) {
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0)
        close(fd);
}

void sleepMs(unsigned ms) {
    struct timespec t;
    t.tv_sec = ms / 1000;
    t.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&t, 0);
}

struct Try {
    const char* endpoint;
    unsigned rate;
    unsigned channels;
    unsigned buffer_bytes;
};

// env override, else the two endpoints above in order
int attempts(Try* out, int max) {
    const char* ep = getenv("NBT_AA_MIC_ENDPOINT");
    int n = 0;
    if (ep && *ep) {
        out[n].endpoint = ep;
        out[n].rate = getenv("NBT_AA_MIC_RATE") ? (unsigned)atoi(getenv("NBT_AA_MIC_RATE")) : 22050;
        out[n].channels = getenv("NBT_AA_MIC_CHANNELS") ? (unsigned)atoi(getenv("NBT_AA_MIC_CHANNELS")) : 4;
        out[n].buffer_bytes = out[n].channels > 1 ? 2048 : 512;
        return 1;
    }
    if (n < max) {
        out[n].endpoint = "/output_mono_AirPlayUL";
        out[n].rate = 16000;
        out[n].channels = 1;
        out[n].buffer_bytes = 512;
        ++n;
    }
    if (n < max) {
        out[n].endpoint = "/output_multich_0";
        out[n].rate = 22050;
        out[n].channels = 4;
        out[n].buffer_bytes = 2048;
        ++n;
    }
    return n;
}

} // namespace

struct Capture::State_ {
    Sink sink;
    void* user;
    State state;
    void* stateUser;
    pthread_t thread;
    volatile int stop;
    unsigned long long bytes;
    struct a2i a;
    void* handle;
    Try used;
};

Capture::Capture() : s_(new State_), running_(0), started_(0) {
    s_->sink = 0;
    s_->user = 0;
    s_->state = 0;
    s_->stateUser = 0;
    s_->stop = 0;
    s_->bytes = 0;
    s_->handle = 0;
    s_->used.endpoint = 0;
    s_->used.rate = 0;
    s_->used.channels = 0;
    s_->used.buffer_bytes = 0;
    memset(&s_->a, 0, sizeof(s_->a));
}

Capture::~Capture() {
    stop();
    delete s_;
    s_ = 0;
}

void Capture::loop() {
    State_* st = s_;
    short* pcm = (short*)malloc(32000 * 2);       // 1 s of output at most per pass
    unsigned char* out = (unsigned char*)malloc(32000 * 4);
    bool reported = false;
    if (loadA2I(&st->a)) {
        printf("[Mic] %s not usable (no A2I library)\n", "/opt/sys/lib/liba2i_client.so");
        if (st->state)
            st->state(false, "no-library", st->stateUser);
        goto done;
    }
    {
        Try tries[2];
        const int n = attempts(tries, 2);
        for (int i = 0; i < n && !st->handle; ++i) {
            struct a2i_config c;
            memset(&c, 0, sizeof(c));
            c.magic = 0x02000000;
            c.direction = 1;
            c.one = 1;
            c.buffers = 8;
            c.buffer_bytes = tries[i].buffer_bytes;
            c.channels = tries[i].channels;
            c.bytes_per_sample = 2;
            c.rate = tries[i].rate;
            c.endpoint = tries[i].endpoint;
            c.interleaved = tries[i].channels > 1;
            c.cookie = 0x0ABABABA;   /* factory value; cp_mic opens the microphone bus with it */
            c.timeout_ms = 2000;
            void* h = 0;
            int r = st->a.open(&h, &c);
            if (r || !h) {
                printf("[Mic] %s: open failed (%d)\n", tries[i].endpoint, r);
                continue;
            }
            if (st->a.start(h)) {
                printf("[Mic] %s: start failed\n", tries[i].endpoint);
                st->a.close(&h);
                continue;
            }
            st->handle = h;
            st->used = tries[i];
        }
    }
    if (!st->handle) {
        printf("[Mic] no microphone endpoint could be opened\n");
        if (st->state)
            st->state(false, "no-endpoint", st->stateUser);
        goto done;
    }
    if (st->stop) {           // the phone closed the microphone while the endpoint was being opened
        if (st->state)
            st->state(false, "cancelled", st->stateUser);
        goto done;
    }
    if (pcm && out) {
        const int gain = getenv("NBT_AA_MIC_GAIN") ? atoi(getenv("NBT_AA_MIC_GAIN")) : 4;
        Converter conv(st->used.rate, st->used.channels, 16000, gain);
        printf("[Mic] %s %u Hz %u ch -> 16000 Hz mono, gain %d\n", st->used.endpoint, st->used.rate,
               st->used.channels, gain);
        touch(kFlag);
        reported = true;
        if (st->state)
            st->state(true, st->used.endpoint, st->stateUser);
        unsigned long silentRuns = 0;
        while (!st->stop) {
            void* buf = 0;
            size_t size = 0;
            if (st->a.notification(st->handle)) {
                sleepMs(1);
                continue;
            }
            if (st->a.buffer(st->handle, &buf, &size) || !buf || !size)
                continue;
            const size_t frames = size / (2 * (st->used.channels > 1 ? st->used.channels : 1));
            const size_t nn = conv.feed((const short*)buf, frames, pcm, 32000);
            if (!nn)
                continue;
            if (Converter::silent(pcm, nn)) {
                if (!silentRuns)
                    printf("[Mic] uplink is silent (wrong endpoint or the microphone is muted?)\n");
                ++silentRuns;
            } else {
                silentRuns = 0;
            }
            for (size_t i = 0; i < nn; ++i) {
                out[i * 2] = (unsigned char)(pcm[i] & 0xff);
                out[i * 2 + 1] = (unsigned char)((pcm[i] >> 8) & 0xff);
            }
            st->bytes += nn * 2;
            if (st->sink)
                st->sink(out, nn * 2, st->user);
        }
        printf("[Mic] closed after %llu bytes\n", st->bytes);
    }
done:
    if (st->a.stop && st->handle)
        st->a.stop(st->handle);
    if (st->a.close && st->handle)
        st->a.close(&st->handle);
    st->handle = 0;
    if (reported)
        unlink(kFlag);
    running_ = 0;
    free(pcm);
    free(out);
}

void* Capture::threadStub(void* self) {
    static_cast<Capture*>(self)->loop();
    return 0;
}

bool Capture::start(Sink sink, void* user, State state, void* stateUser) {
    if (running_)
        return true;
    s_->sink = sink;
    s_->user = user;
    s_->state = state;
    s_->stateUser = stateUser;
    s_->stop = 0;
    s_->bytes = 0;
    running_ = 1;
    if (pthread_create(&s_->thread, 0, threadStub, this)) {
        running_ = 0;
        return false;
    }
    started_ = 1;
    return true;
}

void Capture::stop() {
    if (!started_)
        return;
    s_->stop = 1;
    pthread_join(s_->thread, 0);
    started_ = 0;
    running_ = 0;
}

} // namespace aa_mic
