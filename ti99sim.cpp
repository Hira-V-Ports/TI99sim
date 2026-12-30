// This Source Code Form is subject to the terms of the Mozilla Public
// License, v. 2.0. If a copy of the MPL was not distributed with this
// file, You can obtain one at https://mozilla.org/MPL/2.0/.
//
// ti99sim -- TI99sim.app: Marc Rousseau's TI-99/Sim, a TI-99/4A with its 32K
// memory expansion and speech synthesizer, in a window.
//
//   TI99sim                    the console's title screen (TI BASIC)
//   TI99sim MunchMn            the module MunchMnC.Bin / MunchMnD.Bin / MunchMnG.Bin
//   TI99sim /local/disks/sys/x/ParsecG.Bin
//                              the same, by any one of its files
//   launch TI99sim Parsec      (the terminal: a word that is a program runs it)
//   ... --1x .. --4x           the picture 1 to 4 times as big (2x if not given),
//                                cut to what the screen holds
//   ... --no-border            the VDP's 256 x 192 screen alone, its border cropped
//
// THE CORE is ti99sim's chips (TI99sim/ti99sim/, TI99sim/README.hira-v.md),
// the machine around them hirav/glue.cpp, and the C library they call
// hirav/compat.cpp; this file is the frontend, reaching the machine through
// hirav/ti99_api.h.
//
// MODULES are V9t9's files: a module NAME is NAMEC.Bin (its ROM at >6000),
// NAMED.Bin (a second ROM bank) and NAMEG.Bin (its GROMs), whichever it has.
// Given by a path to any of them, or by NAME in each `modules` folder of the
// settings in turn. A module's program starts by itself (autostart): a key
// at the title screen, 2 at the menu ("2 FOR" its first program), as typed.
//
// THE ROMS. The console's ROM (994aROM.Bin, 8 KiB) and GROMs (994AGROM.Bin,
// 24 KiB) are Texas Instruments' and not free to give away: put them in a
// `roms` folder. With the speech synthesizer's ROM there too (SpchROM.Bin,
// 32 KiB), the console has one, and the games that speak, speak.
//
// THE SETTINGS, /local/disks/sys/config/TI99sim/app.cfg over app.base.cfg (ucfg):
//
//   roms = /local/disks/sys/data/roms/ti99/       where the ROMs are; one line a folder, in order
//                                                 unset: roms/ti99/ in each data folder (SYS_DIR)
//   modules = /local/disks/sys/data/assets/ti99/  where a module's NAME is looked for; likewise
//                                                 unset: assets/ti99/ in each data folder (SYS_DIR)
//   autostart = yes                               a module's program started by itself (no: the title screen)
//
// THE CLOCK. The TI-99/4A's VDP makes 59.94 pictures a second; here it makes
// one a display frame, 60.000, the CPU's 3 MHz divided among them (50000
// cycles), 0.1% fast. The sound chip and the speech synthesizer are made
// against the CPU's time, 800 samples a display frame -- what the Audio Service
// plays -- so the two cannot drift. The window asks for WM_EV_FRAME, one a
// display frame: the display is the clock, as in QuickNES.app.
//
// THE PICTURE. The VDP's 256 x 192 screen in a border of its backdrop colour,
// 288 x 224 colour numbers, drawn whole at each retrace and copied into a
// window buffer the window manager has given back. The window is WM_INDEXED8,
// its palette ti99sim's 16 colours, fixed.
//
// THE KEYBOARD types characters, as ti99sim's own does: a character the TI
// has on a key is that key, with SHIFT or FCTN where the TI puts it ("-" is
// SHIFT+/, "?" is FCTN+I; hirav/keymap.h). Caps Lock is the TI's ALPHA LOCK.
// The PC keys with no TI character:
//
//   Alt, Windows   FCTN                     Ctrl           CTRL
//   arrows         FCTN+E S D X             Backspace      FCTN+S (left)
//   Delete         FCTN+1 (DEL)             Insert         FCTN+2 (INS)
//   Tab            FCTN+7 (AID)             Esc            FCTN+9 (BACK)
//   F1..F10        FCTN+1..FCTN+0           F11            FCTN+= (QUIT)
//   F12            reset                    Pause          pause
//
// THE TI'S OWN KEYS AND ITS JOYSTICKS are game controls too (lib/libu/upadmap.hpp;
// docs/Gamepads.md "TI99sim"): FCTN, CTRL, the FCTN keys by name (DEL, INS, ERASE, CLEAR, BEGIN,
// PROC'D, AID, REDO, BACK, QUIT, the arrows) and both joysticks, each bound to keys and/or a game
// controller's controls, in /local/disks/sys/config/TI99sim/controls.cfg over controls.base.cfg (the keys
// above; joystick 1 on the keypad: 8 2 4 6, 0 fire). Ctrl+F2 opens the system's dialog for them.
// A key bound to one is the function's; the table above is for the keys that are not.
//
// Every 10 s it says what a display frame's emulation took; on closing, what
// it measured.
#include "libu.hpp"
#include "audiostream.hpp"         // the sound: a planar stream (u::audio::Stream, docs/Audio-Graph.md §9)
#include "picture.hpp"
#include "ucfg.hpp"
#include "hirav/ti99_api.h"
#include "hirav/keymap.h"
#include "ui/fit.hpp"
#include "upadmap.hpp"                     // the game controls (lib/libu)

