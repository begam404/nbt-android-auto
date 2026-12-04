# Changelog

Versions are named after the build date of the installer payload.

## Unreleased (REQ-091 B7)

Code complete, **not car-tested** (only `libNbtAndroidAuto.so`, and it needs the car's HMI libraries). NBT system area:
blocking the HMI's own input would need approval (`docs/KNOB-ISOLATION.md`); this branch does not do it.
Rollback: `knob-isolation.off` in the package directory, no rebuild.

- **Turns and presses no longer reach the page behind the picture.** `nbt_knob` only gets copies of the controller's
  messages, so the HMI gets every turn too; the page kept iDrive on its hold state but lost the fight after BACK, the
  split screen, a popup or the entry page. `hold_policy.hpp` now decides: back on a hold state at once (700 ms apart,
  the 40/min guard still applies), the safety net retries up to 3 times **instead of hiding the picture**, a hard key
  that stays with iDrive still means hide, and another iDrive page of its own is left alone. The README's installation
  note now says why the split screen should be off.
- Host checks: `tests/host/b7_hold_test.cpp` (focus loss, guard, safety net, leave key).

## Unreleased (REQ-091 B6)

Code complete, **not built for QNX here and not car-tested**. The mechanism is code; the message that means "the volume
popup is up" has to be read off the car (docs/VOLUME-OSD.md). NBT system area: `[승인요청]` before a car sees it.
Rollback: `volume-osd.off` in the package directory (or `NBT_AA_OSD=0`), no rebuild.

- **The volume popup above the picture.** The picture is a WAL window at z = 1, the HMI layer at 256 (smaller is in
  front), so the NBT's translucent volume popup was drawn behind the picture. `volume_osd.h` turns one small RAM file
  (`/fs/ram3/nbt-aa-native/osd.state`, `visible=1` + `until_ms`) into a z decision with a flap guard;
  `nbt_decoder` and `nbt_hwvideo` poll it every 50 ms and order their own window behind the HMI layer while the popup is
  up, back in front afterwards - one WAL `setZOrder` per change, nothing hidden or recreated. `nbt_knob` watches the
  messages named in `config/osd.map` and writes `osd.state`; **no rule ships**, because this car's message is not known
  (the file says how one drive names it). Details: `docs/VOLUME-OSD.md`.
- Host checks: `tests/host/b6_osd_test.cpp` (osd.state parsing, hold, flap guard, z, osd.map rules and matching).

## Unreleased (REQ-091 A5)

Code complete, **not built for QNX here and not car-tested**. Touches the NBT system area only at its boundary: naming
Android Auto as the iDrive start page would need approval (`docs/BOOT-AUTOSTART.md`); this branch does not do it.
Rollback: `autostart.off` in the package directory, and `autostart.delay` (seconds, 10..300) tunes the first hold.

- **A phone plugged in at start brings Android Auto without opening the page.** Until now the service only switched the
  phone after `Multimedia -> Android Auto` had been opened once per start (`gate.mode`), and the page got the focus only
  when it was opened. `boot.sh` now writes `autostart.mode` (unless `autostart.off`), `native_service` writes the HMI
  request itself when it sees a phone on USB (`autostart.h`: `autostart_should_request`), and the page (`BootHold` in
  `aa_entry_plugin.cpp`) puts iDrive on its hold state by itself after `autostart.delay` (default 30 s) - at most 3
  times in the first two minutes, 30 s apart, and never once the driver opened the entry page. The decisions are pure
  functions in `src/android_auto/autostart.h`.
- Host checks: `tests/host/a5_autostart_test.cpp` (request, boot hold, cap, delay parsing and clamps) and syntax
  checks of `native_service` and the plugin.

## Unreleased (REQ-091 A3)

Code complete, **not built for QNX here and not car-tested**. Touches the NBT system area: keeping Android Auto in
front of the HMI's own telephone page needs approval before it is applied to a car (see `docs/AA-CALL.md`).
Rollback: `call.off`, `call-hud.off`, `call-hold.off` in the package directory, no rebuild.

- **The cluster shows the call.** Android Auto carries call metadata on its phone status service (service 13, message
  `0x8001 PhoneStatus`) — caller, number, state, duration; the call **audio** stays on Bluetooth HFP as before. NBT-AAD
  (`41975f2`) had neither the service in its SDR nor a handler, so the phone never sent anything:
  `patches/0004-nbt-aad-telephony-phone-status.patch` adds both (`sdr_builder.cpp`: `addPhoneStatusChannel()`;
  `aa_session.cpp`: `setPhoneStatusCallback()`, the message parsed, the state enum passed through unread because phone
  versions number it differently). `aa_video_capture.cpp` writes `/fs/ram3/nbt-aa-native/phone.state`.
  `nbt_cluster` shows the caller in the street field and the duration in the distance field while a call runs, steps
  aside for the iDrive navigation as before, and is switched off with `call-hud.off`. The page (`CallGuard` in
  `aa_entry_plugin.cpp`) puts iDrive back on a hold state when the telephone page took the focus — at most 8 times per
  call. Suppressing the HMI's telephone page itself is the `[승인요청]` part. `mfl.map` now also accepts the call keys
  (5, 6, 79) but no mapping is shipped, because this car's call-button function is not known. Details: `docs/AA-CALL.md`.
- Host checks: `tests/host/a3_call_test.cpp` (phone.state round trip, display name, duration, character-safe cut,
  rollback) and the capture syntax check against a stub that now carries the phone status types.

## Unreleased (REQ-091 B9)

Code complete, **not built for QNX here and not car-tested** (`oneplus_native` changes: a QNX build is needed).
Rollback: `mic.off` and `ptt.off` in the package directory, no rebuild.

- **The Assistant gets the car microphone.** NBT-AAD (pinned 41975f2) already answers the phone's microphone request
  on channel 14 and sends the Assistant key on a long press of the steering-wheel voice button; what was missing was
  our side. `aa_video_capture.cpp` now starts `aa_mic` when the phone opens the microphone and sends the PCM with
  `postMicData()`; `aa_mic` opens `/output_mono_AirPlayUL` (16 kHz mono, factory echo-cancelled) first and
  `/output_multich_0` (22050 Hz 4 ch, the plain NBT microphone bus) second, converts to 16 kHz mono
  (`aa_mic_pcm.hpp`) and keeps `/fs/ram3/nbt-aa-mic` up while it runs. `voice.state` and the log say which endpoint
  opened and how many bytes went out. `boot.sh` sets `NBT_PTT_ASSISTANT=1` (long press = Assistant, short press =
  BMW voice; `ptt.off` disables). No NBT-AAD patch was needed. Details: `docs/AA-VOICE.md`.
- Host checks: `tests/host/b9_mic_test.cpp` (rate conversion, channels, gain/clipping, silence, `mic.off`) and
  `tests/host/check_capture.sh` (compiles `aa_mic.cpp` and `aa_video_capture.cpp` against the session stub).

## Unreleased (REQ-091 B10)

Code complete, **not car-tested**. Rollback: `dpi-button.off` in the package directory; deleting `vid.dpi` and
`mode.dpi` returns to the built-in defaults. No rebuild.

- **A DPI button on the page.** Until now the phone's dpi could only be changed by writing `/var/opt/hmi/data/rw/NbtAndroidAutoRT/vid.dpi`
  by hand and restarting the service. Page 10 now has a **DPI** button whose value is the current `vid.dpi` (or
  "default"); its page (31) cycles 120 → 140 → 150 → 160, writes `vid.dpi` **and** `mode.dpi` (the file the picture
  modes read), and says that a service restart applies it. On the decoder picture path (`decoder.mode`, fixed
  1280×480) the button is inactive and says so. Details: `docs/DPI.md`.
- Host checks: `tests/host/b10_dpi_test.cpp` (cycle, file parsing, label, rollback) and
  `tests/host/check_dpi_page.py` (page 31, its button/action/models, unique ids, every reference, text ids 31..38 in
  every language); `tests/host/check_plugin.sh` compiles the plugin file.

## Unreleased (REQ-091 B8)

Code complete, **not car-tested**. Rollback: `entry-label.off` in the package directory keeps the old entry name; the
Korean text file can be dropped from the zip's language list without a code change.

- **The Multimedia entry says what is plugged in.** `native_service` now writes the kind of the phone it saw into
  `/fs/ram3/nbt-aa-state` (`kind=android|carplay|none`), and the HMI plugin renames the entry and the page title from
  "Android Auto / CarPlay" to **Android Auto** or **Apple CarPlay** (`updateModel(3, …)`, text ids 15/16). The name
  follows the last phone of this start of the head unit and appears from the next time the Multimedia list is drawn.
- **Korean page texts.** The text package now carries `ko` (all ids 2..14, 19..30 translated; brand names stay Latin)
  next to the ten original languages; every language must carry the same ids, or the generator refuses to build.
  Whether the HMI font draws Hangul is a car question. Details: `docs/HMI-PAGE.md`.
- Host checks: `tests/host/run.sh` adds `b8_label_test.cpp` (kind parsing, label choice, rollback) and
  `check_hmi_resources.py` (XML id uniqueness and references, per-language text ids, Korean content), and compiles the
  plugin file against a QNX `spawn.h` stub (`tests/host/check_plugin.sh`).

## Unreleased (REQ-091 A1)

Only code, not tested in a car (REQ-091 A1). Rollback: `audio-conflict.off` in the package directory (or in the
runtime directory for the running programs) restores the behaviour below without a new build.

- **Sound: one decision about which source is live.** Until now each program kept its own half of the state
  (`nbt_aa_wms` only looked at `status.txt`, `nbt_ipod_tap` at `iap.claimed`, `boot.sh` at `iap.off` and
  `sound.args`). With iDrive on the plain Bluetooth audio entry while a session ran, the session's sound was still
  handed to a player that iDrive was not playing (silence, or two streams at once), and a Bluetooth connection that
  came and went left the sound with the wrong player until the next restart. `src/android_auto/audio_source.c` now
  decides once for `nbt_aa_wms`, `nbt_ipod_tap`, `nbt_a2i_play` and `native_service`: exactly one of the session's
  sound, the phone's own Bluetooth stream and the amplifier input is live, the other answers "not streaming", a change
  is held for 1.5 s so the player drops the old stream first, a source has to be seen for 2 s before it is taken, and a
  source that flips more than four times in 20 s is pinned. Which entry iDrive plays is taken from the requests the two
  entries' players make (`avrcp.obs`, `ipod.obs`). The page's state file now carries `audio=session|phone|a2i|none`,
  and `audio.conf` holds the delays a car test has to settle (`audio.hold`, `audio.dwell`, `audio.entry`,
  `audio.release`, `audio.flap_ms`, `audio.flap_max`, `audio.pin`). A leftover `nbt_a2i_play` next to `nbt_aa_wms` no
  longer opens the sound FIFO (two readers split the PCM). A call or guidance can hold both sources silent
  (`phone.call`, `nav.duck`) and the old source comes back 1.2 s later - the producer of those two files is still open
  on the car, until then nothing changes. Details: `docs/AUDIO-SOURCES.md`, host tests: `tests/host/run.sh` (78
  checks).

## Unreleased (REQ-091 A4)

Code complete, **not car-tested** (no car available): every value a car decides is a runtime setting, and the
default keeps the behaviour that was verified on the 6WB.

- **A4: other clusters and non-Latin text.** `nbt_cluster` no longer hard-wires FBlock instance `00`, the text instances
  `0x1A`-`0x1C` and ISO-8859-15: a profile (`--profile 6wb|6wa-hud`, `cluster.conf`) selects the FBlock instance
  (`00` cluster / `02` windshield HUD), the MOST string encoding (`00` UTF-16 / `01` ISO-8859-15 / `02` UTF-8), which
  instance is which field, and whether icons/lanes/bar/container exist. Korean road names no longer become `?????` when
  the encoding is UTF-16 or UTF-8, and the street field is cut in characters. `--texttest ENC INST TEXT` is the one
  command that decides encoding and instance on a car. Rollback: no `cluster.conf` = the 6WB defaults.

## Unreleased (REQ-091 A2)

Code complete, **not car-tested** (no car available).

- **A2: back from the reversing camera.** A key-frame ask of its own (video focus `NATIVE` -> `PROJECTED`, at most
  3 times, 3 s apart, never ending the session) when the picture stays away after the camera, and `decoder.recover`
  keeps the window up instead of hiding it while the key frame is on its way. A second car stream in one boot is
  refused explicitly. Rollback: `rvc-return.off`, `decoder.recover` = 0.

## 2026.11.28 (pre-release)

Only the installer changed; the programs for the head unit are the ones of 2026.11.26, unchanged. The two additions
were tested on the PC against a simulated head unit and have not run on a car.

- **Installer: "Restart NBT" button.** After a confirmation it restarts the head unit the way the page's *Restart NBT*
  does: `nbt_reset` from the package sends the diagnostic reset through the car's gateway (address from the Gateway
  field, else the one stored on the head unit, else the search). After *Install / Update* the installer asks whether
  to restart now. Without a window: `--cli restart`. The package must be installed for it. Several users did not know
  how to restart the head unit after installing, and without a restart the menu entry does not appear.
