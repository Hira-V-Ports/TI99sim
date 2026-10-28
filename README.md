# TI99sim

`TI99sim.app`: a Texas Instruments TI-99/4A, Marc Rousseau's ti99sim with a Hira-V frontend. How
it was ported and its internals: [README.hira-v.md](README.hira-v.md). Source: `ti99sim.cpp` (the
frontend), `hirav/glue.cpp` and `hirav/keymap.h` (the glue, the keyboard's characters),
`ti99sim/` (upstream).

```
TI99sim                     the console's title screen (TI BASIC)
TI99sim MunchMn             the module MunchMnC.Bin / MunchMnD.Bin / MunchMnG.Bin
TI99sim --3x Parsec         the picture 1 to 4 times as big (--1x .. --4x); --no-border: the screen alone
```

## Settings

`/sd/config/TI99sim/app.cfg` over `app.base.cfg`: `roms` (folders the console's ROM and GROM, and
the speech ROM, are looked for in), `modules` (folders a module's name is looked for in),
`autostart` (`yes`: a module's program started by itself).

## The keyboard

Characters, as ti99sim's own keyboard types them: a character the TI has on a key is that key,
with SHIFT or FCTN where the TI puts it (`-` is SHIFT+/, `?` is FCTN+I). Caps Lock is ALPHA LOCK.
Enter is ENTER.

## The controls

The TI's own keys and both joysticks are game controls (docs/Gamepads.md, "TI99sim"), each bound
to keys and/or a game controller's controls, in `/sd/config/TI99sim/controls.cfg` over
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

## The app's own keys

| Key | |
|---|---|
| Ctrl+F2 | the Controls dialog |
| F12 | reset (power off and on, the module left in) |
| Pause | pause |
| Ctrl+F11 / Ctrl+F12 | the picture a whole size smaller / bigger |
