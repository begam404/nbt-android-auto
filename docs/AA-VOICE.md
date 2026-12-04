# Voice: the Assistant and the car microphone on Android Auto (REQ-091 B9)

**Code complete, not built for QNX here, not car-tested.** One program changes (`oneplus_native`, which carries the
Android Auto session), so this branch needs the QNX build before anything can be tried on the head unit.

## What was missing

The design note for REQ-091 B9 assumed the session needed a voice-session patch (PR #70 series). Checking the pinned
NBT-AAD revision (`41975f269b065dbdbc77af9f568387cd22b9ed27`, milestone-7) shows the phone-facing half **already
exists** there:

- `AASession` answers the phone's `AVInputOpenRequest` on channel 14, has `setMicRequestCallback()` and
  `postMicData()` (16 kHz mono S16LE), keeps service 14 in the service discovery (`sdr_builder`: "No audio/mic" if it
  is dropped; this project drops only 2,4,9), and the controller side already sends the Assistant key (`AAK_SEARCH`)
  on a long press of the steering-wheel voice button when `NBT_PTT_ASSISTANT=1`.

What was missing was **our** side: `aa_video_capture.cpp` never registered a microphone callback, so the phone's
request was answered and no audio ever followed, and `boot.sh` never set `NBT_PTT_ASSISTANT`. So this change adds no
patch to NBT-AAD at all; it wires the car microphone into the existing session API. (The design note's `patches/`
item is therefore empty on purpose - adding a patch here would duplicate what milestone-7 already has.)

## What this change does

- **`src/android_auto/aa_mic.cpp/.h`** (new) — opens the NBT microphone at run time through
  `/opt/sys/lib/liba2i_client.so` (the same A2I client `nbt_carplay` uses; `src/carplay/cp_a2i.h`, GPL-3.0, Valentin
  Radu, is reused with its notice). Endpoints tried in order:
  1. `/output_mono_AirPlayUL`, 16 kHz mono — the factory **echo-cancelled** uplink (the CarPlay Siri path),
  2. `/output_multich_0`, 22050 Hz 4 ch — the plain NBT microphone bus (how `nbt_carplay` takes it).
  `NBT_AA_MIC_ENDPOINT` / `NBT_AA_MIC_RATE` / `NBT_AA_MIC_CHANNELS` / `NBT_AA_MIC_GAIN` (default 4) override them.
  `/fs/ram3/nbt-aa-mic` exists while the capture runs; a silent uplink (all-zero PCM) is logged once, which is the
  first thing to look at on the car.
- **`src/android_auto/aa_mic_pcm.hpp`** (new, plain C++98, host-tested) — average of channels 0/1, linear resampling
  to 16 kHz, gain with clipping, silence detection.
- **`src/android_auto/aa_video_capture.cpp`** — in live mode (and only when the microphone is enabled) the session
  gets `setMicRequestCallback()`; when the phone opens the microphone the capture starts and every block goes to
  `session.postMicData()`; when the phone closes it the capture stops. `start()` only starts the capture **thread** —
  the session thread (which handles the phone's request) never waits for the audio manager — and the thread reports
  the result back (`AA_MIC open: <endpoint>` / `AA_MIC not open: <reason>`). `/fs/ram3/nbt-aa-native/voice.state`
  records `open=0|1`, `bytes=` and a `reason=` (`<endpoint>`, `closed`, `no-endpoint`, `no-library`, `cancelled`,
  `no-thread`) for a car test.
- **`scripts/nbt-aa-boot.sh`** — `NBT_PTT_ASSISTANT=1` (exported) unless `$P/ptt.off`: a long press of the steering
  wheel voice button then starts the Assistant on the phone, a short press stays the BMW voice dialog. iDrive keeps
  receiving the button either way (the MOST client is observe-only).
- **`scripts/build-qnx.sh`** — `aa_mic.cpp` is compiled into `oneplus_native`.

The phone ducks its own media while the Assistant speaks (an Android Auto behaviour on the phone); the head unit
plays what it receives on the audio path of REQ-091 A1. Nothing on the car side needs to duck for that.

## Rollback

| file (package directory) | effect |
| --- | --- |
| `mic.off` (or `NBT_AA_MIC=0`) | the phone's microphone request is still answered, but no capture starts: exactly the behaviour before this change |
| `ptt.off` | the voice button stays with iDrive only; no Assistant key |

Both are read at every service start; no rebuild.

## What only a car can settle

1. **Which endpoint is the uplink on this head unit** - `/output_mono_AirPlayUL` (echo-cancelled, 16 kHz) or
   `/output_multich_0` (22050/4)? The log line `[Mic] <endpoint> ... rate ... ch` and `voice.state` say which one
   opened; a silent uplink points at the TCB owning the microphone for a Bluetooth call.
2. **Echo**: on the plain bus the phone's own prompt is picked up again unless the phone's echo canceller copes. If
   the Assistant hears itself, the echo-cancelled endpoint is the answer (the code already prefers it).
3. **Gain**: 4 is CarPlay's value; speech too quiet/loud is `NBT_AA_MIC_GAIN`.
4. **PTT function**: the steering-wheel voice button is 0x15/02 fkt 0x512 (1 pressed, 0 released, 3 canceled). One
   drive with the button shows the lines `[PTT] ...` in `knob.log`; if the function differs, `ptt.hpp`'s filter is the
   one place to change.
5. **Calls** stay on the phone's Bluetooth HFP link (the TCB keeps the microphone); this change is for the Assistant
   and voice search, not for telephone audio.

## Checks on a PC

```sh
sh tests/host/run.sh             # b9_mic_test.cpp (26 checks) and check_capture.sh
sh tests/host/check_capture.sh   # aa_mic.cpp + aa_video_capture.cpp compile with -Wall -Wextra -Werror
```

`check_capture.sh` replaces the NBT-AAD session header with `tests/host/qnx-stub/aa_session.hpp` (names only) - the
QNX core itself is not part of this repository.

## Licences

New code GPL-3.0-only. `cp_a2i.h` (GPL-3.0, Valentin Radu) is reused unchanged with its notice; the NBT-AAD API and
the PolyForm-Noncommercial-1.0.0 notices under `src/android_auto/knob/ref` and `NOTICE.md` are untouched.
