#pragma once
// keymap.h -- a character typed on the host as the TI-99/4A's keys (Hira-V;
// not part of ti99sim). The TI types by character, as ti99sim's own keyboard
// does (src/sdl/ti994a-sdl.cpp, KeyPressed: its table, here): a character the
// TI has on a key is that key, with SHIFT or FCTN where the TI's keyboard puts
// it ("-" is SHIFT+/, "[" is FCTN+R). Shared by the app (ti99sim.cpp) and the
// host reference (host/tihost.cpp), so the table is tested on the host. No
// headers: both halves include it.
#include "ti99_api.h"

struct Ti99Keys {
	unsigned k1, k2;		// TI99_K_*; k2 TI99_K_NONE for one
};

// The keys for `ch` (ASCII); false for a character the TI has no key for.
// A capital is SHIFT and the letter: right with or without Alpha Lock.
static inline bool ti99_keys_for(unsigned ch, Ti99Keys * out)
{
	struct Entry { unsigned char ch, k1, k2; };
	static const Entry table[] = {
		{ '\'', TI99_K_FCTN,  TI99_K_O },         { ',',  TI99_K_COMMA,  0 },
		{ '<',  TI99_K_SHIFT, TI99_K_COMMA },     { '.',  TI99_K_PERIOD, 0 },
		{ '>',  TI99_K_SHIFT, TI99_K_PERIOD },    { ';',  TI99_K_SEMICOLON, 0 },
		{ ':',  TI99_K_SHIFT, TI99_K_SEMICOLON }, { '_',  TI99_K_FCTN,   TI99_K_U },
		{ '|',  TI99_K_FCTN,  TI99_K_A },         { '=',  TI99_K_EQUALS, 0 },
		{ '+',  TI99_K_SHIFT, TI99_K_EQUALS },    { '~',  TI99_K_FCTN,   TI99_K_W },
		{ '"',  TI99_K_FCTN,  TI99_K_P },         { '?',  TI99_K_FCTN,   TI99_K_I },
		{ '/',  TI99_K_DIVIDE, 0 },               { '-',  TI99_K_SHIFT,  TI99_K_DIVIDE },
		{ '[',  TI99_K_FCTN,  TI99_K_R },         { ']',  TI99_K_FCTN,   TI99_K_T },
		{ '{',  TI99_K_FCTN,  TI99_K_F },         { '}',  TI99_K_FCTN,   TI99_K_G },
		{ ' ',  TI99_K_SPACE, 0 },                { '!',  TI99_K_SHIFT,  TI99_K_1 },
		{ '@',  TI99_K_SHIFT, TI99_K_2 },         { '#',  TI99_K_SHIFT,  TI99_K_3 },
		{ '$',  TI99_K_SHIFT, TI99_K_4 },         { '%',  TI99_K_SHIFT,  TI99_K_5 },
		{ '^',  TI99_K_SHIFT, TI99_K_6 },         { '&',  TI99_K_SHIFT,  TI99_K_7 },
		{ '*',  TI99_K_SHIFT, TI99_K_8 },         { '(',  TI99_K_SHIFT,  TI99_K_9 },
		{ ')',  TI99_K_SHIFT, TI99_K_0 },         { '\\', TI99_K_FCTN,   TI99_K_Z },
		{ '`',  TI99_K_FCTN,  TI99_K_C },         { '\r', TI99_K_ENTER,  0 },
		{ '\n', TI99_K_ENTER, 0 },
	};
	if (ch >= 'a' && ch <= 'z') { out->k1 = TI99_K_A + (ch - 'a'); out->k2 = TI99_K_NONE; return true; }
	if (ch >= 'A' && ch <= 'Z') { out->k1 = TI99_K_SHIFT; out->k2 = TI99_K_A + (ch - 'A'); return true; }
	if (ch >= '0' && ch <= '9') { out->k1 = TI99_K_0 + (ch - '0'); out->k2 = TI99_K_NONE; return true; }
	for (const Entry & e : table) {
		if (e.ch == ch) { out->k1 = e.k1; out->k2 = e.k2; return true; }
	}
	return false;
}

// Whether the TI should not see a SHIFT the host holds while it types `ch`
// with these keys: it is not a letter (whose SHIFT is the case), and the TI
// types it without SHIFT, or with FCTN (", ?, and the like: Shift on the host,
// FCTN on the TI).
static inline bool ti99_hides_shift(unsigned ch, const Ti99Keys & keys)
{
	const bool letter = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
	return !letter && keys.k1 != TI99_K_SHIFT;
}