using namespace u;

HIRAV_STACK(65536);
// The machine (its memories, the console's and a module's ROMs, the speech
// ROM), the core's objects, and the ROM files while they are read.
HIRAV_HEAP(4194304);

extern "C" char __image_start[];          // user/dyn.ld: where the loader put this image
namespace {

using i16 = int16_t;

constexpr u32 kW = TI99_W, kH = TI99_H;
constexpr u32 kBuffers = 4;                // on screen, taken, waiting, and one drawn: one always free
constexpr u32 kLead = 3;                  // frames of sound ahead of the mixer, put there at open
constexpr u32 kLow = 1, kHigh = 5;        // the guard: past these, a frame more or less
constexpr u32 kCatchUpMax = 4;            // display frames run at one wake, at most
constexpr u32 kRing = 4096;               // samples (mono): over 5 frames
constexpr u32 kPath = 256;
constexpr u8  kBlack = 1;                 // TI colour 1
constexpr u32 kReportFrames = 600;        // the periodic line: every 10 s

constinit u::audio::Stream g_snd;   // the sound: mono, 16-bit, a planar stream
u32       g_per = 0;
i16       g_samples[2048];

// The window.
i32  g_win = -1;
u8*  g_canvas = nullptr;
u32  g_stride = 0;
u32  g_px = 0, g_py = 0, g_pw = kW, g_ph = kH;  // the part of the picture shown (--no-border: the screen)
u32  g_cw = kW, g_ch = kH;
usys::uaddr_t g_canvas_id = 0;             // the canvas view's texture: what a present names
picture::Window g_pic;                      // the window: the picture's view and its size
i32  g_ox = 0, g_oy = 0;
u32  g_clear = 0;
i32  g_shown = -1;
u32  g_queue[kBuffers] = {};
u32  g_queued = 0;

// State.
bool g_paused = false;
bool g_quit = false;
upadmap::Input* g_controls = nullptr;       // the TI's own keys and its joysticks (game controls)
upadmap::Edges  g_edges;

// Measured.
u32 g_frames = 0, g_pictures = 0, g_drops = 0, g_extra = 0, g_skipped = 0, g_late = 0;
u64 g_emu_us = 0, g_span_us = 0;
u32 g_emu_max = 0;

void say(const char* s) { Line().s("ti99: ").s(s).out(); }

// ---------------------------------------------------------------------------
//  The picture
// ---------------------------------------------------------------------------
void layout() {
    g_ox = (i32(g_cw) - i32(g_pw)) / 2;
    g_oy = (i32(g_ch) - i32(g_ph)) / 2;
    if (g_ox > 0) g_ox &= ~3;
    g_clear = (1u << kBuffers) - 1u;
}

bool busy(u32 b) {
    if (i32(b) == g_shown) return true;
    for (u32 i = 0; i < g_queued; ++i) if (g_queue[i] == b) return true;
    return false;
}

u32 free_buffer() {
    u32 b = 0;
    while (b < kBuffers && busy(b)) ++b;
    return b;
}

void on_shown(u32 b) {
    u32 k = 0;
    while (k < g_queued && g_queue[k] != b) ++k;
    if (k == g_queued) return;
    for (u32 j = k + 1; j < g_queued; ++j) g_queue[j - k - 1] = g_queue[j];
    g_queued -= k + 1;
    g_shown = i32(b);
}

// Presented as the LATEST: it replaces a picture still waiting (never seen: that buffer is
// ours again, the picture counted dropped), so a frame late or a burst of them shows the
// newest picture, not one older -- the least latency.
i32 present_latest(u32 b) {
    const i32 dropped = wm_present(g_win, b | usys::WM_PRESENT_LATEST, g_canvas_id);
    if (dropped <= 0) return dropped;
    u32 k = 0;
    for (u32 j = 0; j < g_queued; ++j)
        if (!(u32(dropped) & (1u << g_queue[j]))) g_queue[k++] = g_queue[j];
    g_drops += g_queued - k;
    g_queued = k;
    return 0;
}

void present(u32 b) {
    if (present_latest(b) < 0) { ++g_drops; return; }
    g_queue[g_queued++] = b;
}

// The VDP's picture, whole (the retrace), into a free buffer and presented.
void picture() {
    ++g_pictures;
    const u32 b = free_buffer();
    if (b == kBuffers) { ++g_drops; return; }
    u8* base = g_canvas + b * g_stride * g_ch;
    if (g_clear >> b & 1u) { memset(base, kBlack, g_stride * g_ch); g_clear &= ~(1u << b); }
    const u32 sx = g_ox < 0 ? u32(-g_ox) : 0u, sy = g_oy < 0 ? u32(-g_oy) : 0u;
    const u32 dx = g_ox > 0 ? u32(g_ox) : 0u, dy = g_oy > 0 ? u32(g_oy) : 0u;
    const u32 w = g_pw - sx < g_cw - dx ? g_pw - sx : g_cw - dx;
    const u32 h = g_ph - sy < g_ch - dy ? g_ph - sy : g_ch - dy;
    const u8* src = ti99_bitmap() + (g_py + sy) * kW + g_px + sx;
    u8* dst = base + dy * g_stride + dx;
    for (u32 y = 0; y < h; ++y, src += kW, dst += g_stride) memcpy(dst, src, w);
    present(b);
}

// ---------------------------------------------------------------------------
//  The sound
// ---------------------------------------------------------------------------
void sound_out(u32 n, const i16* from) {
    usys::AudioRing& h = g_snd.header();
    const u32 room = audio_space(&h, kRing);
    if (n > room) n = room;
    const u32 w = h.write;
    int16_t* const plane = g_snd.s16(0);
    for (u32 i = 0; i < n; ++i) plane[(w + i) % kRing] = from ? from[i] : i16(0);
    __atomic_store_n(&h.write, w + n, __ATOMIC_RELEASE);
}

// ---------------------------------------------------------------------------
//  One display frame
// ---------------------------------------------------------------------------
void controls_frame();                     // (Keys, below)

void run_frame() {
    const Clock t0 = clock();
    controls_frame();                                  // the TI's keys pressed and let go, the joysticks
    ti99_frame(g_samples, int(g_per));
    picture();
    sound_out(g_per, g_samples);
    ++g_frames;
    const u32 e = us_between(t0, clock());
    g_emu_us += e; g_span_us += e;
    if (e > g_emu_max) g_emu_max = e;
    if (g_frames % kReportFrames == 0) {
        static u32 span_late = 0;
        Line().s("ti99: ").d(g_frames).s(" frames: emulation ").d(u32(g_span_us / kReportFrames))
              .s(" us a frame of 16667, ").d(g_late - span_late).s(" display frames missed").out();
        g_span_us = 0; span_late = g_late;
    }
}

// ---------------------------------------------------------------------------
//  Keys
// ---------------------------------------------------------------------------
// The game controls: the TI's keys (one or two: FCTN and another) or a joystick's direction.
constexpr u8 kUp = 1, kDown = 2, kLeft = 4, kRight = 8, kFire = 16;
struct Function { const char* name; u8 k1, k2, stick, bit; };
constexpr Function kFunctions[] = {
    {"FCTN", TI99_K_FCTN, TI99_K_NONE, 0, 0}, {"CTRL", TI99_K_CTRL, TI99_K_NONE, 0, 0},
    {"Up (FCTN+E)", TI99_K_FCTN, TI99_K_E, 0, 0}, {"Down (FCTN+X)", TI99_K_FCTN, TI99_K_X, 0, 0},
    {"Left (FCTN+S)", TI99_K_FCTN, TI99_K_S, 0, 0}, {"Right (FCTN+D)", TI99_K_FCTN, TI99_K_D, 0, 0},
    {"DEL (FCTN+1)", TI99_K_FCTN, TI99_K_1, 0, 0}, {"INS (FCTN+2)", TI99_K_FCTN, TI99_K_2, 0, 0},
    {"ERASE (FCTN+3)", TI99_K_FCTN, TI99_K_3, 0, 0}, {"CLEAR (FCTN+4)", TI99_K_FCTN, TI99_K_4, 0, 0},
    {"BEGIN (FCTN+5)", TI99_K_FCTN, TI99_K_5, 0, 0}, {"PROC'D (FCTN+6)", TI99_K_FCTN, TI99_K_6, 0, 0},
    {"AID (FCTN+7)", TI99_K_FCTN, TI99_K_7, 0, 0}, {"REDO (FCTN+8)", TI99_K_FCTN, TI99_K_8, 0, 0},
    {"BACK (FCTN+9)", TI99_K_FCTN, TI99_K_9, 0, 0}, {"QUIT (FCTN+=)", TI99_K_FCTN, TI99_K_EQUALS, 0, 0},
    {"Joystick 1 up", 0, 0, 1, kUp}, {"Joystick 1 down", 0, 0, 1, kDown}, {"Joystick 1 left", 0, 0, 1, kLeft},
    {"Joystick 1 right", 0, 0, 1, kRight}, {"Joystick 1 fire", 0, 0, 1, kFire},
    {"Joystick 2 up", 0, 0, 2, kUp}, {"Joystick 2 down", 0, 0, 2, kDown}, {"Joystick 2 left", 0, 0, 2, kLeft},
    {"Joystick 2 right", 0, 0, 2, kRight}, {"Joystick 2 fire", 0, 0, 2, kFire},
};
constexpr u32 kFunctionCount = sizeof kFunctions / sizeof kFunctions[0];
constexpr u32 kFunctionSym = 256;              // a function's own key number for ti99_keys: 256 + it

// Once a frame: each function pressed or let go (its TI keys held while it is), and each joystick
// as its functions are held.
void controls_frame() {
    if (!g_controls) return;
    g_controls->poll();
    g_edges.each(*g_controls, 0, [](u32 f, bool down) {
        if (kFunctions[f].k1) ti99_keys(kFunctionSym + f, down ? 1 : 0, kFunctions[f].k1, kFunctions[f].k2, 0);
    });
    u8 j[3] = {};
    for (u32 f = 0; f < kFunctionCount; ++f) if (kFunctions[f].stick && g_controls->down(0, f)) j[kFunctions[f].stick] |= kFunctions[f].bit;
    g_controls->end_frame();
    for (int s = 1; s <= 2; ++s)
        ti99_joystick(s - 1, (j[s] & kRight ? 1 : 0) - (j[s] & kLeft ? 1 : 0), (j[s] & kUp ? 1 : 0) - (j[s] & kDown ? 1 : 0), j[s] & kFire ? 1 : 0);
}

// A named key's TI keys; false for one that has none.
bool named(u32 key, Ti99Keys& k) {
    using namespace usys;
    k.k2 = TI99_K_NONE;
    switch (key) {
    case KEY_LSHIFT: case KEY_RSHIFT: k.k1 = TI99_K_SHIFT; return true;
    case KEY_LCTRL:  case KEY_RCTRL:  k.k1 = TI99_K_CTRL; return true;
    case KEY_LALT: case KEY_RALT: case KEY_LGUI: case KEY_RGUI: k.k1 = TI99_K_FCTN; return true;
    case KEY_ENTER:  k.k1 = TI99_K_ENTER; return true;
    }
    k.k1 = TI99_K_FCTN;
    switch (key) {
    case KEY_ARROW_UP:    k.k2 = TI99_K_E; return true;
    case KEY_ARROW_LEFT: case KEY_BACKSPACE: k.k2 = TI99_K_S; return true;
    case KEY_ARROW_RIGHT: k.k2 = TI99_K_D; return true;
    case KEY_ARROW_DOWN:  k.k2 = TI99_K_X; return true;
    case KEY_DELETE:      k.k2 = TI99_K_1; return true;
    case KEY_INSERT:      k.k2 = TI99_K_2; return true;
    case KEY_TAB:         k.k2 = TI99_K_7; return true;
    case KEY_ESCAPE:      k.k2 = TI99_K_9; return true;
    case KEY_F11:         k.k2 = TI99_K_EQUALS; return true;
    }
    if (key >= KEY_F1 && key <= KEY_F10) { k.k2 = key == KEY_F10 ? u32(TI99_K_0) : u32(TI99_K_1) + (key - KEY_F1); return true; }
    return false;
}

void key(const usys::WmEvent& e) {
    if (g_pic.key(e)) return;                         // Ctrl+F11 / Ctrl+F12: the next whole size (picture.hpp)
    if (upadmap::dialog_key(e)) {                     // Ctrl+F2: the game controls' dialog
        if (g_controls && g_controls->open_dialog("TI99sim", nullptr, 0) <= 0) say("the controls dialog would not start");
        return;
    }
    if (g_controls) g_controls->key(e);
    const bool down = e.y & usys::KEY_PRESSED;
    const u32 code = usys::key_usage(e.a);
    ti99_alpha_lock(e.y & usys::MOD_CAPS ? 1 : 0);
    if (down && (e.y & usys::KEY_REPEAT)) return;      // the TI repeats keys itself
    if (down) {
        if (e.x == usys::KEY_PAUSE) {
            g_paused = !g_paused;
            say(g_paused ? "paused" : "running");
            return;
        }
        if (e.x == usys::KEY_F12) { ti99_reset(); say("reset"); return; }
    }
    if (down && g_controls && g_controls->key_bound(0, u8(code))) return;   // a function's key (controls_frame)
    if (!down) { ti99_keys(code, 0, 0, 0, 0); return; }
    Ti99Keys k;
    if (e.x && named(u32(e.x), k)) { ti99_keys(code, 1, k.k1, k.k2, 0); return; }
    if (e.b && ti99_keys_for(e.b, &k)) {
        const bool hide = (e.y & usys::MOD_SHIFT) && ti99_hides_shift(e.b, k);
        ti99_keys(code, 1, k.k1, k.k2, hide ? 1 : 0);
    }
}

void release_all() {
    ti99_release_keys();
    if (g_controls) g_controls->all_up();
    g_edges.release(0, [](u32, bool) {});
}

u32  g_due = 0;
bool g_ticked = false;
u16  g_fc = 0;
void tick(u16 fc) {
    g_due += g_ticked ? u16(fc - g_fc) : 1u;
    g_fc = fc; g_ticked = true;
}

void events(bool block) {
    usys::WmEvent ev[16];
    for (u32 flags = block ? usys::WM_WAIT_BLOCK : 0u;; flags = 0) {
        const i32 n = g_pic.wait(ev, 16, flags);   // (less the toolkit's: picture.hpp)
        if (n <= 0) return;
        for (i32 i = 0; i < n; ++i) {
            const usys::WmEvent& e = ev[i];
            switch (e.type) {
            case usys::WM_EV_KEY:   key(e); break;
            case usys::WM_EV_SHOWN: on_shown(u32(e.x)); break;
            case usys::WM_EV_FRAME: tick(u16(e.x)); break;
            case usys::WM_EV_RESIZED: g_pic.resized(e); break;
            case usys::WM_EV_CLOSE: g_quit = true; break;
            case usys::WM_EV_FOCUS: if (!e.a) release_all(); break;
            case usys::WM_EV_LOST:  release_all(); break;
            }
        }
        if (n < 16) return;
    }
}

// ---------------------------------------------------------------------------
//  Files
// ---------------------------------------------------------------------------
u8* slurp(const char* path, u32* size) {
    const i32 fd = open(ustr(path), usys::OPEN_RDONLY);
    if (fd < 0) return nullptr;
    const i64 n = lseek(fd, 0, usys::WHENCE_END);
    u8* data = nullptr;
    if (n > 0 && n < (1 << 20) && lseek(fd, 0, usys::WHENCE_SET) == 0) {
        data = static_cast<u8*>(malloc(u32(n)));
        if (data && read(fd, data, u32(n)) != i32(n)) { free(data); data = nullptr; }
    }
    close(fd);
    *size = data ? u32(n) : 0u;
    return data;
}

bool exists(const char* path) { usys::Stat st{}; return stat(ustr(path), &st) == 0; }
bool has_slash(const char* s) { for (; *s; ++s) if (*s == '/') return true; return false; }
char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }
bool ends_with(const char* s, const char* t) {
    const u32 n = u::strlen(s), m = u::strlen(t);
    if (m > n) return false;
    for (u32 i = 0; i < m; ++i) if (lower(s[n - m + i]) != lower(t[i])) return false;
    return true;
}
void cat(char* d, u32 cap, const char* a, const char* b = "", const char* c = "") {
    u32 n = 0;
    for (const char* s : { a, b, c }) while (*s && n + 1 < cap) d[n++] = *s++;
    d[n] = 0;
}
void join(char* d, u32 cap, const char* dir, const char* name, const char* ext = "") {
    const u32 n = u::strlen(dir);
    cat(d, cap, dir, n && dir[n - 1] == '/' ? "" : "/", name);
    cat(d + u::strlen(d), cap - u::strlen(d), ext);
}

