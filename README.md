# TI99sim

`TI99sim.app` ("TI-99/Sim"): a Texas Instruments TI-99/4A with its 32K memory expansion and
speech synthesizer, in a window, for Hira-V. It is Marc Rousseau's TI-99/Sim (its chips) with a
Hira-V frontend.

This repository is one of the "Hira-V Ports": a program another project wrote, made to run on
Hira-V as an app bundle. Hira-V's `software/ports/README.md` describes them all.

## Upstream

| | |
|---|---|
| Project | Marc Rousseau's TI-99/Sim: <https://www.mrousseau.org/programs/ti99sim/> |
| Version | 0.16.0 (upstream's release of 2020-05-25) |
| Taken | the chips, in `ti99sim/`: the TMS9900 CPU, the TMS9901, the TMS9918A VDP's registers and memory, the TMS9919 sound chip's registers, the TMS5220 speech synthesizer, the machine that wires them (`ti994a.cpp`), and upstream's `COPYING` |
| Not taken | the SDL frontend, `.ctg` cartridge files, the disk controller and disk tools, the utilities |

## Licence

GPL-2.0-or-later, as every source file's notice says: [LICENSE.txt](LICENSE.txt) has the full GPL
version 2 text. Note: the `COPYING` upstream ships, kept at
[ti99sim/COPYING](ti99sim/COPYING), is the GNU *Library* GPL version 2, not the GPL; LICENSE.txt
follows the source files' notices. Linked into one program with Hira-V's glue, `TI99sim.app` as a
whole is GPL. Hira-V's own files here (the table below) are under the Mozilla Public License 2.0 (MPL-2.0), as is the Hira-V SDK the port builds against; each of their source files carries MPL-2.0's notice, and the MPL-2.0 text is at the end of LICENSE.txt. `hirav/glue.cpp`, `hirav/keymap.h` also hold code or tables taken from upstream, so they carry no MPL notice; LICENSE.txt says why. MPL-2.0 is compatible with the GPL (it names the GPL as a Secondary License, MPL-2.0 §3.3), so these files can be part of the GPL app, which is distributed under the GPL with its full source.

## What Hira-V changed and added

Changes inside `ti99sim/` are described in [README.hira-v.md](README.hira-v.md), "Changes to the
chips". Hira-V added:

| File | What |
|---|---|
| `ti99sim.cpp` | the frontend: the window, sound, keys, files, settings |
| `hirav/glue.cpp` | the machine around the chips: console and cartridge as memory, the VDP's picture, the sound chip's samples, the frame loop |
| `hirav/compat.cpp`, `hirav/sys.cpp` | the C and C++ library pieces the chips call (newlib's and libstdc++'s headers, neither linked) |
| `hirav/ti99_api.h` | the machine as the frontend sees it (plain C) |
| `hirav/keymap.h` | characters as the TI's keys (shared with the host reference) |
| `host/tihost.cpp` | the same machine built for a PC: the reference `emu/tests/ti99sim.sh` holds the app to |
| `TI99sim.app/`, `icon.txt` | the bundle's skeleton (`info.cfg`, strings) and its icon |

## Building

Not on its own: this repository is a submodule of Hira-V, at `software/ports/TI99sim`, and is
built only as part of Hira-V. It needs Hira-V's headers (`software/include/`), its libraries
(`software/lib/NAME/`, included as `"NAME/NAME.hpp"`) and its `software/Makefile`.

- Fetch it with Hira-V: `git clone --recurse-submodules`, or `git submodule update --init
  software/ports` in a clone. A port that is not checked out is left out of the build
  (`PORTS_ABSENT`).
- Hira-V's `software/Makefile` builds it with the other apps (`make -C software apps`; also
  `all`, `disk`, `install-apps`, `install-disk`). There it is the program `ti99sim`
  (`PORT_PROGS`: `ti99sim:TI99sim`) and the bundle `TI99sim.app`; its rules are the section headed
  TI99SIM.
- Products: `software/build_out/<config>/ports/TI99sim/` (the objects, `ti99sim.elf`, `ti99sim.bin`,
  the bundle `TI99sim.app`), and the zar bundle the installs put on a card,
  `software/build_out/<config>/apps/packed/TI99sim.app`.
