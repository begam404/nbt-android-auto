# Turns and presses must not reach the page behind Android Auto (REQ-091 B7)

**Code complete · not car-tested.** Only `libNbtAndroidAuto.so` changes (the car's HMI libraries are needed to build it);
no QNX program, no NBT-AAD patch.

**⚠ NBT system area.** Blocking the HMI's own input, or taking the controller away from it, is the head-unit side of B7
and is **not** in this branch: it needs 김현무 님's `[승인요청]` approval before a car sees it (the HMI is expected to
handle the controller; hiding input from it can leave iDrive unable to reach its own menus).

## The problem

`nbt_knob` is observe-only: it gets **copies** of the iDrive controller's messages (deliberately — nothing is ever sent
to the controller), so the HMI receives every turn, tilt and press as well. While Android Auto is in front, the plugin
keeps iDrive on an inert hold state (13..20), where the controller has nothing to do. But when iDrive left that state —
BACK climbed one level, a side panel or popup took the focus, the entry page came up — the turn or press landed in the
page behind the picture and tuned the radio or moved the map, invisibly.

## What changed

`src/idrive/hold_policy.hpp` (new, C++98, host-tested) holds the decisions; `aa_entry_plugin.cpp` uses them:

- **Back on a hold state at once.** When the hold state loses the focus while Android Auto runs, the page re-holds
  whatever took the focus (split screen, popup, entry page) as soon as 700 ms have passed — previously the split screen
  got 1.5 s and the popup was not handled at all. The page's 40-per-minute guard and its focus-event pool still bound
  this; after 40 re-holds in a minute the picture is hidden instead (iDrive the driver can at least see).
- **The safety net retries instead of hiding.** If a re-hold did not take (no hold state has the focus after 5 s), the
  page keeps the picture and tries again — up to 3 failures, 400 ms apart. Only then, or when Android Auto does not run,
  the picture is hidden. Before, one failed attempt hid the picture within 5 s and the turns went to the page *under a
  hidden picture* — the driver could not even see what moved.
- **A hard key that stays with iDrive** (MENU, MEDIA, NAV, …) still means hide: the driver asked for iDrive, and the page
  does not fight that. The history of the fight is reset.
- **Leaving the page for another iDrive function** (no hold state on screen, no entry page) is left to iDrive rather
  than pulled back.

Rollback: `knob-isolation.off` in the package directory restores the behaviour before B7 exactly (1.5 s for the split
screen, hide when the safety net runs out), read on every focus event — no rebuild.

## What only a car can settle

1. **Does the HMI hand the focus back to a hold state while a side panel or a popup is up?** If not, the picture is
   hidden after 3 tries and the old behaviour wins by itself.
2. **The 700 ms gap and the 40/min guard**: a faster re-hold may make a second tilt within a second feel "eaten"
   (the side panel opens and closes at once); a slower one lets a turn through. Both are in the code as named values.
3. **The split screen itself.** With iDrive's split screen switched off (README, installation note) there is no split
   screen window for a turn to reach; the page's re-hold is then a second line of defence rather than the first.
   Leaving it on and expecting the page to win every time is not supported.
4. **Whether the HMI's own input can be blocked at all** — the `[승인요청]` part: the HMI reads the controller directly;
   anything that hides the input from it is a system change with its own risks.
5. **A pressed knob while the picture is hidden**: `nbt_knob` does not forward presses then (releases always go through),
   so the phone never keeps a key held; a car test with the page hidden confirms it.