ucfg::Cfg g_config;                         // config/TI99sim/app[.base].cfg

u8* load_rom(const char* name, u32 size, const char* what, bool needed) {
    u8* found = nullptr;
    ucfg::each_folder(g_config, "roms", usys::DIR_DATA, "roms/ti99/", [&](const char* dir) {
        if (found) return;
        char path[kPath];
        join(path, kPath, dir, name);
        u32 got = 0;
        u8* d = slurp(path, &got);
        if (d && got == size) found = d;
        else free(d);
    });
    if (!found && needed) Line().s("ti99: no ").s(what).s(" (").s(name).s(", ").d(size).s(" bytes) in the settings' roms folders").out();
    return found;
}

// A module: its files' common part (the path without the last letter and
// .Bin), from a path to one of them or from a NAME in the `modules` folders.
// True if any of NAMEC.Bin, NAMED.Bin, NAMEG.Bin is there.
bool module_files(const char* base, u8** c, u32* cn, u8** d, u32* dn, u8** g, u32* gn) {
    char path[kPath];
    cat(path, kPath, base, "C.Bin"); *c = slurp(path, cn);
    cat(path, kPath, base, "D.Bin"); *d = slurp(path, dn);
    cat(path, kPath, base, "G.Bin"); *g = slurp(path, gn);
    return *c || *g;
}

