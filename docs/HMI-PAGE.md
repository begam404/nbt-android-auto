# The "Android Auto" page in iDrive (HMI plugin)

`libNbtAndroidAuto.so` (source: `src/idrive/aa_entry_plugin.cpp`, page: `src/idrive/NbtAndroidAuto.xml`) puts one entry
under **Multimedia** and, while Android Auto runs, keeps iDrive in an inert "hold" state so the controller and the hard
keys reach the phone. That part is car-proven (2026-11-07 .. 11-25); this page documents what the entry says and how
the texts of the page are built. **The parts marked "not car-tested" below are code only.**

## What the page shows

| page | purpose |
| --- | --- |
| 10 | entry page: connection status, "Android Auto neu starten", "Decoder: software/hardware", "NBT neu starten" |
| 13 .. 20 | nested hold states (nothing selectable); focus event 52 goes to the deepest |
| 30 | decoder button: switches `decoder.hw`, back to 10 |
| 32 | Android Auto service restart ("… startet neu") |
| 33 / 34 | "NBT neu starten" asks; reaching 34 runs `nbt_reset` |

The picture itself is not drawn by the page: `nbt_hwvideo` / `nbt_decoder` show the phone's video in front of the HMI
(see `docs/HW-VIDEO-PATH.md`, `docs/DECODER.md`).

## The entry name (REQ-091 B8, code complete, not car-tested)

Until now the entry always said **"Android Auto / CarPlay"**, whatever was plugged in. Now:

- `native_service` writes the kind of the phone it last saw into `/fs/ram3/nbt-aa-state`:
  `kind=android` (an Android phone in normal or accessory mode), `kind=carplay` (an iPhone while CarPlay mode is on:
  `nbt_carplay` in the runtime folder, decoder mode, no `carplay.off`) or `kind=none`.
- The plugin reads that line while its page is open (`entry_label.hpp`) and renames the entry and the page title with
  `updateModel(3, TextID(id))`: **Android Auto** (text id 15), **Apple CarPlay** (text id 16), and the old combined
  name (text id 1) while no phone has been seen or when the file has no `kind=` line (an older `native_service`).
- The name therefore follows the *last* phone of this start of the head unit. The Multimedia list shows the renamed
  entry from the next time the list is drawn; the first open after boot still shows the old name.

**Rollback:** `touch /var/opt/hmi/data/rw/NbtAndroidAutoRT/entry-label.off` keeps the combined name for ever (no
rebuild, no restart of the service; the plugin reads the file on every status poll).

## Texts and languages (`make_aa_entry_resources.py`)

`python src/idrive/make_aa_entry_resources.py <out>` writes `NbtAndroidAuto.xml`, the manifest,
`NbtAndroidAuto_ALL_Texts.zip` and an empty image zip.

- The text zip has one file per language, header `100000=<language>`. Languages: `de, en-UK, en-US, es-US, es-ES,
  fr-FR, fr-CA, it, pt, ru` (the original set) **and `ko`** (REQ-091 B8).
- Every language carries **the same ids** (the generator refuses to build otherwise): ids 2..14 and 19..30 are the
  status and button lines, 15/16 are the two brand names, 1 is the combined name.
- Korean is a full translation. The HMI's own font may not contain Hangul: if the car shows boxes, the Korean file
  still keeps the brand names in Latin (15/16) and the rest can be turned back by removing `ko` from `languages` —
  nothing else changes. **A car with a Korean HMI is needed to settle this** (not car-tested).
- One text id the plugin switches to but the zip lacks would show a blank label, so
  `tests/host/check_hmi_resources.py` cross-checks every `kTxt…` id in the plugin against every language.

## What only a car can settle

1. Does `updateModel(3, …)` rename the Multimedia **entry button** (not only the page title)? The model is the app's
   title model; the page title does change in the HMI reference design, the entry button is the open question.
2. Does the Korean text render in the HMI font (see above)?
3. Does the entry list redraw with the new name after the first open, and does it keep the name across an iDrive
   restart of the page?

## Checks on a PC

```sh
sh tests/host/run.sh            # includes b8_label_test.cpp and check_hmi_resources.py
sh tests/host/check_plugin.sh   # compiles the plugin file against the QNX spawn.h stub (no HMI libraries)
```

## Licences

The page, the plugin and the generator are GPL-3.0-only; the controller/MOST reference code under
`src/android_auto/knob/ref` stays PolyForm-Noncommercial-1.0.0 with its notices; `NOTICE.md` and `LICENSE.md` are
unchanged.