- **Installer: versions and clock of the head unit in the log.** *Install / Update* and *Save diagnostic logs* show the
  NBT software version (from the system log), the HMI version (`/opt/hmi/data/ro/version.txt`) and the head unit's
  date and time; the diagnostic ZIP has them in `versions.txt`. A clock before 2020 gives a warning: with the date at
  1 January 2000 Android Auto drops the connection to the phone (two reports). This only reads on the head unit.

## 2026.11.26 (pre-release)

Driven in the developer's car on 2026-11-26 with the iPhone (CarPlay and plain Bluetooth sound) and with the Android
phone (Android Auto). On 2026-11-27 the previous installation was removed from the head unit, this version was
installed with its installer, and two iPhones (iPhone 17 Air, iPhone 16 Pro Max) were paired anew and used with
CarPlay.

- **Fix: the whole head unit restarted when a CarPlay session ended.** `nbt_carplay` gave every USB transfer to the
  head unit's USB stack (`io-usb`) with a time limit and ended without finishing the transfers that were still
  running. The stack then at times kept the timer of a transfer whose memory it had already released, crashed on its
  next timer tick (crash dump `/var/dump/io-usb.core.gz`), and the head unit restarted. Now no transfer has a time
  limit inside the stack, the waiting is done in `nbt_carplay`, and everything still running is ended before the
  program disconnects (`src/carplay/cp_usb.c`).
