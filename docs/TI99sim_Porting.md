# Porting TI-99/Sim to Hira-V: what we learned

`TI99sim.app` ("TI-99/Sim") is a TI-99/4A with the 32K memory expansion and
the speech synthesizer, from Marc Rousseau's TI-99/Sim 0.16.0. In the
emulator it is pixel-exact and sample-exact against the same chips built for
the host, speech included. A display frame's emulation takes **1.9 ms of its
16.7 ms** (about 11% of the A25's instructions), with no optimisation. The
code and its README are in `software/ports/TI99sim/`; the test is
`emu/tests/ti99sim.sh`.

This is the fourth emulator port, after QuickNES, chips' C64 and Frodo
(`software/ports/QuickNES/docs/QuickNES_Porting.md`, `software/ports/ChipsC64/docs/ChipsC64_Porting.md`,
`software/ports/FrodoC64/docs/FrodoC64_Porting.md`). What carried over unchanged is only named here.

**Status (2026-10-26).** Built for both machines, the Tang (A25, RV32) and the
Blackhole (X280, RV64), and tested working on both (2026-10-26). The figures
here are the Tang's, from the emulator, not measured on the board.
Scaling is done (the window manager's, `software/apps/common/picture.hpp`: any size, Ctrl+F11 /
Ctrl+F12 steps, `--size`, overscan cropped by Alt+F11); open items in §9.

---

## 1. Taking the chips, not the program

TI-99/Sim is a whole program: an SDL frontend, its own cartridge format
(`.ctg`, LZW-compressed, made by its `mkcart`/`convert` tools), a disk
controller with half a dozen image formats, and tools. The chips are a small
part of it, and they were all that was wanted: the CPU, the 9901, the VDP's
registers and memory, the sound chip's registers, the speech chip, and
`cTI994A`, which wires them. Ten `.cpp` files of the core.

Two of the "chips" turned out to be half-chips. **The VDP draws nothing**:
`cTMS9918A` keeps registers and memory and works out the sprites' limits;
the picture is the SDL subclass's. **The sound chip makes no sound**:
`cTMS9919` decodes register writes into frequencies and attenuations; the
synthesis is in the SDL subclass, in float, in an audio callback. Both were
written again in `hirav/glue.cpp` (§4, §5). **Look at what a class actually
does before taking it as "the chip".**

The cartridge was replaced too: `cHiravCartridge` builds the console (ROM,
GROMs 0-2, the 32K expansion as RAM regions) and the cartridge (V9t9's
`C`/`D`/`G` files) straight into the memory regions `cTI994A` maps. That
took `cartridge.cpp`, LZW, `std::regex` and `std::filesystem` out of the port
entirely.

## 2. The library, again

Frodo's method held: hosted C++20 against newlib's and libstdc++'s headers,
neither linked, `nm -u` as the to-do list. What was new:

- **`std::atomic` in the base class.** Every object's reference count was a
  `std::atomic<size_t>`. This target is built without the A extension (an
  AMO on a cold line hangs the core), so an atomic read-modify-write is a
  libcall, and the image refuses it. One thread runs the machine: a plain
  count.
- **`std::map` is not header-only.** `_Rb_tree_insert_and_rebalance` and
  `_Rb_tree_increment` are compiled into libstdc++. Used only for debugging
  pools in `cDevice` and for saved images; both are out.
- **Exceptions as control flow.** The speech chip's FIFO reader throws when
  the FIFO runs dry mid-frame and `ReadFrame` catches it to undo the frame.
  Without exceptions: a flag set where it threw, and the catch's work done
  after the frame's body (which still reads, getting zeros, and is thrown
  away).
- **`dynamic_cast` with `-fno-rtti`** is a compile error, not a link error:
  easy to find. One, for the refresh rate.
