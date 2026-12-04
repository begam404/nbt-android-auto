// Host tests for REQ-091 B7: hold_policy (what the page does when iDrive leaves its hold state, and the safety net's
// retries). Build and run on any PC:
//   sh tests/host/run.sh     (g++ / clang++ / zig c++, no QNX, no head unit)
// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/idrive/hold_policy.hpp"

#include <stdio.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void testFocusLost()
{
    hold_policy::State s;
    // Android Auto runs, the split screen took the focus: back at once
    CHECK(hold_policy::on_focus_lost(s, true, true, false, false, 1000, 700, 40) == hold_policy::kReHold);
    CHECK(s.reholds == 1);
    // too soon: wait, the caller looks again
    CHECK(hold_policy::on_focus_lost(s, true, true, false, false, 1200, 700, 40) == hold_policy::kNone);
    // the gap is over
    CHECK(hold_policy::on_focus_lost(s, true, true, false, false, 1800, 700, 40) == hold_policy::kReHold);
    CHECK(s.reholds == 2);
    // the entry page (BACK climbed out): same
    CHECK(hold_policy::on_focus_lost(s, true, false, true, false, 3000, 700, 40) == hold_policy::kReHold);
    // a popup on screen: same
    CHECK(hold_policy::on_focus_lost(s, true, true, false, false, 4000, 700, 40) == hold_policy::kReHold);
    // the driver pressed MENU: iDrive, always
    CHECK(hold_policy::on_focus_lost(s, true, true, true, true, 5000, 700, 40) == hold_policy::kHide);
    // Android Auto does not run: nothing to keep in front
    CHECK(hold_policy::on_focus_lost(s, false, false, false, false, 5000, 700, 40) == hold_policy::kHide);
    // the driver is on an iDrive page of its own (no hold state, no entry page): leave it to iDrive
    CHECK(hold_policy::on_focus_lost(s, true, false, false, false, 6000, 700, 40) == hold_policy::kHide);
}

static void testGuard()
{
    hold_policy::State s;
    long long t = 1000;
    int reholds = 0;
    for (int i = 0; i < 60; ++i) {
        if (hold_policy::on_focus_lost(s, true, true, false, false, t, 0, 5) == hold_policy::kReHold)
            ++reholds;
        t += 100;
    }
    CHECK(reholds == 5);            // the guard stops after 5 in the minute
    CHECK(hold_policy::on_focus_lost(s, true, true, false, false, t, 0, 5) == hold_policy::kHide);
    // the next minute starts clean
    t += 60000;
    CHECK(hold_policy::on_focus_lost(s, true, true, false, false, t, 0, 5) == hold_policy::kReHold);
    CHECK(s.reholds == 1);
}

static void testSafetyNet()
{
    hold_policy::State s;
    // a hold got the focus: failures are forgotten
    s.failures = 2;
    hold_policy::on_hold_focused(s);
    CHECK(s.failures == 0);
    // first failure: try again instead of hiding
    CHECK(hold_policy::on_verify_failed(s, true, 1000, 400, 3) == hold_policy::kReHold);
    CHECK(s.failures == 1);
    // too soon to retry: the next check does, and it is no failure
    CHECK(hold_policy::on_verify_failed(s, true, 1100, 400, 3) == hold_policy::kNone);
    CHECK(s.failures == 1);
    CHECK(hold_policy::on_verify_failed(s, true, 1500, 400, 3) == hold_policy::kReHold);
    CHECK(s.failures == 2);
    // third failure: hide - the driver can at least see what iDrive does
    CHECK(hold_policy::on_verify_failed(s, true, 2000, 400, 3) == hold_policy::kHide);
    CHECK(s.failures == 3);
    // Android Auto ended: hide at once, no retry
    hold_policy::reset(s);
    CHECK(hold_policy::on_verify_failed(s, false, 3000, 400, 3) == hold_policy::kHide);
}

static void testLeaveKey()
{
    hold_policy::State s;
    s.failures = 2;
    s.reholds = 7;
    s.window_ms = 500;
    s.last_ms = 900;
    CHECK(hold_policy::on_leave_key(s) == hold_policy::kHide);
    CHECK(s.failures == 0 && s.reholds == 0 && s.window_ms == 0 && s.last_ms == -1);
}

int main()
{
    testFocusLost();
    testGuard();
    testSafetyNet();
    testLeaveKey();
    printf("B7 hold policy: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
