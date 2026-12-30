# TI99sim.app: TI-99/Sim on Hira-V

A TI-99/4A with its 32K memory expansion and speech synthesizer, from Marc
Rousseau's [TI-99/Sim](https://www.mrousseau.org/programs/ti99sim/) 0.16.0
(GPLv2 or later, as its source files say: `LICENSE.txt`; the `ti99sim/COPYING`
upstream ships is the Library GPL's text instead). Only its chips are taken: the TMS9900
CPU (`tms9900.cpp`, `opcodes.cpp`), the TMS9901 (keyboard, joysticks, timer),
the TMS9918A VDP's registers and memory, the TMS9919 sound chip's registers,
the TMS5220 speech synthesizer, and the machine that wires them
(`ti994a.cpp`). Not its SDL frontend, its `.ctg` cartridge files, its disk
controller and disk tools, or its utilities.

| | |
|---|---|
| `ti99sim/` | the chips, as upstream, with the changes below |
| `hirav/glue.cpp` | the machine around them: the console and cartridge as memory, the VDP's picture, the sound chip's samples, the frame loop |
| `hirav/compat.cpp`, `hirav/sys.cpp` | the C library the chips call (newlib's and libstdc++'s headers, neither linked) |
| `hirav/ti99_api.h` | the machine as the frontend sees it (plain C) |
| `hirav/keymap.h` | characters as the TI's keys (shared with the host reference) |
| `ti99sim.cpp` | the frontend: window, sound, keys, files, settings |
| `host/tihost.cpp` | the same machine built for the host: the reference `emu/tests/ti99sim.sh` holds the app to |

## Status

Built for every machine (`DYN_APPS` in `software/Makefile`), and tested working
on the Tang and the Blackhole (2026-10-26). Checked in the emulator against
the host reference (`emu/tests/ti99sim.sh`); its speed on the board is not
measured. The picture is a canvas view of the machine's own size, drawn by the window manager at the
window's size, box-filtered (`software/apps/common/picture.hpp`). Drag the frame to any size: the
picture fits inside, centred, with its proportions kept; let go and the window shrinks round it.
Ctrl+F11 / Ctrl+F12 step to the next whole size down / up (¼ to 4×); it never goes below ¼ or
above 4×. It opens at the size it last had (`state.cfg` `main.w`/`main.h`), or with
`--size=WxH`, `--size=I:O` (input to output pixels: `2:1` half, `1:3` three times) or
`--size=auto` (the biggest whole size that fits the screen, 2× at most; also the first time). `--no-border` shows the VDP's 256 × 192 screen alone.

## The ROMs and modules

None are in the repo (`.gitignore`). V9t9's names: in a `roms` folder
(`/net/data/roms/ti99/`, `/local/disks/sys/data/roms/ti99/`) `994aROM.Bin` (8 KiB),
`994AGROM.Bin` (24 KiB) and, for speech, `SpchROM.Bin` (32 KiB); modules,
which are game assets, in a `modules` folder (`/net/data/assets/ti99/`,
`/local/disks/sys/data/assets/ti99/`) as `NAMEC.Bin` (ROM at >6000),
`NAMED.Bin` (its second bank) and `NAMEG.Bin` (GROMs from >6000).
`TI99sim.app MunchMn` starts it; `autostart = yes` (the default) presses a key
at the title screen and 2 at the menu.

## Changes to the chips

Every one is under `#if defined( HIRAV )` and commented `Hira-V:`
(`grep -rn Hira-V ti99sim/`), except the `sizeof` noted below.

- `common.hpp`: the byte order from the compiler (`__BYTE_ORDER__`); newlib
  and macOS have no `<endian.h>`.
- `cBaseObject.hpp/.cpp`: the reference count a plain `size_t` (the Tang's A25
  has no A extension: an atomic read-modify-write is a libcall the image
  refuses), and
  `delete this` without `try`.
- `device.cpp`: unrecognised CRU and memory accesses are not pooled in
  `std::map`s (a debugging aid; the map's tree code is in libstdc++).
- `istateobject.hpp`, `stateobject.cpp`: saved machine images are not taken
  (they need iostreams, `<filesystem>`, `from_chars`, `std::map`); the
  chips' `SaveState`/`ParseState` still link, against stubs.
- `ti994a.cpp`: the console is always given (no search for `TI-994A.ctg`);
  the retrace interval without `dynamic_cast` (no RTTI); no saved images.
- `ti994a.cpp`: a write to an odd address switches the cartridge's bank
  too (the cartridge port sees both bytes of the word); upstream drops it, and
  Protector II, Moon Patrol and Picnic Paranoia, which switch with `MOVB` to
  >7FFF, never leave bank 0.
- `opcodes.cpp/.hpp`: `HiravRun(until)` runs to a clock (a display frame's
  50000 cycles); IDLE stops at that clock and waits again from the next
  frame. `MemFlags` on the heap (a static 64 KiB array is 64 KiB of zeros in
  the image).
- `tms9900.cpp`: `MemTrapIndex` on the heap; `memset(MemFlags, ..., 0x10000)`
  rather than `sizeof(MemFlags)` (now a pointer).
- `tms5220.cpp/.hpp`: the speech ROM handed over by the frontend
  (`hirav_speech_rom`), not searched for; a FIFO that runs dry while a frame
  is read sets `m_Underflow` instead of throwing, and `ReadFrame` undoes the
  frame as upstream's `catch` does.
- `tms9900.cpp`, `tms9918a.cpp`, `tms9919.cpp`: unused includes guarded.

## What the glue does differently from ti99sim's frontend

- **One CPU thread, frame-paced.** ti99sim runs the CPU on its own thread,
  throttled to 3 MHz, with the VDP's retrace every 50000 cycles from a timer
  hook. Here the frontend runs exactly 50000 cycles a display frame
  (`HiravRun`), then the retrace -- 60.000 Hz against the TI's 59.94.
- **Sound against the CPU's clock.** The sound chip and speech synthesizer are
  rendered up to the CPU's clock at every write to either, at every speech
  read, during the speech chip's FIFO-full stall, and to the end of the frame:
  800 samples a frame, so the speech FIFO drains at the rate the CPU fills it,
  without ti99sim's audio thread.
- **The picture** is drawn whole at the retrace from video memory (Graphics
  I/II, Multicolour, Text; sprites with the four-a-line limit ti99sim works
  out), in ti99sim's first palette, transparent as the backdrop.
- **Keys** are by character (ti99sim's table); a key let go in the frame it
  went down is held three frames.
- **The TI's own keys and its joysticks** are game controls (docs/Gamepads.md,
  "TI99sim"): FCTN, CTRL, the FCTN keys by name (DEL, INS, ERASE, CLEAR, BEGIN,
  PROC'D, AID, REDO, BACK, QUIT, the arrows) and joysticks 1 and 2, bound to keys
  and/or a game controller in `controls.cfg`; Ctrl+F2 opens the dialog. Joystick 1
  defaults to the keypad, and the arrows to FCTN+E S D X.

## Open

- Disks (the disk controller, `Disk.Bin`, V9t9 `.dsk` images), save states,
  inverted (379-style) bank switching.
