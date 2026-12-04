# A phone plugged in at start: Android Auto without opening the page (REQ-091 A5)

**Code complete · not car-tested.** `native_service`, `boot.sh` and `libNbtAndroidAuto.so` change; the first two need the
QNX build.

**⚠ NBT system area.** Naming the Android Auto plugin as iDrive's start page, or hiding the Multimedia list at start, is
the head-unit side of A5 and is **not** in this branch. It must not be applied to a car without 김현무 님's
`[승인요청]` approval — a wrong start page can leave the driver without the normal iDrive start screen.

## What was missing

`native_service` starts ~15 s after the HMI loaded the plugin, and since the gate (`gate.mode`) was only created when
`/fs/ram3/nbt-aa-hidden` or `/fs/ram3/nbt-aa-request` already existed, the phone was never switched to accessory mode
before the driver opened **Multimedia → Android Auto** once per start of the head unit. Even with the service running,
the page gets the focus only when it is opened.

## Change

1. **`scripts/nbt-aa-boot.sh`** — unless `autostart.off` is in the package, it writes `gate.mode` **and**
   `autostart.mode` at every start (and copies `autostart.delay`). With `autostart.off` the old rule applies exactly
   (`gate.mode` only when the page had been used before).
2. **`src/android_auto/nbt_native_service.c`** — in the gate branch, when `autostart.mode` exists and `find_phone()`
   sees exactly one phone, the service writes `/fs/ram3/nbt-aa-request` itself (`note("autostart: phone present,
   request written without the page")`) and the next pass starts the session in the background. It keeps waiting while no
   phone is on USB.
3. **`src/idrive/aa_entry_plugin.cpp`** — `BootHold`: for this start, once, after `autostart.delay` (default 30 s; the
   HMI is not up before ~26 s and a picture shown before that stalls for good, see `docs/DECODER.md`"), the page moves
   iDrive to its hold state if `nbt-aa-state` says a phone is present and nothing has the focus. Two retries 30 s apart
   at most (3 attempts in the first two minutes), never once the entry page got the focus (the driver is using the
   system), and nothing at all with `autostart.off`. It uses the existing focus-event pool and the page's loop guard,
   so it cannot exhaust them.
4. **`src/android_auto/autostart.h`** — the decisions as pure functions (`autostart_should_request`,
   `autostart_boot_hold_attempt`, `autostart_delay_seconds`), host-tested.

What the driver sees: with a phone plugged in, the head unit starts, the HMI comes up and Android Auto takes the screen
by itself a few seconds later — as if the page had been opened. With no phone the hold state is not entered, so the
normal iDrive screen stays.

## Rollback

| file in the package directory | effect |
| --- | --- |
| `autostart.off` | exactly the behaviour before A5: the page switches the phone, no boot hold |
| `autostart.delay` | first hold after N seconds (10..300) instead of 30, without a rebuild |

`autostart.off` is read by `boot.sh` at every start; `autostart.delay` too.

## What only a car can settle

1. **Is `nbt-aa-state` "phone=1" true by the time the hold is due?** The service writes it once per second in the gate;
   the log line `plog("autostart: phone present, hold without the page", n)` and the state file say what the page saw.
2. **The right delay** — 30 s is the default; on a slow HMI the picture may need 40 s (`autostart.delay 40`), and the
   retries at 60/90 s cover a hold event the HMI ignored.
3. **Does iDrive accept a focus event while no page of the plugin ever had the focus?** This is the core assumption of
   the second half. If iDrive ignores it (the log shows `hold event ignored -> next pool event` and `verify: no hold
   state focused -> hide`), the page cannot do it alone and the `[승인요청]` start-page part is the remaining way.
4. **Does the phone get switched early enough for the driver to see a picture at start**, or is a 2-3 s hold state with
   the page's label the honest result?
5. **What happens when the driver deliberately leaves Android Auto (MENU) while the phone stays plugged in** — the
   request file remains, so the session continues in the background as before; the page is not pulled back (the
   hold-on-entry rule of B7 decides that, not autostart).
