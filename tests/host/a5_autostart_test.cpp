// Host tests for REQ-091 A5: autostart (native_service writes the HMI request itself when a phone is on USB; the page
// puts iDrive on its hold state after the HMI is up; the delay and the retry cap). Build and run on any PC:
//   sh tests/host/run.sh     (g++ / clang++ / zig c++, no QNX, no head unit)
// SPDX-License-Identifier: GPL-3.0-only
#include "../../src/android_auto/autostart.h"

#include <stdio.h>

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond) do { ++g_checks; if (!(cond)) { ++g_failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static void testRequest()
{
    // gate on, autostart on, a phone, no request yet: the service writes it
    CHECK(autostart_should_request(1, 1, 0, 1) == 1);
    // no phone: wait (the service retries once per second)
    CHECK(autostart_should_request(1, 1, 0, 0) == 0);
    // the page already asked: nothing to do
    CHECK(autostart_should_request(1, 1, 1, 1) == 0);
    // autostart.off / no gate.mode: exactly the old behaviour
    CHECK(autostart_should_request(0, 1, 0, 1) == 0);
    CHECK(autostart_should_request(1, 0, 0, 1) == 0);
    CHECK(autostart_should_request(1, 1, 0, 2) == 1);   // PHONE_ACCESSORY (2) counts as found
}

static void testBootHold()
{
    // first attempt: a phone, nothing in front, the driver did not touch the page
    CHECK(autostart_boot_hold_attempt(0, 3, 1, 0, 0) == 1);
    CHECK(autostart_boot_hold_attempt(2, 3, 1, 0, 0) == 1);
    // the cap
    CHECK(autostart_boot_hold_attempt(3, 3, 1, 0, 0) == 0);
    CHECK(autostart_boot_hold_attempt(9, 3, 1, 0, 0) == 0);
    // no phone yet
    CHECK(autostart_boot_hold_attempt(0, 3, 0, 0, 0) == 0);
    // already in front: no event
    CHECK(autostart_boot_hold_attempt(0, 3, 1, 1, 0) == 0);
    // the driver opened the page: autostart steps back for good
    CHECK(autostart_boot_hold_attempt(0, 3, 1, 0, 1) == 0);
    CHECK(autostart_boot_hold_attempt(0, 3, 0, 0, 1) == 0);
    // a negative attempt is not an attempt
    CHECK(autostart_boot_hold_attempt(-1, 3, 1, 0, 0) == 0);
}

static void testDelay()
{
    CHECK(autostart_delay_seconds(0) == 30);
    CHECK(autostart_delay_seconds("") == 30);
    CHECK(autostart_delay_seconds("45\n") == 45);
    CHECK(autostart_delay_seconds(" 40 ") == 40);
    CHECK(autostart_delay_seconds("abc") == 10);     // no digits: the floor
    CHECK(autostart_delay_seconds("5") == 10);       // too early for the HMI
    CHECK(autostart_delay_seconds("0") == 10);
    CHECK(autostart_delay_seconds("1000") == 300);   // the ceiling
    CHECK(autostart_delay_seconds("26 s") == 26);
    CHECK(autostart_retry_seconds() == 30);
    // three attempts, 30 s apart, after the first delay: all inside the first two minutes
    CHECK(autostart_delay_seconds("30") + 2 * autostart_retry_seconds() == 90);
}

int main()
{
    testRequest();
    testBootHold();
    testDelay();
    printf("A5 autostart: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
