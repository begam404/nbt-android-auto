/* autostart - the phone that is plugged in when the head unit starts gets Android Auto without the page
 * (REQ-091 A5).
 * SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 NBT-Project
 *
 * The way it works before this change: boot.sh starts native_service, and the service waits (gate.mode) until the HMI
 * page wrote /fs/ram3/nbt-aa-request - i.e. until the driver opened Multimedia -> Android Auto once per start of the
 * head unit. The phone is not switched to accessory mode before that, and the page gets the focus only when it is
 * opened.
 *
 * With autostart on (the default; autostart.off in the package switches it off):
 *   1. native_service itself writes the request as soon as it sees exactly one phone on USB. The session starts in the
 *      background, exactly as if the page had been opened.
 *   2. The HMI page, once the HMI loaded it (~15 s), puts iDrive on its inert hold state itself when nbt-aa-state says a
 *      phone is present - no page was opened, so the driver sees Android Auto where the head unit starts.
 *
 * What is NOT here: naming the plugin as the iDrive start page. The HMI's own start page is the head-unit side of A5
 * and needs [승인요청] before a car sees it (docs/BOOT-AUTOSTART.md).
 *
 * The decisions are pure functions so the host tests (tests/host/a5_autostart_test.cpp) cover them; the programs only
 * read the files and call these.
 */
#ifndef ANDROID_AUTO_AUTOSTART_H
#define ANDROID_AUTO_AUTOSTART_H

/* Should native_service write the request itself? gate = gate.mode exists, request_exists = nbt-aa-request exists,
 * enabled = autostart.mode exists (autostart.off does not), phone_found = find_phone() saw exactly one phone. */
static inline int autostart_should_request(int enabled, int gate, int request_exists, int phone_found)
{
    if (!enabled || !gate || request_exists)
        return 0;
    return phone_found ? 1 : 0;
}

/* Should the HMI page put iDrive on a hold state by itself? attempt counts the holds already sent for this start of the
 * head unit (0 = none yet), max_attempts is the cap (3), phone_present is nbt-aa-state "phone=1", hold_focused is
 * whether a hold state already has the focus, user_interacted is set once the entry page was focused (the driver is
 * using the system: never take the screen then). */
static inline int autostart_boot_hold_attempt(int attempt, int max_attempts, int phone_present, int hold_focused,
                                       int user_interacted)
{
    if (!phone_present || hold_focused || user_interacted)
        return 0;
    if (attempt < 0 || attempt >= max_attempts)
        return 0;
    return 1;
}

/* The first hold attempt's delay in seconds: autostart.delay (one line) or 30. The HMI is not up before ~26 s
 * ("MARKER HMIReady") and a picture shown before it stalls for good (see docs/DECODER.md), so 30 is the default and
 * the value is clamped to 10..300. */
static inline int autostart_delay_seconds(const char* text)
{
    int v = 30;
    if (text && *text) {
        v = 0;
        const char* p = text;
        while (*p == ' ' || *p == '\t')
            ++p;
        while (*p >= '0' && *p <= '9') {
            v = v * 10 + (*p - '0');
            ++p;
        }
    }
    if (v < 10)
        v = 10;
    if (v > 300)
        v = 300;
    return v;
}

/* Seconds between the hold attempts after the first one (30 s apart), so three attempts cover the first two minutes
 * of a start without hammering the HMI's focus-event pool. */
static inline int autostart_retry_seconds(void)
{
    return 30;
}

#endif
