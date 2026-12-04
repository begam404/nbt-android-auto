// rvc_return - Android Auto's picture back after the reversing camera (REQ-091 A2).
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
//
// What happens today (upstream issues #42 / #55 / #67, PR #47 for CarPlay): the reversing camera takes the screen, the
// Android Auto page is hidden (/fs/ram3/nbt-aa-hidden exists) and the phone gets VIDEO_FOCUS_NATIVE, so it stops sending
// pictures. When the camera goes away the page comes back, but nothing asks the phone for a fresh key frame: a silent
// stream is only noticed by the decoder-restart path (aa_video_capture's queue.resync, which ends the session after
// 25 s). PR #47 fixed exactly this for CarPlay with "3 s without a frame -> ask for a key frame"; the Android Auto side
// had no such timer.
//
// Android Auto sends no pictures while its screen is still (the decoder's decoder.repeat re-presents the last one), so
// "no frame for 3 s" alone would ask all the time. The timer therefore only runs in the episode after the Android Auto
// page comes BACK from somewhere (the camera, another iDrive page): there the silence is a lost focus, not a still
// screen, and that is the case issues #42/#55/#67 are about.
//
// This is that timer, as a small state machine without any session/time dependency, so tests/host can run it:
//   - frames arrive (frame() on every picture) and the page is visible -> nothing
//   - the page returns from the camera and no picture follows within the grace period -> ask
//   - still nothing -> ask again every retryMs, at most maxAsks times (a quiet camera screen must not be disturbed)
//   - an "ask" is the Android Auto way of requesting a key frame: VIDEO_FOCUS_NATIVE, then PROJECTED again after
//     nativeMs (the phone sends an IDR picture when it gets the projection back)
//   - it never ends the session, never restarts the decoder and never touches a stream: the head unit accepts only one
//     car stream per boot, a second one took it down (PR #70, issue #57)
//
// Rollback: disabled (NBT_AA_RVC_RETURN=0 or rvc-return.off in the runtime folder) = the old behaviour, byte for byte.
#ifndef NBT_AA_RVC_RETURN_HPP
#define NBT_AA_RVC_RETURN_HPP

namespace nbt {
namespace aa {

class RvcReturn {
public:
    enum Action {
        kNone = 0,
        kFocusNative,    // send VIDEO_FOCUS_NATIVE now (the phone pauses / prepares a key frame)
        kFocusProjected  // send VIDEO_FOCUS_PROJECTED again (the phone sends the key frame)
    };

    RvcReturn()
        : enabled_(true), startGraceMs_(3000), afterReturnMs_(600), stallMs_(3000), retryMs_(3000), maxAsks_(3),
          nativeMs_(300), began_(0), started_(false), lastFrame_(-1), pageVisible_(false), everVisible_(false),
          armed_(false), returnedAt_(-1), nextAskAt_(0), projectAt_(-1), asks_(0), totalAsks_(0)
    {
    }

    void configure(bool enabled) { enabled_ = enabled; }
    // Timings in ms; 0 keeps the current value.
    void timing(long long startGraceMs, long long afterReturnMs, long long stallMs, long long retryMs, int maxAsks,
                long long nativeMs)
    {
        if (startGraceMs > 0) startGraceMs_ = startGraceMs;
        if (afterReturnMs >= 0) afterReturnMs_ = afterReturnMs;
        if (stallMs > 0) stallMs_ = stallMs;
        if (retryMs > 0) retryMs_ = retryMs;
        if (maxAsks > 0) maxAsks_ = (unsigned)maxAsks;
        if (nativeMs > 0) nativeMs_ = nativeMs;
    }
    bool enabled() const { return enabled_; }

    // the session is up: nothing is asked for the first startGraceMs (the session start brings its own key frame)
    void begin(long long now)
    {
        began_ = now;
        started_ = true;
        lastFrame_ = now;
        pageVisible_ = false;
        everVisible_ = false;
        armed_ = false;
        returnedAt_ = -1;
        nextAskAt_ = 0;
        projectAt_ = -1;
        asks_ = 0;
    }

    // one H.264 access unit (a picture) arrived from the phone
    void frame(long long now) { lastFrame_ = now; }

    Action tick(long long now, bool pageVisible, bool sessionActive)
    {
        if (!pageVisible) {
            // the camera (or another iDrive page) has the screen: stay quiet, and give the next return a fresh budget
            pageVisible_ = false;
            armed_ = false;
            returnedAt_ = -1;
            return kNone;
        }
        if (!pageVisible_) {
            pageVisible_ = true;
            // only a return arms the timer: during the first visible period (session start, still screen) AA may stay
            // silent for as long as it likes
            if (everVisible_) {
                armed_ = true;
                returnedAt_ = now;
                nextAskAt_ = now;
                asks_ = 0;
            }
            everVisible_ = true;
            if (lastFrame_ < 0)
                lastFrame_ = now;
        }
        // the pending PROJECTED of an ask goes out even when the feature was switched off meanwhile
        if (projectAt_ >= 0 && now >= projectAt_) {
            projectAt_ = -1;
            return kFocusProjected;
        }
        if (!enabled_ || !sessionActive || !armed_)
            return kNone;
        if (started_ && now - began_ < startGraceMs_)
            return kNone;
        if (returnedAt_ >= 0 && now - returnedAt_ < afterReturnMs_)
            return kNone;
        if (lastFrame_ >= 0 && now - lastFrame_ < stallMs_)
            return kNone;
        if (asks_ >= maxAsks_)
            return kNone; // gave up asking; the session stays up (no session end, no decoder restart)
        if (now < nextAskAt_)
            return kNone;
        ++asks_;
        ++totalAsks_;
        nextAskAt_ = now + retryMs_;
        projectAt_ = now + nativeMs_;
        return kFocusNative;
    }

    unsigned asks() const { return totalAsks_; }        // asks since begin(), for the log
    unsigned asksInEpisode() const { return asks_; }    // asks since the page last came back
    bool gaveUp() const { return asks_ >= maxAsks_; }   // the episode used up its asks

private:
    bool enabled_;
    long long startGraceMs_, afterReturnMs_, stallMs_, retryMs_;
    unsigned maxAsks_;
    long long nativeMs_;
    long long began_;
    bool started_;
    long long lastFrame_;
    bool pageVisible_;
    bool everVisible_;
    bool armed_;
    long long returnedAt_;
    long long nextAskAt_;
    long long projectAt_;
    unsigned asks_;
    unsigned totalAsks_;
};

} // namespace aa
} // namespace nbt

#endif