- Its base settings are Hira-V's `software/disk/config/TI99sim/app.base.cfg`; its emulator test
  is `emu/tests/ti99sim.sh`.

## Machines

Built for every Hira-V machine (`DYN_APPS` in Hira-V's `software/Makefile`): the Tang (Andes A25, RV32), the Blackhole (X280), the Pioneer (SG2042), the VisionFive 2 (JH7110) and the SpacemiT K3. Hira-V's `software/ports/README.md` records it as tested working on the Tang and the Blackhole (2026-10-26).

## ROMs and data

The console's ROM and GROM and, for speech, the speech ROM, under V9t9's names (`994aROM.Bin`,
`994AGROM.Bin`, `SpchROM.Bin`), in the settings' `roms` folders: `/net/data/roms/ti99/`, then
`/local/disks/sys/data/roms/ti99/`. Modules (game cartridges) as V9t9 files (`NAMEC.Bin`, `NAMED.Bin`,
`NAMEG.Bin`) in the `modules` folders: `/net/data/assets/ti99/`, then `/local/disks/sys/data/assets/ti99/`. None
are in this repository (`.gitignore` keeps out `roms/`, `*.Bin`, `*.bin`, `*.dsk`).

ROMs, disk images and game data are never committed to this repository.

## Status and limits

- Checked in the emulator against the host reference (`emu/tests/ti99sim.sh`); its speed on the
  board is not measured.
- Not yet: disks (the disk controller, `Disk.Bin`, `.dsk` images), save states, inverted
  (379-style) bank switching.

## Using it

```
TI99sim                     the console's title screen (TI BASIC)
TI99sim MunchMn             the module MunchMnC.Bin / MunchMnD.Bin / MunchMnG.Bin
TI99sim --3x Parsec         the picture 1 to 4 times as big (--1x .. --4x); --no-border: the screen alone
```

### Settings

`/local/disks/sys/config/TI99sim/app.cfg` over `app.base.cfg`: `roms` (folders the console's ROM and GROM, and
the speech ROM, are looked for in), `modules` (folders a module's name is looked for in),
`autostart` (`yes`: a module's program started by itself).

### The keyboard

Characters, as ti99sim's own keyboard types them: a character the TI has on a key is that key,
with SHIFT or FCTN where the TI puts it (`-` is SHIFT+/, `?` is FCTN+I). Caps Lock is ALPHA LOCK.
Enter is ENTER.

### The controls

The TI's own keys and both joysticks are game controls (Hira-V's docs/Gamepads.md, "TI99sim"), each bound
to keys and/or a game controller's controls, in `/local/disks/sys/config/TI99sim/controls.cfg` over
`controls.base.cfg`. **Ctrl+F2** opens the Controls dialog. A key bound to a function is the
function's, not typed.

| Function | Default key |
|---|---|
| FCTN | Left Alt |
| CTRL | Left Ctrl |
| Up, Down, Left, Right (FCTN+E, X, S, D) | the arrows |
| DEL (FCTN+1), INS (FCTN+2) | Delete, Insert |
| ERASE, CLEAR, BEGIN, PROC'D (FCTN+3 – 6) | F3 – F6 |
| AID (FCTN+7) | Tab |
| REDO (FCTN+8) | F8 |
| BACK (FCTN+9) | Esc |
| QUIT (FCTN+=) | F11 |
| Joystick 1 up, down, left, right, fire | keypad 8, 2, 4, 6, 0 |
| Joystick 2 up, down, left, right, fire | none |

Keys bound to no function keep the app's own table: right Alt and Windows are FCTN, Right Ctrl
CTRL, Backspace FCTN+S, F1 – F10 FCTN+1 – FCTN+0.

### The app's own keys

| Key | |
|---|---|
| Ctrl+F2 | the Controls dialog |
| F12 | reset (power off and on, the module left in) |
| Pause | pause |
| Ctrl+F11 / Ctrl+F12 | the picture a whole size smaller / bigger |

## More

- [README.hira-v.md](README.hira-v.md): how it was ported, what the glue does
- [docs/TI99sim_Porting.md](docs/TI99sim_Porting.md): what the port taught