- **Sound: the order of Bluetooth and USB no longer matters.** The head unit asks only once per Bluetooth connection
  where the sound comes from. That place is now always this project's sound device: while no phone session runs it
  hands on the phone's own Bluetooth sound (and the phone's own titles are shown), with a session it delivers the
  session's sound. So a phone that is only connected by Bluetooth plays as usual, the CarPlay sound comes by itself
  when the cable is plugged in, and the Bluetooth sound comes back after unplugging. Switching Bluetooth off and on
  is no longer needed (`nbt_aa_wms`, `nbt_ipod_tap`, `nbt-aa-iap.sh`).
- **Fix: no sound for the rest of a Bluetooth connection.** The head unit's player reads the sound device once right
  after opening it and never again if that read fails; the device answered "nothing there" after one second while the
  phone was not playing yet. A read now waits until sound is there.
- **CarPlay, first pairing of an iPhone (tested with two iPhones on 2026-11-27):** the two RSA-2048 keys of the pair record are made
  once and stored at once, and so are the two identifiers the head unit shows the iPhone. Until now they were made
  again at every attempt (6 to 56 s per key on the head unit) and only stored after "Trust". An iPhone that dropped
  off USB during those seconds never got to the trust question
  ([#21](https://github.com/JayJay3071/nbt-android-auto/issues/21): more than 70 attempts). This is probably also why
  a first connection took 2 to 3 minutes. An iPhone that is already paired is not affected
  (`src/carplay/cp_lockdown.c`).
- **CarPlay, instrument cluster:** roundabouts are drawn with their exit (from the exit angle the iPhone sends, other
  exits as stubs), the lane guidance of Apple Maps is shown, and "proceed to the route" has its own state.
- **CarPlay sound:** lost sound packets are counted in the log.
- **Diagnostics:** the USB side of each session start and end (bus errors, unplug) is written to
  `logs/usb-events.txt` and saved with the logs.
- **Good to know: iPhone hotspot.** With the personal hotspot on, the iPhone in the developer's car kept dropping off
  USB every minute or so (the head unit's USB controller reports transfer errors on all endpoints, then the iPhone
  re-connects). With the hotspot off and low power mode on it ran a whole drive without a drop. The suspected reason,
  not measured: the phone then needs more power than the head unit's USB port delivers.
- **Licenses:** the eight files with parts from valinet's fork (the service, the page, the start and build scripts)
  are now GPL-3.0-only too; Valentin Radu agreed on 2026-11-25. In 2026.11.24.2 they were still under the PolyForm
  Noncommercial License. See [NOTICE.md](NOTICE.md).
- **CarPlay, first connection:** the README and docs/CARPLAY.md now say that the first connection of an iPhone takes
  2 to 3 minutes and ends with the iPhone's trust question; later connections take about 10 to 20 seconds.
- **Correction:** the "about 98 % CPU with CarPlay" in the README and in docs/CARPLAY.md of 2026.11.24.2 was one short
  sample taken during testing and does not hold. The load has not been measured properly yet; see the README's known
  limitations.

## 2026.11.24.2 (pre-release)

Wired CarPlay, a picture that uses every pixel of the display, and restart buttons. Most of what is new is the work
of **Valentin Radu** ([valinet's fork](https://github.com/valinet/nbt-android-auto)): the decoder `nbt_decoder` with
hardware decoding and the sharp full-width picture, the CarPlay program `nbt_carplay` with Siri, calls and the car's
microphone, the reset tool `nbt_reset`, and the way the service and the page use them. He also allowed this project
to ship them in its releases. Thank you, Valentin!

Everything in this release was tested in the developer's car (BMW F07 2014, OnePlus 7 Pro, iPhone 17 Air with
iOS 27), except three small things that were added afterwards and the installer:

- the lock against changing between an Android phone and an iPhone in one start of the head unit, with its text on
  the page;
- `nbt_decoder` rebuilt without the fork's trip computer box (decoding checked in the QNX VM);
- the frame rates as built-in defaults (the same values ran on the car, there set by two files).

The installer of this version was tested in the QNX VM (install, update, logs, uninstall in a test folder), not yet on
a car; its gateway search only against a stand-in.

**Update of 25 November:** this version was then installed with its installer in the developer's car and driven,
Android Auto and CarPlay for about an hour each, without problems. The three additions above, the lock between
Android phone and iPhone among them, were tested with it.

- **Wired CarPlay** ([docs/CARPLAY.md](docs/CARPLAY.md)): plug in an iPhone and choose
  *Multimedia → Android Auto / CarPlay*. Picture, iDrive controller, sound, Siri and calls with the car microphone,
  Apple Maps turn hints in the instrument cluster. No adapter: the NBT's own USB port and Apple chip are used.
  - **Sound like Android Auto's:** the CarPlay sound plays through the same Apple entry under Multimedia, with title,
    artist, album, cover and progress, also in the instrument cluster; skip works from iDrive, the steering wheel and
    the radio panel keys. For this the iPhone is paired by Bluetooth with **only "Audio"** enabled (Telephone 1 / 2
    off) and CarPlay is picked as the audio output on the iPhone.
  - Changes for this car and iOS 27: 16-bit NCM network format, sound into this project's sound path, titles and
    cover from iAP2, route guidance for the cluster.
- **Sharp picture, 1280 pixels wide** ([docs/DECODER.md](docs/DECODER.md)): `nbt_decoder` hands the phone's H.264 to the
  head unit's video interface directly. Every display pixel is a phone pixel (before: 800 pixels stretched to 1280),
  the phone's own 30 pictures a second, and the controller reacts faster. The picture always uses the whole display;
  the two picture modes are gone from the page.
  - **Decoder button** on the page: hardware (the car's own H.264 decoder, default after a first install) or software
    (CPU). Applies after a restart of the head unit.
  - The stock player path is still there: `touch decoder.off` in the package folder.
  - The car stream runs at 60 so that repeated pictures do not block the hand-over (was a `decoder.args` setting on
    the test car, now the default).
- **Restart NBT** button on the page (`nbt_reset`): restarts the whole head unit with a diagnostic reset through the
  car's gateway, after a confirmation. The installer looks up the gateway address and stores it (not yet tested on a
  car; without it the page says "Gateway not reachable").
- **One kind of phone per start of the head unit** (not yet tested on a car): changing between an Android phone and an
  iPhone in the same start ended the decoder and then the head unit on the test car. The service now refuses the
  second kind and the page says "Restart the NBT first".
- **USB pauses:** a session's USB reads wait 8 s instead of 2 s. Before, a read that gave up after 2 s ended the
  session before the service's own rule (5 s of silence) could apply. Failed transfers are logged
  (`AA_USB_IN_FAILED` / `AA_USB_OUT_FAILED`). Same idea as in valinet's fork; suggested by a user by mail.
- **Sound delay fixed:** the sound device now delivers 44.1 kHz. The head unit's player treated the 48 kHz stream as
  44.1 kHz, played 8 % too slow and fell behind by seconds.
- **Menu entry:** renamed to "Android Auto / CarPlay". iDrive performs each focus event only about ten times per
  start, which very likely is why the entry stopped opening Android Auto after a while on long drives; the page now
  has a pool of 400 events. Every id in the page file is unique (a doubled id made a button dead).
- **Installer:** ships `nbt_decoder`, `nbt_carplay` and `nbt_reset`, switches hardware decoding on with the first
  install, stores the gateway address, and the diagnostic logs include the decoder and CarPlay logs.
- Removed from the fork's decoder: the trip computer box over the picture (not yet tested on a car without it).

- **Licenses:** the code written for this project is now under the GNU GPL version 3 (`GPL-3.0-only`, was PolyForm
  Noncommercial), with a permission to combine it with NBT-AAD and the head unit's libraries. The NBT-AAD parts stay
  PolyForm Noncommercial, and so do the binary releases: no commercial use. Valentin Radu's programs are GPL-3.0-only
  in source and part of the binary releases under his permission of 2026-11-24. Everything is listed in
  [NOTICE.md](NOTICE.md) and [LICENSE.md](LICENSE.md).

Known limits: see [README.md](README.md#known-limitations).

## 2026.11.24 (pre-release)

The programs run in the developer's car (BMW F07 2014, OnePlus 7 Pro); built from this repository they are identical
to the ones on the car (checked 2026-11-24 with `scripts/build_all.py`). The installer itself was tested in the QNX VM
only, not yet on a car.

- **Installer:** installs the sound as
  "iPod over Bluetooth" (`nbt_aa_wms`, `nbt_ipod_tap`, `nbt_aa_ipod`, `iap.sh`) and the skip key map `mfl.map`;
  every install / update switches the sound mode on (removes `iap.off`); uninstall also stops the sound helpers;
  diagnostic logs include `iap.log`, `btipod.log`, `sound.log`. Plugin XML is written with LF line ends (as the HMI
  needs).

- **Android Auto sound through the car speakers, without Bluetooth audio from the phone:**
  - `nbt_a2i_play` plays the Android Auto media sound into the head unit's amplifier (A2I); 8 channels, the stock
    music player is paused while it plays (`sound.args`, `sound.nostop`).
  - **"iPod over Bluetooth" mode** (2026-11-24): the phone appears in iDrive as an Apple device "Android Auto" with
    title, artist, album, cover and length, also in the instrument cluster; skip works from iDrive and the steering
    wheel. Parts: `nbt_ipod_tap` (filter in front of the Bluetooth audio driver), `nbt_aa_ipod` (Apple driver stand-in),
    `nbt_aa_wms` (own SBC sound device), started by `scripts/nbt-aa-iap.sh`. The phone has to connect by Bluetooth
    while the service is already running (otherwise switch Bluetooth off and on once). Off: `touch $P/iap.off`.
  - Fixed: the music collection / media tab lost its sound because our video player ran with `-a0` in the shared
    media engine.
- **Fewer picture stalls and restarts:** video flow control and a frame-rate limit (NBT-AAD patch 0003): the phone never
  sends faster than the stock player shows; `fifo_http` waits longer for a slow player; a stalled player only restarts
  the video chain, not the session.
- **Keys:** radio panel skip keys control Android Auto media (`config/mfl.map`); media keys declared to the phone.
- **Menu entry:** more reliable focus handling (one hold event per level, fallback to the next level), accidental
  presses right after the page appears are ignored.
- **Diagnostics:** every service run keeps its logs in `$P/journal/` (newest 60), `$P/sessions.log` records why each
  session ended; `scripts/car-journal-collect.sh` fetches them in one go.
- Build: NBT-AAD patches numbered `patches/000N-*.patch`; `scripts/build_all.py` builds the new programs too.
- Past trials (iPod in the snap-in over USB, probes) moved to `experiments/ipod-usb-trials/`.

## 2026.11.10.2

Tested on the car (BMW F07 2014, OnePlus 7 Pro), including install with the installer.

- **Fewer drop-outs:** picking the "exit" icon in the Android Auto rail no longer ends the session ("connected but
  nothing works"); the projection is handed back to the phone after half a second.
- **Clean session end:** before stopping, the service now says goodbye to the phone (ByeBye). After a service restart
  the phone no longer stays stuck until Android Auto is force-stopped.
- **No false "replug the phone":** a session that ran for at least a minute no longer counts as a failed attempt.
- **More reliable menu entry:** the plugin sends at most one hold command per second (two commands 50 ms apart in the
  middle of an iDrive page animation were ignored).
- **Cluster:** smoother road shields and digits (anti-aliased), distances like "5.4" show correctly (the cluster font
  has no comma), the distance bar appears only below 1 km.
- **Diagnostics:** the restart snapshot now includes the session, decoder and video logs of the current boot.
- Fix: updating `nbt_cluster` while it was running failed ("Resource busy").
- Investigated and documented, not shipped: hardware decoding (`-wd 1`, more delay) and a map picture in the cluster
  (the 6WB cluster shows bitmaps only in the top line), see `docs/CLUSTER-HUDTERMINAL.md`.

## 2026.11.09

First release candidate: wired Android Auto with hardware video, iDrive controller, menu entry with autostart, cluster
turn-by-turn guidance, installer for Windows and Python.
