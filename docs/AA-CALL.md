# Calls during Android Auto: the cluster shows the call, the page stays in front (REQ-091 A3)

**Code complete · not car-tested.** Nothing here is applied to a car: `nbt_cluster` and `oneplus_native` need the QNX
build, and `patches/0004` goes into NBT-AAD.

**⚠ NBT system area.** Keeping Android Auto in front of the HMI's own telephone page, or suppressing that page while a
call runs, changes what the head unit does with the TCB's HFP state. That part is **not** code in this branch and must
not be applied to a car without 김현무 님's `[승인요청]` approval — a mistake there can leave the car without its own
telephone screen (or brick the HMI).

## What the design note asked for

> A3: 통화 시 AA 화면 유지 + 클러스터 HUD·핸들 컨트롤. AA 통화 중에도 폰↔NBT HFP 링크로 TCB(전화)가 호출 상태를
> 받아 HMI 통화 화면이 전면에 올라오고, re-hold로는 되돌릴 수 없습니다. 클러스터로 통화 정보를 보내는 경로도 없습니다.

Three things: (a) the call's information in the cluster, (b) the iDrive controller / steering-wheel call buttons
reaching Android Auto, (c) Android Auto staying on screen instead of the HMI's telephone page. (c) is the system area
above. This branch does (a) fully, (b) as far as the car's own key numbers allow (they are not in the repository), and
for (c) only what the page itself can do: put iDrive back on its hold state when the telephone page took it.

## How the call information gets into the car

Android Auto carries call metadata on its **phone status service** (GAL service type 13, message `0x8001 PhoneStatus`:
`repeated Call calls = 1`, `Call { state = 1, call_duration_seconds = 2, caller_number = 3, caller_id = 4, ... }`).
That is not the Bluetooth link: the **audio** stays on HFP between the phone and the TCB exactly as before, and the
phone keeps owning telephony. The AA channel only says *who* is calling and *how long*.

The pinned NBT-AAD (`41975f2`) had neither the service in its SDR nor a handler for the message, so the phone never
sent anything. `patches/0004-nbt-aad-telephony-phone-status.patch`:

- `sdr_builder.cpp` — `addPhoneStatusChannel()` appends `Service { id = 13, phone_status_service = empty }` to the SDR
  when the canned DHU manifest has no service 13. Without it the phone does not open the channel at all
  (`NBT_PHONE_STATUS=0` leaves it out).
- `aa_session.cpp/.hpp` — `setPhoneStatusCallback()`; message `0x8001` on that channel is parsed into
  `PhoneStatusInfo { calls[], signal_strength }`. The phone's **state enum is passed through unread**: the GAL reference
  numbers it 1 in call / 2 on hold / 3 hanging up / 4 incoming, while newer phones use idle 0 / incoming 1 / outgoing 2 /
  active 3 / hold 4. The change log prints the number that arrives, which is what a car test reads.

`aa_video_capture.cpp` writes it to `/fs/ram3/nbt-aa-native/phone.state` (atomic tmp + rename):

```
call=0|1
state=<n>
duration=<seconds>
caller=<name>
number=<number>
seq=<n>
```

The file is written at session start (`call=0`, so a stale call is never read), on every real change and at most every
5 s while the duration grows. It is removed when the session ends. Log lines: `AA_CALL in: state .. caller .. duration`,
`AA_CALL state ..`, `AA_CALL ended (state .. after .. s)`.

## What the cluster shows

`nbt_cluster` reads `phone.state` every 250 ms. While `call=1` and Android Auto runs, a call **takes the cluster's
text fields**: the caller (the phone's name for it, else the number) in the street field, the duration in the distance
field (`0:07`, `12:34`, `1:02` from an hour on), the unit field empty. The navigation arrow steps aside while the call
runs and is drawn again from scratch once it ends. The name is cut on a UTF-8 character boundary, so a Korean name is
never split. If the phone does not send a duration yet (0), the cluster counts from the moment it first saw the call.

Rollback: `call-hud.off` in the package directory (or `NBT_AA_CALL_HUD=0`) leaves the cluster to the navigation exactly
as before.

## What the page does (and does not)

While a call runs, `aa_entry_plugin` watches `phone.state`. If the hold state lost the focus (the HMI's telephone page
came up), the page puts iDrive back on a hold state — at most 8 times per call, never more often than every 2 s, and it
stops for this call after that, so the focus-event pool and the 40-per-minute loop guard of the page are not burned
(`CallGuard` in `aa_entry_plugin.cpp`). Off: `call-hold.off`.

**Not done, and why:** suppressing the HMI's telephone page (or giving it no focus at all) is the system area — the page
appears because the TCB reports the HFP call to the HMI. That is a `[승인요청]` item with the risk written above, and it
is the only way to guarantee that Android Auto's own call screen stays visible for the whole call.

## Steering wheel / radio panel call buttons

`config/mfl.map` already maps radio panel keys to Android keys without a rebuild. The call keys are now accepted there
too — key codes 5 (CALL), 6 (ENDCALL), 79 (HEADSETHOOK: answer and hang up with one button) — but the **function and
value of this car's call buttons are not known** and are left unmapped, so both buttons stay with BMW telephony. One
drive with the buttons pressed names them in `/fs/ram3/nbt-aa-native/knob.log` as `[Wheel] 15/02 fkt=... op=...: ...`;
the lines go into `mfl.map` as commented at the end of the file. Android Auto's call screen needs the phone's own
telephony UI on screen for the answer/hang-up keys to do anything useful — i.e. this depends on the `[승인요청]` item.

## Rollback

| file in the package directory | effect |
| --- | --- |
| `call.off` | no phone status service in the SDR, no `phone.state`: nothing is asked of the phone, the cluster and the page behave as before A3 |
| `call-hud.off` | the cluster keeps its navigation display during calls |
| `call-hold.off` | the page does not try to come back in front of the telephone page |

All three are read at every service start / cluster start; no rebuild.

## What only a car can settle

1. **Does the phone open a channel for service 13 at all**, and does it send `0x8001` during a call? The session log
   says `[AASession] phone status ch13: ...` if it does; if nothing appears, the phone ignores the service and the whole
   approach needs the DHU identity or a different channel id.
2. **Which state number this phone sends** (1 in call vs 3 active, 4 incoming): `AA_CALL` lines and the cluster show
   whatever arrives; the cluster does not depend on the number.
3. **The caller name** — field 4 (caller id) vs field 3 (number): both are in `phone.state`, the display prefers the
   name.
4. **The call buttons' function and value** (see above).
5. **Whether the page can put iDrive back while the telephone page is up**, and whether the HMI then closes that page.
   If it cannot, the `[승인요청]` item is the only remaining way.
6. **The cluster while iDrive's navigation draws**: the call text and the iDrive map compete for the same cluster; the
   behaviour seen on the car decides whether `call-hud.off` is the better setting for drives with navigation.
