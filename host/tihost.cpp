// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// tihost.cpp -- TI99sim.app's machine built for the host: the reference the
// app's pictures and sound are held to (Hira-V; not part of ti99sim). The same
// chips and glue (hirav/glue.cpp) as the app, run the way the app runs them:
// a display frame at a time, 800 samples a frame.
//
//   c++ -O2 -std=gnu++20 -w -DHIRAV -ITI99sim/hirav -ITI99sim/ti99sim \
//       TI99sim/ti99sim/*.cpp TI99sim/hirav/glue.cpp TI99sim/host/tihost.cpp -o tihost
//   ./tihost ROMDIR FRAMES [MODULE|-] [OUT] [TYPE]
//
// ROMDIR: 994aROM.Bin, 994AGROM.Bin, and SpchROM.Bin if there is one (V9t9's
// names; any case). MODULE: a module's files without their last letter and
// .Bin (MODULES/MunchMn for MunchMnC.Bin, MunchMnG.Bin). OUT (default
// "tihost"; started by itself -- ti99_autostart -- unless TIHOST_NO_AUTOSTART
// is set): OUT.ppm the last picture, OUT.raw every sample (s16 mono 48 kHz),
// OUT.txt a hash of each picture. TYPE: typed from frame TIHOST_TYPE_AT (600),
// a character every 12 frames ("|" is ENTER, "~N" waits N frames).
// TIHOST_SNAP=N: OUT-FRAME.ppm every N frames. TIHOST_RGB=1: OUT.rgb, every
// picture (RGB, TI99_W x TI99_H), for emu/tests/qn_check.py frames. TIHOST_KEY=FRAME:CH holds one
// key (CH a character, or "1".."9" for joystick 1's directions on the keypad,
// "0" fire) for 30 frames at FRAME; several, separated by commas.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <string>
#include <vector>
#include <dirent.h>
#include <strings.h>
#include "ti99_api.h"
#include "keymap.h"

void (*hirav_compat_log)(const char *) = nullptr;

// The app's rand (hirav/compat.cpp), not the host's: the speech chip's
// unvoiced sounds are made from it, so the reference must draw the same
// numbers. Defined in the program, it is the one the chips call.
static uint32_t s_rand = 1;
extern "C" int rand(void) { s_rand = s_rand * 1103515245u + 12345u; return int((s_rand >> 16) & 0x7fff); }
extern "C" void srand(unsigned seed) { s_rand = seed; }

static void say(const char * s) { fprintf(stderr, "%s\n", s); }

// A file in `dir` named `name` in any case.
static std::vector<uint8_t> slurp_ci(const std::string & dir, const std::string & name)
{
	std::vector<uint8_t> data;
	DIR * d = opendir(dir.c_str());
	if (!d) return data;
	std::string found;
	while (dirent * e = readdir(d)) if (!strcasecmp(e->d_name, name.c_str())) { found = dir + "/" + e->d_name; break; }
	closedir(d);
	if (found.empty()) return data;
	FILE * f = fopen(found.c_str(), "rb");
	if (!f) return data;
	fseek(f, 0, SEEK_END);
	data.resize(size_t(ftell(f)));
	fseek(f, 0, SEEK_SET);
	if (fread(data.data(), 1, data.size(), f) != data.size()) data.clear();
	fclose(f);
	return data;
}

static void write_ppm(const std::string & path)
{
	FILE * f = fopen(path.c_str(), "wb");
	if (!f) return;
	fprintf(f, "P6\n%d %d\n255\n", TI99_W, TI99_H);
	const uint8_t * p = ti99_bitmap();
	const uint32_t * pal = ti99_palette();
	for (int i = 0; i < TI99_W * TI99_H; i++) {
		const uint32_t c = pal[p[i] & 15];
		const uint8_t rgb[3] = { uint8_t(c), uint8_t(c >> 8), uint8_t(c >> 16) };
		fwrite(rgb, 1, 3, f);
	}
	fclose(f);
}

static void write_rgb(FILE * f)
{
	const uint8_t * p = ti99_bitmap();
	const uint32_t * pal = ti99_palette();
	static uint8_t line[TI99_W * TI99_H * 3];
	for (int i = 0; i < TI99_W * TI99_H; i++) {
		const uint32_t c = pal[p[i] & 15];
		line[3 * i] = uint8_t(c); line[3 * i + 1] = uint8_t(c >> 8); line[3 * i + 2] = uint8_t(c >> 16);
	}
	fwrite(line, sizeof line, 1, f);
}

