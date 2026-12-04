// hold_policy - what the Android Auto page does when iDrive leaves its hold state (REQ-091 B7).
// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 NBT-Project
//
// nbt_knob only ever receives COPIES of the controller's messages; the HMI gets every turn and press as well, by design.
// The page cannot stop that. What it can do is keep iDrive on its inert hold state (states 13..20) so the turns and
// presses have nowhere to land: every hold state has nothing selectable, and the plugin sends one focus event to get
// back there. Until REQ-091 B7 the page gave the split screen 1.5 s between re-holds, hid the picture after the safety
// net ran out, and did nothing at all when a popup or the entry page had the focus - so a turn while the split screen
// was up tuned the radio behind Android Auto, and a hidden picture still left the turns on the page underneath.
//
// This policy keeps the coping in one place, host-tested (tests/host/b7_hold_test.cpp):
//   - a hold state that lost the focus while Android Auto runs: re-hold as soon as the minimum gap allows, whatever took
//     the focus (split screen, popup, entry page, a BACK that climbed a level);
//   - the rate limits stay (the HMI stops honouring a flood of focus events: valinet's car 2026-11-18, "FocusEvent
//     counter > 10"); the page has its own event pool and a 40/min guard that the caller applies;
//   - the safety net retries instead of hiding: with Android Auto running the picture stays and the page tries again up
//     to max_retries; only then - or when Android Auto does not run - the picture is hidden, which is the state the
//     driver can at least see and leave;
//   - MENU / MEDIA / ... (the knob's leave key) always means hide: the driver asked for iDrive.
#ifndef IDRIVE_HOLD_POLICY_HPP
#define IDRIVE_HOLD_POLICY_HPP

namespace hold_policy {

enum Action { kNone = 0, kReHold = 1, kHide = 2 };

struct State {
    int failures;            // consecutive safety-net failures since the last hold state had the focus
    int reholds;            // re-holds in the current window (the caller's 40/min guard is separate)
    long long window_ms;    // start of the current window
    long long last_ms;      // when the last re-hold was asked for (-1: none yet)
    State() : failures(0), reholds(0), window_ms(0), last_ms(-1) {}
};

inline void reset(State& s)
{
    s.failures = 0;
    s.reholds = 0;
    s.window_ms = 0;
    s.last_ms = -1;
}

// A hold state got the focus: the page is where it should be
inline void on_hold_focused(State& s)
{
    s.failures = 0;
}

// "The hold state lost the focus (or the page is on the entry page while Android Auto runs)."
// running: the AA session runs; hold_visible: a hold state is still on screen (split screen/popup);
// entry_focused: our page 10 has the focus; leave_key: nbt_knob reported a hard key that stays with iDrive;
// min_gap_ms: shortest spacing of re-holds; max_per_window: the guard.
inline Action on_focus_lost(State& s, bool running, bool hold_visible, bool entry_focused, bool leave_key,
                            long long now, long long min_gap_ms, int max_per_window)
{
    if (leave_key)
        return kHide;
    if (!running)
        return kHide;                 // nothing to keep in front
    if (!hold_visible && !entry_focused)
        return kHide;                 // iDrive is on another page of its own (MENU was not the way here): leave it
    if (!s.window_ms || now - s.window_ms >= 60000) {
        s.window_ms = now ? now : 1;
        s.reholds = 0;
    }
    if (s.reholds >= max_per_window)
        return kHide;                 // too many fights already: show iDrive, the driver can see it
    if (s.last_ms >= 0 && now - s.last_ms < min_gap_ms)
        return kNone;                 // too soon: the caller looks again in a moment
    ++s.reholds;
    s.last_ms = now;
    return kReHold;
}

// The safety net: a re-hold was sent and no hold state has the focus after the wait.
// running: the session still runs; max_retries: how often to try before the picture goes.
inline Action on_verify_failed(State& s, bool running, long long now, long long min_gap_ms, int max_retries)
{
    if (!running)
        return kHide;
    if (s.last_ms >= 0 && now - s.last_ms < min_gap_ms)
        return kNone;                 // too soon: not a failure, the next check will try
    ++s.failures;
    if (s.failures >= max_retries)
        return kHide;
    ++s.reholds;
    s.last_ms = now;
    return kReHold;
}

// "The driver pressed a key that stays with iDrive": forget the fight, the next entry decides again
inline Action on_leave_key(State& s)
{
    reset(s);
    return kHide;
}

} // namespace hold_policy

#endif