- **newlib's `<ctype.h>` and `<endian.h>`:** no `<endian.h>` (the compiler
  knows the byte order); and `_P`/`_D` are ctype macros, which matters for
  the next port (mii's 65c02 has registers by those names).
- **`.bss` is in the image**, as Frodo found: `MemFlags`, `MemTrapIndex` and
  the picture, 192 KiB of zeros, to the heap. 425 KB became 230 KB (the zar
  bundle 128 KB).

## 3. The clock: one frame, 50000 cycles

The TI's VDP runs at 59.94 Hz; the display at 60.000. One TI frame a display
frame, the CPU's 3 MHz divided among them: exactly 50000 cycles, 0.1% fast.
ti99sim's CPU thread runs free with a timer hook every 256 instructions;
here `HiravRun(until)` (a few lines in `opcodes.cpp`) runs instructions to a
clock, and the frame loop calls the VDP's retrace itself. **IDLE** waited
forever for an interrupt, which only the frame loop can now deliver: it
stops at the frame's end with the PC put back on it.

The display is the clock (`WM_EV_FRAME`), as in every port since QuickNES.

## 4. Sound against the CPU's clock -- and the speech chip's two threads

ti99sim makes sound on SDL's audio thread. The speech chip leans on that: its
audio callback drains the 16-byte FIFO while the CPU thread fills it; when the
FIFO is full the CPU "sleeps" (`iComputer::Sleep`), when it is short the
callback "wakes" the CPU. On one thread, that conversation has to happen in
emulated time.

**The answer: render up to the CPU's clock whenever something can tell.**
`cHiravTI994A` overrides the sound write, the speech write, the speech read
(the CPU polls the FIFO's status) and `Sleep` (the FIFO-full stall), and each
first renders sound and speech up to the CPU's current cycle (its share of
the frame's 800 samples), then does the access. So the FIFO drains at the
rate it would on the hardware, and the status the CPU reads is true. Parsec's
and Alpiner's speech come out sample-exact against the host.

The sound chip itself: three square waves and noise, each sample the average
of the output over its time (a tone above 24 kHz comes out as its level, not
a whine); ti99sim's volume table (2 dB steps) and MESS's noise register, as
upstream. All integer: `acc / 8` keeps the product in 32 bits.

## 5. The picture

Drawn whole at the retrace from video memory: Graphics I and II (through the
tables' masks, as ti99sim's), Multicolour, Text, and the illegal M1+M2 mode
as ti99sim draws it; sprites with the four-a-line limit `cTMS9918A` works out
at the retrace. Transparent is the backdrop, and a backdrop of 0 black, as
upstream's palette code has it. 288 x 224 with a 16-pixel border, a fixed
16-colour `WM_INDEXED8` palette: nothing like QuickNES's palette regions is
needed.

## 6. Keys by character

The TI types by character, and so does ti99sim's keyboard: `"` is FCTN+P,
`-` is SHIFT+/. The kernel gives the character on a press (and nothing on a
release), so a press maps its character to TI keys **under the scan code**,
and the release lets go of whatever that code holds (the 9901's own
`VKeysDown(sym, ...)` / `VKeyUp(sym)` do exactly this). The table is in
`hirav/keymap.h`, shared with the host reference, so typing is tested on the
host. Caps Lock is ALPHA LOCK. Taps are held three frames (QuickNES §6).

## 7. Testing

- **The host reference** (`host/tihost.cpp`): the same chips and glue, frame
  by frame; every picture (`TIHOST_RGB`) and sample; typing.
  `qn_check.py frames` now takes a picture size.
- **The host must draw the same random numbers.** Parsec's sound failed by
  thousands of LSBs while every picture matched: the speech chip's unvoiced
  sounds come from `rand()`, and the host's libc `rand` is not the app's.
  `tihost.cpp` defines the app's LCG. A reference is only exact if every
  input is the same, including the ones the library supplies.
- **A still picture cannot be anchored.** The order check needs a picture
  seen once in the host's run; the title screen and a module's title stand
  still for 20 s and more. The title is compared as one picture; modules run
  40 s, into their attract modes.
- **Every module boots to the title screen**, and needs a key and 2. Typing
  them by PS/2 at seconds after the app's start lands on different frames
  than the host's typing, and Parsec's play depends on when: pictures
  diverged at a few places. So the app got **autostart** (a key at frame 90,
  2 at frame 150, from the glue): the same on the host and the board, and
  what a user wants from `TI99sim.app Parsec` anyway.
- **The window's place** is fixed by its size: (96, 31) on the 480 x 272 LCD,
  its close box at (379, 19) -- not QuickNES's (the test's offsets were
  copied, and the first close click missed).
- **Prove it fails**: the frame check failed while the modules sat on their
  title screens; the sound check failed on the `rand` difference.

## 8. Rules worth keeping

1. **Take the chips, not the program**, and check what each class really does.
2. **`std::atomic`, `std::map`, `dynamic_cast` and `throw`** are the new items
   on the list of what a hosted core cannot have here.
3. **A device that talks to another thread** (the speech FIFO) becomes
   rendering up to the CPU's clock at every access that can observe it.
4. **Give the reference every input**: random numbers, key timing.
5. **Deterministic automation beats scripted typing** for tests, and is often
   a feature.

## 9. Open items

- **Disks**: the disk controller (`Disk.Bin`), V9t9 `.dsk` images (Adventure
  with Pirate.Dsk, Editor/Assembler, TI-Writer). ti99sim's `ti-disk.cpp` needs
  its disk-image classes; a sector-dump `iDiskMedia` would do.
- **The Tang board's margin**: it works there (2026-10-26), but as with every
  port, the margin is measured in instructions.
- Save states, inverted bank switching, joystick 2.
