# Which sound source is live (REQ-091 A1)

Status: code complete, **not tested in a car**. Everything on this page runs on the head unit as described; the values
that only a car can settle are listed at the end and can be changed without a new build.

## The problem

Three things can carry the phone's sound to the amplifier, and after the "iPod over Bluetooth" mode of 2026-11-24 all
three are set up at the same time:

| path | program | what it does |
|---|---|---|
| the session's PCM (Android Auto over USB) | `nbt_aa_wms` (`/dev/wms/nbtaa`) | SBC-encodes the session's sound into an A2DP-like device the head unit's Bluetooth player reads |
| the same PCM, older route | `nbt_a2i_play` | writes the session's sound into an amplifier input (A2I) |
| the phone's own Bluetooth (A2DP) stream | head unit's own player | plays the phone's A2DP stream; `nbt_aa_wms` hands it on while no session runs |
| the same phone stream, through the tap | `nbt_ipod_tap` (in front of `/fs/avrcp0`), `nbt_aa_ipod` (`/fs/btipod`) | the entry iDrive shows for the phone |

Before this change each program kept its own half of the state: `nbt_aa_wms` looked only at `status.txt` (`g_session`,
`HOLD_MS`), the tap at `iap.claimed`, `boot.sh` at `iap.off` and `sound.args`. So:

- when iDrive was on the plain Bluetooth audio entry while a session ran, the session's sound was *still* handed to the
  player: the user heard nothing, or two streams at once,
- a Bluetooth connection that came and went (or a phone that connected before the service started) left the sound with
  the wrong player until the next restart,
- two players on the same `audio.fifo` (a leftover `nbt_a2i_play` next to `nbt_aa_wms`) split the PCM between them,
  which sounds like a broken stream.

## One decision for all of them

`src/android_auto/audio_source.c` holds the decision once (plain C, no QNX dependency, built into every program that
can touch the sound by `scripts/build-qnx.sh`). Each program only observes, calls `audio_policy_step()` and follows the
answer; none of them decides on its own any more.

The decision, in this order:

1. **`audio-conflict.off` present** → the behaviour of the programs before this change, exactly (session ? session
   sound : the phone's own, one hold of 1500 ms, no entry observation, no call handling).
2. **`audio.mode` = `a2i`** (the package without the iPod-over-Bluetooth mode) → while a session runs, the amplifier
   input of `nbt_a2i_play`; the Bluetooth device stays silent.
3. **`audio.mode` = `iap` and no session** → the phone's own Bluetooth stream, if there is such a connection.
4. **`audio.mode` = `iap` and a session runs** → the entry iDrive is playing decides:
   - the plain Bluetooth audio entry is polled (`avrcp.obs`, written by `nbt_ipod_tap`) → the phone's own stream,
   - our iPod entry is polled (`ipod.obs`, written by `nbt_aa_ipod`) → the session's sound,
   - both are polled → the more recent one,
   - neither was seen within `audio.entry` → the session's sound (as before).
5. **A phone call or guidance** (`phone.call`, `nav.duck`) → both sources are held silent and the source of before comes
   back `audio.release` ms after it ended.

Guards:

- **exactly one source is ever active** (`emit_session`, `pass_phone`, `a2i_input` never two at a time),
- after every change nothing is handed out for `audio.hold` ms ("not streaming"), so the head unit's player drops the
  old stream before the new one starts — the player never gets the SBC status of the new codec at once,
- a source has to be seen for `audio.dwell` ms before it is taken (a single look at another entry does not interrupt),
- a source that flips more than `audio.flap_max` times within `audio.flap_ms` is pinned for `audio.pin` ms (a Bluetooth
  connection that comes and goes must not make the sound flap between two players).

## What each program does with the answer

| answer | used by | effect |
|---|---|---|
| `emit_session` | `nbt_aa_wms` | encode the session's PCM and queue it for the player |
| `pass_phone` | `nbt_aa_wms` | hand on the phone's own A2DP packets (and its status answer) |
| `streaming` | `nbt_aa_wms` devctl `0x0520`, `nbt_ipod_tap` `0x0e19` | status says "streaming"; otherwise "before streaming" / "paused" |
| `a2i_input` | `nbt_a2i_play` | hold the amplifier input and play |
| `paused` | `nbt_ipod_tap` | a source that is not live answers the playback status as paused instead of playing |
| `source` | `nbt_native_service` | the `audio=` line of `status.txt` and `/fs/ram3/nbt-aa-state` (the HMI page shows it) |

`nbt_a2i_play` also refuses to touch `audio.fifo` at all when `audio.mode` says `iap`: two readers split the PCM.

## Files in the runtime directory (`/fs/ram3/nbt-aa-native`)

| file | written by | meaning |
|---|---|---|
| `audio.mode` | `boot.sh` | `iap` (nbt_aa_wms is the player) or `a2i` |
| `audio.conf` | copied from the package directory by `boot.sh` | settings, see below |
| `audio-conflict.off` | copied from the package directory by `boot.sh`, or `touch` here | rollback to the behaviour before REQ-091 A1 |
| `avrcp.obs` | `nbt_ipod_tap` | `stock=<time>`: the plain Bluetooth audio entry was polled |
| `ipod.obs` | `nbt_aa_ipod` | `our=<time>`: our iPod entry was polled |
| `phone.call`, `nav.duck` | car-side hook (see below) | a call / guidance is on: hold both sources silent |

## Settings: `audio.conf`

Copy the file to `/var/opt/hmi/data/rw/NbtAndroidAutoRT/audio.conf` and restart the NBT (or touch
`audio-conflict.off` to go back). Unknown keys are ignored, so an older program can run with a newer file.

| key | default | meaning |
|---|---|---|
| `audio.hold` | 1500 | ms after a change during which nothing is handed out |
| `audio.dwell` | 2000 | ms a source must be seen before it is taken |
| `audio.entry` | 8000 | ms a request on an entry counts as "this entry is in use" |
| `audio.release` | 1200 | ms after a call / guidance before the old source comes back |
| `audio.flap_ms` | 20000 | window of the flip counter |
| `audio.flap_max` | 4 | switches within the window before the source is pinned |
| `audio.pin` | 10000 | ms a pinned source is kept |

## Rollback

- for ever: `touch /var/opt/hmi/data/rw/NbtAndroidAutoRT/audio-conflict.off` and restart the NBT,
- at once, for the running programs: `touch /fs/ram3/nbt-aa-native/audio-conflict.off` (the next boot removes it again
  unless the file is in the package directory).

Either way every program behaves as it did before this change, without a new build.

## Verification

- `sh tests/host/run.sh` builds `audio_source.c` the way the QNX toolchain does (C, GNU extensions, `-Wall -Wextra
  -Werror`) and runs `tests/host/a1_audio_test.cpp` (C++98, `-Wall -Wextra -Werror`): 78 checks — the source choice per
  mode and entry, dwell/hold, the call/guidance hold and its release, the flip guard, rollback, the settings file and
  the observation files, plus an invariant run over 4000 changing states (at most one source active, "streaming" means
  exactly one).
- Not compiled here: the programs themselves need the QNX 6.5 toolchain and the head unit's libraries
  (`docs/DEVELOPMENT.md`). The parts added to them use only the functions of `audio_source.h` and were syntax checked
  against stubs.

## What only a car can settle

1. Whether iDrive polls the two entries the way the observations assume (`avrcp.obs`, `ipod.obs`); the log of
   `nbt_ipod_tap` and `nbt_aa_ipod` shows every request.
2. How long the head unit's player needs between "not streaming" and the new codec (`audio.hold`), and how long it
   takes to stop polling an entry it left (`audio.entry`).
3. Which of the two players is audible in each state (amplifier routing), i.e. whether the plain Bluetooth entry and our
   iPod entry really are the two sources assumed here.
4. A producer for `phone.call` and `nav.duck`: the head unit's own call and guidance are not visible to these programs
   yet. Until something writes those files, a call and guidance behave as before (the car itself ducks the Bluetooth
   input for its own guidance).