bool find_module(const char* arg, char* base) {
    if (has_slash(arg)) {
        // a path: to one of the files (strip [CDG].Bin), or the files' common part
        cat(base, kPath, arg);
        const u32 n = u::strlen(base);
        if (ends_with(base, ".bin") && n > 5) {
            const char l = lower(base[n - 5]);
            if (l == 'c' || l == 'd' || l == 'g') base[n - 5] = 0;
        }
        char path[kPath];
        for (const char* ext : { "C.Bin", "G.Bin" }) { cat(path, kPath, base, ext); if (exists(path)) return true; }
        return false;
    }
    bool found = false;
    ucfg::each_folder(g_config, "modules", usys::DIR_DATA, "assets/ti99/", [&](const char* dir) {
        if (found) return;
        char path[kPath];
        for (const char* ext : { "C.Bin", "G.Bin" }) {
            join(path, kPath, dir, arg, ext);
            if (exists(path)) { join(base, kPath, dir, arg); found = true; return; }
        }
    });
    return found;
}

// ---------------------------------------------------------------------------
//  Setting up
// ---------------------------------------------------------------------------
bool open_window(const char* title, const ucfg::State& state, const Args& args) {
    usys::WmCreate req{};
    // The picture: the machine's own size (--no-border: its screen alone), a canvas view the window
    // manager draws at the window's size (apps/common/picture.hpp).
    if (picture::no_border(args)) { g_px = TI99_BORDER_X; g_py = TI99_BORDER_Y; g_pw = 256; g_ph = 192; }
    req.bg = 0xFF000000u;                                           // the filler: the bars while it is resized
    req.flags = usys::WM_FRAME_EVENTS;
    if (!picture::no_border(args)) g_pic.crop(8, 8, 272, 208);        // what a TV shows: the screen (16, 16) and 8 px of border round it
    if (!g_pic.open(req, g_pw, g_ph, state, args, "ti99sim")) return false;
    g_win = g_pic.win;
    usys::WmCanvas cq{};
    cq.w = g_pw; cq.h = g_ph; cq.flags = usys::WM_INDEXED8; cq.buffers = kBuffers;
    if (!g_pic.canvas(cq, "ti99sim")) return false;
    g_canvas = reinterpret_cast<u8*>(uintptr_t(cq.canvas));
    g_canvas_id = cq.canvas;
    g_stride = cq.stride;
    g_cw = g_pw; g_ch = g_ph;
    layout();
    u32* pal = reinterpret_cast<u32*>(uintptr_t(cq.palette));
    const u32* vdp = ti99_palette();
    for (u32 i = 0; i < 256; ++i) pal[i] = i < 16 ? vdp[i] : 0xFF000000u;
    g_pic.title(title);                    // shaped in the theme's UI font (ui.lib)
    memset(g_canvas, kBlack, g_stride * g_ch);
    g_clear &= ~1u;
    present(0);
    wm_present(g_win);                                              // and the window
    return true;
}

