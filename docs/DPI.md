# Picture size (dpi) of the Android Auto page — the DPI button (REQ-091 B10)

**Code complete, not car-tested.** The button exists on page 10 of the HMI page, writes the same files `boot.sh`
already reads, and needs no new program on the head unit.

## Where the value goes

`scripts/nbt-aa-boot.sh` decides the phone's dpi at every start of the service:

1. `DPI=140` (no file),
2. `$P/vid.dpi` (one line, e.g. `140`) if it exists,
3. with a picture mode on (`anamorph`, `center800`, `split800` — `anamorph` is the default) `DPI=150`, then
   `$P/mode.dpi` if it exists,
4. `NBT_VID_DPI=$DPI` is handed to `native_service` (which passes the canvas to the phone).

The decoder picture path (`nbt_decoder`, `decoder.mode`) draws a fixed 1280×720 → 1280×480 picture: the dpi never
reaches the phone there, so the button is **inactive** on that path and says so.

## The button

- Page 10 → **DPI (current value)** → inert page 31. The focus handler on page 31 cycles
  **120 → 140 → 150 → 160 → 120**, writes **both** `$P/vid.dpi` and `$P/mode.dpi` (the second wins in the picture
  modes, the first in the classic picture; neither file existed before, so nothing is overwritten that the driver did
  not set), shows the new value on the button and the note **"Restart the service"** on page 31, then returns to
  page 10. The restart button there ("Android Auto neu starten") starts the service with the new dpi; the head unit
  does not have to restart.
- No file yet: the button says **"DPI: default"** (140, or 150 in a picture mode).
- On the decoder path the note is **"No effect with decoder"** and nothing is written.
- The button is on the page as a plain component; a press within 4 s after a BACK (the running session owns the
  controller then) is ignored like the other buttons.

**Rollback:** `touch /var/opt/hmi/data/rw/NbtAndroidAutoRT/dpi-button.off` — the page then only says
**"DPI button off"** and writes nothing; the old value in `vid.dpi`/`mode.dpi` (or no files) applies as before.
Deleting both files returns to the built-in defaults; no rebuild, no restart of the head unit.

## What only a car can settle

1. Do the four values fit the driver's taste (120 may be too small on the 1280×480 display, 160 large)? The list is
   one `switch` in `src/idrive/dpi_menu.hpp`.
2. Does the phone accept a dpi change after the service restart without a replug (the canvas is renegotiated at
   session start)?
3. Does the "DPI" button redraw its value in the Multimedia list as well, or only on the page (same question as the
   entry name in `docs/HMI-PAGE.md`)?

## Checks on a PC

```sh
sh tests/host/run.sh             # b10_dpi_test.cpp (26 checks) and check_dpi_page.py (579 checks)
sh tests/host/check_plugin.sh    # the plugin file compiles (QNX spawn.h stub, no HMI libraries)
```

## Merge note (REQ-091 B8)

The button's eight text ids (31..38) are added by the generator outside the language dictionaries, with their own
Korean lines (`DPI_KOREAN`). Merged with REQ-091 B8 (Korean page texts) nothing has to be edited by hand; alone, the
Korean dictionary is simply not used.

## Licences

GPL-3.0-only for the new code; the page files keep their notices; `LICENSE.md`, `NOTICE.md` and the PolyForm code
under `src/android_auto/knob/ref` are unchanged.
