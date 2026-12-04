# The NBT's volume popup above the Android Auto picture (REQ-091 B6)

**Code complete · not car-tested.** `nbt_decoder`, `nbt_hwvideo` and `nbt_knob` change (the first two need the QNX
build); nothing goes into NBT-AAD.

**⚠ NBT system area.** Re-ordering WAL windows changes what the HMI's own layer sees. The mechanism only moves this
project's own window (one existing window's z value), never the HMI's; even so, the whole item is a `[승인요청]` item
before it is applied to a car — a wrong z can leave the iDrive page invisible or the picture behind the HMI.

## The problem

The Android Auto picture is a WAL window at **z = 1** (smaller is in front); the HMI window is **256**. The NBT draws its
translucent volume popup in the HMI layer, so while the picture is shown the popup sits **behind** it and the driver
does not see the volume.

## What this branch does

1. **`src/android_auto/volume_osd.h`** (new, plain C, host-tested) — the mechanism:
   - `osd.state` (`visible=1`, `until_ms=<monotonic ms>`) is polled by the programs that own the picture's window;
   - while it says "up", the window is ordered to `VOLUME_OSD_BEHIND_Z` (300, behind the HMI's 256), afterwards back to
     `VOLUME_OSD_FRONT_Z` (1) — **one WAL `setZOrder` per change, nothing is hidden, recreated or uploaded**;
   - a flap guard: more than 12 switches a minute means the watcher or the rule is wrong, and the picture stays in front
     (a visible picture beats a visible popup);
   - `osd.map` rule parsing for the watcher.
2. **`nbt_decoder.c`** — `window_set()` orders the window with the current decision; `window_policy()` (called on every
   read loop pass) checks `osd.state` at most every 50 ms and re-orders only when the decision changed. The proven
   behaviour (place, visible, and the A2 recover logic) is untouched.
3. **`nbt_hwvideo.cpp`** — the same for the hardware video window `0x41c`: `walShow()` uses the decision,
   `walOsdTick()` checks every 50 ms in the existing 100 ms loop.
4. **`nbt_knob.cpp`** — the watcher: `osd.map` rules name the MOST message of the volume popup for this car; a match
   writes `osd.state` with the rule's hold time. FBlock 0x15 arrives on the existing steering-wheel route; other
   FBlocks get their own route, observe-only like everything in this program.
5. **`config/osd.map`** — a template; **no rule is shipped**, because the message is not known (see below).

## Rollback

| file in the package directory | effect |
| --- | --- |
| `volume-osd.off` (or `NBT_AA_OSD=0`) | `osd.state` is ignored: the picture stays at z = 1, exactly as before |

Read by all three programs while they run (`nbt_decoder`/`nbt_hwvideo` from the next start); `osd.state` can also be
written by hand for a test (`printf 'visible=1\nuntil_ms=<now+3000>\n'`).

## What only a car can settle

1. **Which MOST message means "volume popup up"** — this is the whole missing piece and the reason no rule ships. The
   candidates and the log lines to read are in `config/osd.map`; `nbt_knob --trace` shows every message of the chosen
   FBlock.
2. **Where the popup is drawn at all** — the design note's step ①: a WAL window dump (`/opt/sys/bin/...` window list,
   or the `wal::WalHmiInterface` query the HMI libraries offer) names the popup's window/sprite id, its z and its
   visibility rule. If the popup is a *sprite* above the HMI layer rather than a window below it, z = 300 is the wrong
   lever and the sprite's own id must be ordered above the picture instead — the same `setZOrder` call with that id.
   This measurement is read-only and can be done at the next car session.
3. **The right z** (`VOLUME_OSD_BEHIND_Z`, 300 by default): it must be behind the popup and in front of nothing else.
4. **The hold time** — how long the popup stays: `osd.map`'s third value, no rebuild.
5. **Does re-ordering mid-picture disturb the video window** (a z change while the hardware capture runs)? The
   mechanism never touches the stream, but only a car shows whether the window server likes a late `setZOrder`.
6. **The fallback** the design note mentions — drawing our own translucent volume with a WAL sprite
   (`experiments/wal-overlay`) — is **not** implemented: that path (texture uploads) crashed the NVIDIA driver and the
   head unit in the 2026-11-07 experiments (`experiments/README.md`). It would need its own approval and a far better
   reason than a volume popup.