bool open_sound() {
    u::audio::Stream::Config sc;
    sc.channels = 1; sc.sample = u::audio::Sample::S16; sc.samples = kRing;
    const i32 e = g_snd.open(sc);
    g_per = g_snd.per_frame();
    if (e < 0) { Line().s("ti99: no sound: ").d(e).out(); return false; }
    if (g_per != 800) Line().s("ti99: the mixer takes ").d(g_per).s(" samples a frame, not 800").out();
    if (g_per > sizeof g_samples / sizeof g_samples[0]) g_per = sizeof g_samples / sizeof g_samples[0];
    return true;
}

void report(u32 underruns) {
    const u32 frames = g_frames ? g_frames : 1u;
    Line().s("ti99: ").d(g_frames).s(" display frames, ").d(g_pictures).s(" pictures, ").d(g_drops)
          .s(" dropped, ").d(underruns).s(" audio underruns").out();
    Line().s("ti99: pacing: ").d(g_extra).s(" frames added, ").d(g_skipped).s(" let go (the ring's guard), ")
          .d(g_late).s(" display frames missed").out();
    Line().s("ti99: emulation ").d(u32(g_emu_us / frames)).s(" us a display frame (max ").d(g_emu_max).s(")").out();
}

}  // namespace

int umain(const Args& args) {
    g_config = ucfg::load_cfg(args);
    ucfg::State* state = new ucfg::State(args);

    u8* rom = load_rom("994aROM.Bin", 0x2000, "console ROM", true);
    u8* grom = load_rom("994AGROM.Bin", 0x6000, "console GROM", true);
    u8* speech = load_rom("SpchROM.Bin", 0x8000, "speech ROM", false);
    if (!rom || !grom) return 1;

    char arg[kPath] = {};
    if (const u32 i = picture::plain(args)) args[i].copy_to(arg, kPath - 1);
    static char base[kPath];
    u8 *c = nullptr, *d = nullptr, *g = nullptr;
    u32 cn = 0, dn = 0, gn = 0;
    if (arg[0]) {
        if (!find_module(arg, base) || !module_files(base, &c, &cn, &d, &dn, &g, &gn)) {
            Line().s("ti99: no such module: ").s(arg).s(" (its C.Bin or G.Bin)").out();
            return 1;
        }
        Line().s("ti99: ").s(base).s(": ROM ").d(cn).s(", second bank ").d(dn).s(", GROM ").d(gn).s(" bytes").out();
    }
    Line().s("ti99: speech synthesizer ").s(speech ? "fitted (SpchROM.Bin found)" : "not fitted (no SpchROM.Bin)").out();

    const int bad = ti99_init(rom, grom, speech, say);
    {
        // The game controls: controls.cfg beside the settings, over its base (upadmap).
        static char cpath[256];
        static const char* names[kFunctionCount];
        for (u32 f = 0; f < kFunctionCount; ++f) names[f] = kFunctions[f].name;
        if (!u::dir_path(usys::DIR_CONFIG, usys::DIR_APP | usys::DIR_WRITE, "controls.cfg", cpath, sizeof cpath)) cpath[0] = 0;
        g_controls = new upadmap::Input();
        g_controls->begin(cpath, names, kFunctionCount, 1);
        if (!g_controls->load()) Line().s("ti99: controls: neither ").s(cpath).s(" nor its .base.cfg").out();
    }
    free(rom); free(grom); free(speech);    // the machine keeps its own copies
    if (bad) return 1;                      // why: the machine said
    if (arg[0]) {
        const int none = ti99_insert(c, cn, d, dn, g, gn);
        free(c); free(d); free(g);
        if (none) { say("the module is empty"); return 1; }
        char yes[8] = "yes";
        g_config.get("autostart", yes, sizeof yes);
        ti99_autostart(yes[0] != 'n' && yes[0] != 'N' && yes[0] != '0');
    }
    Line().s("ti99: image at ").x(u32(uintptr_t(__image_start))).out();

    // "TI-99/Sim - MunchMn" for MunchMnC.Bin (the files' common name, without
    // folder); just "TI-99/Sim" at the title screen.
    char title[usys::kTitleMax] = "TI-99/Sim";
    if (arg[0]) {
        const char* name = base;
        for (const char* s = base; *s; ++s) if (*s == '/') name = s + 1;
        u32 n = u::strlen(title);
        for (const char* s = " - "; *s && n + 1 < sizeof title; ++s) title[n++] = *s;
        for (const char* s = name; *s && n + 1 < sizeof title; ++s) title[n++] = *s;
        title[n] = 0;
    }
    if (!open_window(title, *state, args)) return 1;
    if (!open_sound()) { wm_destroy(g_win); return 1; }

    usys::AudioRing& h = g_snd.header();
    sound_out(kLead * g_per, nullptr);
    while (!g_quit) {
        events(true);
        if (g_due > kCatchUpMax) { g_late += g_due - kCatchUpMax; g_due = kCatchUpMax; }
        audio_space(&h, kRing);
        const u32 ahead = h.write - __atomic_load_n(&h.read, __ATOMIC_ACQUIRE);
        if (g_due && ahead > kHigh * g_per) { --g_due; ++g_skipped; }
        else if (ahead < kLow * g_per) { ++g_due; ++g_extra; }
        for (; g_due && !g_quit; --g_due) {
            if (g_paused) { sound_out(g_per, nullptr); continue; }
            run_frame();
        }
    }

    const u32 underruns = g_snd.header().underruns;
    g_snd.close();
    g_pic.save(*state);                               // where it was and how big, for next time
    report(underruns);
    wm_destroy(g_win);
    return 0;
}