static uint32_t hash_picture()
{
	uint32_t h = 2166136261u;
	const uint8_t * p = ti99_bitmap();
	for (int i = 0; i < TI99_W * TI99_H; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}

// A host key: a character (by keymap.h), or a keypad digit for the joystick.
static void press(char ch, bool down, unsigned sym)
{
	if (ch >= '0' && ch <= '9' && sym >= 400) {		// TIHOST_KEY joystick
		static const int dx[10] = { 0, -1, 0, 1, -1, 0, 1, -1, 0, 1 };
		static const int dy[10] = { 0, -1, -1, -1, 0, 0, 0, 1, 1, 1 };
		const int k = ch - '0';
		ti99_joystick(0, down ? dx[k] : 0, down ? dy[k] : 0, down && k == 0);
		return;
	}
	Ti99Keys keys;
	if (!ti99_keys_for((unsigned char)(ch == '|' ? '\r' : ch), &keys)) return;
	ti99_keys(sym, down, keys.k1, keys.k2, 0);
}

int main(int argc, char ** argv)
{
	if (argc < 3) { fprintf(stderr, "usage: tihost ROMDIR FRAMES [MODULE|-] [OUT] [TYPE]\n"); return 2; }
	const std::string romdir = argv[1];
	const int frames = atoi(argv[2]);
	const std::string module = argc > 3 ? argv[3] : "-";
	const std::string out = argc > 4 ? argv[4] : "tihost";
	const std::string type = argc > 5 ? argv[5] : "";
	const int type_at = getenv("TIHOST_TYPE_AT") ? atoi(getenv("TIHOST_TYPE_AT")) : 600;
	const int snap = getenv("TIHOST_SNAP") ? atoi(getenv("TIHOST_SNAP")) : 0;

	auto rom = slurp_ci(romdir, "994aROM.Bin");
	auto grom = slurp_ci(romdir, "994AGROM.Bin");
	auto speech = slurp_ci(romdir, "SpchROM.Bin");
	if (rom.size() != 0x2000 || grom.size() != 0x6000) { fprintf(stderr, "tihost: no console ROMs in %s\n", romdir.c_str()); return 1; }
	if (ti99_init(rom.data(), grom.data(), speech.size() == 0x8000 ? speech.data() : nullptr, say)) return 1;

	if (module != "-") {
		const size_t slash = module.rfind('/');
		const std::string dir = slash == std::string::npos ? "." : module.substr(0, slash);
		const std::string base = slash == std::string::npos ? module : module.substr(slash + 1);
		auto c = slurp_ci(dir, base + "C.Bin");
		auto d = slurp_ci(dir, base + "D.Bin");
		auto g = slurp_ci(dir, base + "G.Bin");
		if (ti99_insert(c.empty() ? nullptr : c.data(), uint32_t(c.size()), d.empty() ? nullptr : d.data(), uint32_t(d.size()),
		                g.empty() ? nullptr : g.data(), uint32_t(g.size()))) {
			fprintf(stderr, "tihost: no module %s\n", module.c_str());
			return 1;
		}
		fprintf(stderr, "tihost: %s: C %zu, D %zu, G %zu bytes\n", module.c_str(), c.size(), d.size(), g.size());
		ti99_autostart(getenv("TIHOST_NO_AUTOSTART") ? 0 : 1);
	}

	// TIHOST_KEY=FRAME:CH,...
	struct Hold { int at; char ch; };
	std::vector<Hold> holds;
	if (const char * k = getenv("TIHOST_KEY")) {
		for (const char * s = k; *s;) {
			Hold h{ atoi(s), 0 };
			const char * colon = strchr(s, ':');
			if (!colon || !colon[1]) break;
			h.ch = colon[1];
			holds.push_back(h);
			const char * comma = strchr(colon, ',');
			if (!comma) break;
			s = comma + 1;
		}
	}

	FILE * raw = fopen((out + ".raw").c_str(), "wb");
	FILE * txt = fopen((out + ".txt").c_str(), "w");
	FILE * rgb = getenv("TIHOST_RGB") ? fopen((out + ".rgb").c_str(), "wb") : nullptr;
	int16_t audio[800];
	size_t typed = 0;
	int wait_until = type_at;
	for (int frame = 0; frame < frames; frame++) {
		// Typing: a character down for 6 frames, up for 6
		if (typed < type.size() && frame >= wait_until) {
			const int phase = (frame - wait_until) % 12;
			const char ch = type[typed];
			if (ch == '~') {
				wait_until = frame + atoi(type.c_str() + typed + 1);
				typed++;
				while (typed < type.size() && type[typed] >= '0' && type[typed] <= '9') typed++;
			} else if (phase == 0) press(ch, true, 1);
			else if (phase == 6) { press(ch, false, 1); typed++; wait_until = frame + 6; }
		}
		for (const Hold & h : holds) {
			if (frame == h.at) press(h.ch, true, 400);
			if (frame == h.at + 30) press(h.ch, false, 400);
		}
		ti99_frame(audio, 800);
		if (raw) fwrite(audio, sizeof audio, 1, raw);
		if (txt) fprintf(txt, "%d %08x\n", frame, hash_picture());
		if (rgb) write_rgb(rgb);
		if (snap && frame % snap == snap - 1) {
			char name[64];
			snprintf(name, sizeof name, "-%05d.ppm", frame + 1);
			write_ppm(out + name);
		}
	}
	if (raw) fclose(raw);
	if (txt) fclose(txt);
	if (rgb) fclose(rgb);
	write_ppm(out + ".ppm");
	return 0;
}
