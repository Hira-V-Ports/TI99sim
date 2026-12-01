// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
#pragma once
// ti99_api.h -- the machine (hirav/glue.cpp, hosted C++ with ti99sim's chips)
// as the frontend (TI99sim/ti99sim.cpp, freestanding) sees it (Hira-V; not part
// of ti99sim). Plain C: the two halves are built against different headers.
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// The machine, from the console's ROM (8 KiB) and GROMs 0-2 (24 KiB: three
// 8 KiB slots, 6 KiB used in each); the speech synthesizer's ROM (32 KiB), or
// null for a console without one; and where its messages go. The machine keeps
// its own copies. Nonzero if the console's ROM does not look like one (the
// reason went to `log`).
int ti99_init(const uint8_t * rom, const uint8_t * grom, const uint8_t * speech, void (*log)(const char *));

// A cartridge in the slot, as V9t9's files have it: its CPU ROM at >6000
// (`c`, 8 KiB a bank: more than 8 KiB is banks switched by a write to
// >6000 + 2 * bank), the second bank of a two-bank one (`d`, or null), and its
// GROMs from >6000 (`g`: 8 KiB a GROM, up to five). Any may be null; sizes in
// bytes. The machine is reset with it in. Nonzero if there is nothing in it.
int ti99_insert(const uint8_t * c, uint32_t c_size, const uint8_t * d, uint32_t d_size,
                const uint8_t * g, uint32_t g_size);

// Start the cartridge's program by itself: a key pressed at the title screen
// (frame kTitleKeyFrame) and 2 at the menu (kMenuKeyFrame) -- "2 FOR" the
// module's first program -- each held as a typed key is. At fixed frames, so
// a run with it is the same run every time (the host reference's too).
void ti99_autostart(int on);

// One display frame (60 Hz): the CPU's 50000 cycles (3 MHz), then the VDP's
// retrace -- the picture (ti99_bitmap) and its interrupt -- and `n` samples of
// the sound and speech (48 kHz mono), made against the CPU's time.
void ti99_frame(int16_t * audio, int n);

// The picture: TI99_W x TI99_H colour numbers (1..15; 0 is never used), the
// 256 x 192 screen in a border of the backdrop colour, TI99_W a line.
#define TI99_W 288
#define TI99_H 224
#define TI99_BORDER_X 16
#define TI99_BORDER_Y 16
const uint8_t * ti99_bitmap(void);
// The 16 colours, 0xAABBGGRR (ti99sim's first palette).
const uint32_t * ti99_palette(void);

// The keyboard: the TI's keys (TI99_K_*, ti99sim's VIRTUAL_KEY_E) that the
// host key `sym` (0-510: the frontend's own numbering, its USB usage) holds
// down -- one or two (k2 0: none) -- or lets go (down 0). hide_shift: while
// held, the TI does not see its SHIFT (a character the host types with Shift
// that the TI types without, or with FCTN). A key let go in the frame it went
// down is held a few frames more, so the TI's keyboard scan sees it.
enum {
	TI99_K_NONE, TI99_K_ENTER, TI99_K_SPACE, TI99_K_COMMA, TI99_K_PERIOD, TI99_K_DIVIDE, TI99_K_SEMICOLON,
	TI99_K_EQUALS, TI99_K_ALPHA_LOCK, TI99_K_SHIFT, TI99_K_CTRL, TI99_K_FCTN,
	TI99_K_0, TI99_K_1, TI99_K_2, TI99_K_3, TI99_K_4, TI99_K_5, TI99_K_6, TI99_K_7, TI99_K_8, TI99_K_9,
	TI99_K_A, TI99_K_B, TI99_K_C, TI99_K_D, TI99_K_E, TI99_K_F, TI99_K_G, TI99_K_H, TI99_K_I, TI99_K_J,
	TI99_K_K, TI99_K_L, TI99_K_M, TI99_K_N, TI99_K_O, TI99_K_P, TI99_K_Q, TI99_K_R, TI99_K_S, TI99_K_T,
	TI99_K_U, TI99_K_V, TI99_K_W, TI99_K_X, TI99_K_Y, TI99_K_Z,
	TI99_K_MAX
};
void ti99_keys(unsigned sym, int down, unsigned k1, unsigned k2, int hide_shift);
void ti99_alpha_lock(int on);
void ti99_release_keys(void);
// Joystick 1 or 2 (stick 0 or 1): x and y -1, 0 or 1 (y 1 is up), the fire button.
void ti99_joystick(int stick, int x, int y, int fire);

// Power off and on again, the cartridge left in (the TI's own QUIT is FCTN+=).
void ti99_reset(void);

#ifdef __cplusplus
}
#endif
