// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// atajos.h (H4): los atajos de los mods. Engine decide cuales saltan con los eventos de entrada.h; no llama a nadie ni toma candados. Solo lo usa el hilo del juego.
// - Un atajo es un conjunto de botones del mando y, aparte, uno de teclas: cualquiera de los dos vale. Salta al bajar el ultimo, en cualquier orden.
// - Gana el mas grande: si a la vez se completa L1+R2, no salta uno que sea solo R2. Los botones ajenos no estorban.
// - x2: dos bajadas con menos de 400 ms. Mantener: una vez, al cumplirse. Al soltar: solo si fue corto y no se completo uno mayor.
// - Sin el juego delante se olvida todo lo que estaba a medias.
// Debajo, Chiral\Binds.ini: una seccion por mod; la linea del jugador manda y Chiral solo agrega las que faltan.
#pragma once
#include <string>
#include <vector>
#include "entrada.h"

namespace atajos {

struct Combo { uint32_t pad = 0, keys[4] = {}, taps = 1, hold = 0; bool release = false, off = false; };
struct Alt { bool armed = false, spoiled = false; uint32_t count = 0; double last = -10, down = 0; };   // [0] el mando, [1] las teclas
struct Bind { ChHandle h; ChMod mod; char id[49]; Combo c; uint64_t when; ChBindFn fn; void* user; volatile LONG on, ready; Alt alt[2]; bool wait; uint32_t hide; bool hideKeys; };   // ready: su linea de Binds.ini ya se leyo. wait: su mod aun esta cargando
struct Fire { Bind* b; uint32_t dev; double t; };
static const double kTap = 0.4;

static bool Has(const Combo& c, uint32_t k) { for (uint32_t x : c.keys) if (x && x == k) return true; return false; }
static int Count(const Combo& c) { int n = 0; for (uint32_t x : c.keys) n += x != 0; return n; }
static bool Used(const Combo& c, int a) { return a ? c.keys[0] != 0 : c.pad != 0; }
static bool Same(const Combo& x, const Combo& y, int a) { if (!Used(x, a) || !Used(y, a)) return false; if (!a) return x.pad == y.pad; for (uint32_t k : x.keys) if (k && !Has(y, k)) return false; return Count(x) == Count(y); }
static bool Inside(const Combo& x, const Combo& y, int a) {   // x cabe en y, y es mas pequeno
    if (!Used(x, a) || !Used(y, a)) return false; if (!a) return x.pad != y.pad && (x.pad & y.pad) == x.pad;
    for (uint32_t k : x.keys) if (k && !Has(y, k)) return false; return Count(x) < Count(y);
}

struct Engine {
    uint32_t pad = 0; uint8_t key[entrada::NKEYS] = {};
    bool Full(const Combo& c, int a) const { if (!Used(c, a)) return false; if (!a) return (pad & c.pad) == c.pad; for (uint32_t k : c.keys) if (k && !key[entrada::KeyIndex(k)]) return false; return true; }
    static bool Active(const Bind* b, uint64_t flags) { return b->on && b->ready && !b->wait && !b->c.off && (b->when == CHIRAL_WHEN_ALWAYS || (b->when & flags)); }
    void Reset(const std::vector<Bind*>& l) { pad = 0; memset(key, 0, sizeof(key)); for (Bind* b : l) for (Alt& a : b->alt) a = Alt(); }

    void Down(const std::vector<Bind*>& l, const ChInputEvent& e, uint64_t flags, std::vector<Fire>& out) {
        int a = e.kind == CHIRAL_IN_KEY; if (a) key[entrada::KeyIndex(e.code)] = 1; else pad |= e.code;
        auto done = [&](const Bind* b) { return Active(b, flags) && (a ? Has(b->c, e.code) : (b->c.pad & e.code) != 0) && Full(b->c, a); };
        for (Bind* b : l) { if (!Active(b, flags) || !Full(b->c, a)) continue; bool bigger = false; for (const Bind* m : l) if (Inside(b->c, m->c, a) && done(m)) bigger = true;   // tambien los que ya estaban completos: L1 mantenido deja de contar al llegar L1+R2
            if (bigger) { b->alt[a] = Alt(); b->alt[a].spoiled = true; } else if (done(b)) b->alt[a].spoiled = false; }
        for (Bind* b : l) { Alt& s = b->alt[a]; if (!done(b) || s.spoiled) continue;
            s.count = e.time - s.last < kTap ? s.count + 1 : 1; s.last = s.down = e.time; if (s.count < b->c.taps) { s.armed = false; continue; }
            s.count = 0; s.last = -10; if (b->c.hold || b->c.release) s.armed = true; else out.push_back({ b, e.device, e.time }); }
    }
    void Held(const std::vector<Bind*>& l, Bind* b, int a, uint32_t dev, double t, std::vector<Fire>& out) {   // se cumplio el tiempo: el de "al soltar" con los mismos botones ya no salta
        b->alt[a].armed = false; out.push_back({ b, dev, t }); for (Bind* o : l) if (o->c.release && Same(o->c, b->c, a)) o->alt[a].armed = false;
    }
    void Up(const std::vector<Bind*>& l, const ChInputEvent& e, uint64_t flags, std::vector<Fire>& out) {
        int a = e.kind == CHIRAL_IN_KEY;
        for (int hold = 1; hold >= 0; hold--) for (Bind* b : l) { Alt& s = b->alt[a]; if (!s.armed || (b->c.hold != 0) != (hold != 0) || !(a ? Has(b->c, e.code) : (b->c.pad & e.code) != 0)) continue;
            double d = e.time - s.down; s.armed = false; if (!Active(b, flags)) continue; if (hold ? d >= b->c.hold / 1000.0 : d < kTap) { if (hold) Held(l, b, a, e.device, e.time, out); else out.push_back({ b, e.device, e.time }); } }
        if (a) key[entrada::KeyIndex(e.code)] = 0; else pad &= ~e.code;
    }
    // held y kst: como quedo todo tras los eventos. Si la cola se lleno y se perdio alguno, aqui se corrige.
    void Step(const std::vector<Bind*>& l, const ChInputEvent* ev, int n, bool focus, uint64_t flags, double now, uint32_t held, const uint8_t* kst, uint32_t dev, std::vector<Fire>& out) {
        out.clear(); if (!focus) { Reset(l); return; }
        for (int i = 0; i < n; i++) if (ev[i].kind != CHIRAL_IN_BUTTON && ev[i].kind != CHIRAL_IN_KEY) continue; else if (ev[i].down) Down(l, ev[i], flags, out); else Up(l, ev[i], flags, out);
        pad = held; for (int k = 0; k < entrada::NKEYS; k++) key[k] = (kst[k] & CHIRAL_KEY_DOWN) != 0;
        for (Bind* b : l) for (int a = 0; a < 2; a++) if (b->alt[a].armed) { if (!Full(b->c, a)) b->alt[a].armed = false; else if (b->c.hold && now - b->alt[a].down >= b->c.hold / 1000.0) { if (Active(b, flags)) Held(l, b, a, a ? (uint32_t)CHIRAL_DEV_KEYBOARD : dev, now, out); else b->alt[a].armed = false; } }
    }
};

// ---- de texto a atajo y al reves ----------------------------------------------------------------------------------------------
struct Name { const char* n; uint32_t c; };
static const Name kPad[] = { {"DpadUp",CHIRAL_BTN_DPAD_UP},{"DpadDown",CHIRAL_BTN_DPAD_DOWN},{"DpadLeft",CHIRAL_BTN_DPAD_LEFT},{"DpadRight",CHIRAL_BTN_DPAD_RIGHT},{"Cross",CHIRAL_BTN_CROSS},{"Circle",CHIRAL_BTN_CIRCLE},{"Square",CHIRAL_BTN_SQUARE},{"Triangle",CHIRAL_BTN_TRIANGLE},
    {"L1",CHIRAL_BTN_L1},{"R1",CHIRAL_BTN_R1},{"L2",CHIRAL_BTN_L2},{"R2",CHIRAL_BTN_R2},{"L3",CHIRAL_BTN_L3},{"R3",CHIRAL_BTN_R3},{"Options",CHIRAL_BTN_OPTIONS},{"Create",CHIRAL_BTN_CREATE},{"Touchpad",CHIRAL_BTN_TOUCHPAD},{"PS",CHIRAL_BTN_PS},{"Mute",CHIRAL_BTN_MUTE},   // el primero de cada uno es el que se escribe
    {"A",CHIRAL_BTN_CROSS},{"B",CHIRAL_BTN_CIRCLE},{"X",CHIRAL_BTN_SQUARE},{"Y",CHIRAL_BTN_TRIANGLE},{"LB",CHIRAL_BTN_L1},{"RB",CHIRAL_BTN_R1},{"LT",CHIRAL_BTN_L2},{"RT",CHIRAL_BTN_R2},{"LS",CHIRAL_BTN_L3},{"RS",CHIRAL_BTN_R3},{"Menu",CHIRAL_BTN_OPTIONS},{"View",CHIRAL_BTN_CREATE},{"Share",CHIRAL_BTN_CREATE},{"Guide",CHIRAL_BTN_PS} };
static const Name kKey[] = { {"Esc",0x01},{"1",0x02},{"2",0x03},{"3",0x04},{"4",0x05},{"5",0x06},{"6",0x07},{"7",0x08},{"8",0x09},{"9",0x0A},{"0",0x0B},{"Backspace",0x0E},{"Tab",0x0F},{"Q",0x10},{"W",0x11},{"E",0x12},{"R",0x13},{"T",0x14},{"Y",0x15},{"U",0x16},{"I",0x17},{"O",0x18},{"P",0x19},
    {"Enter",0x1C},{"LeftCtrl",0x1D},{"A",0x1E},{"S",0x1F},{"D",0x20},{"F",0x21},{"G",0x22},{"H",0x23},{"J",0x24},{"K",0x25},{"L",0x26},{"LeftOf1",0x29},{"LeftShift",0x2A},{"Z",0x2C},{"X",0x2D},{"C",0x2E},{"V",0x2F},{"B",0x30},{"N",0x31},{"M",0x32},{"RightShift",0x36},{"LeftAlt",0x38},{"Space",0x39},{"CapsLock",0x3A},
    {"F1",0x3B},{"F2",0x3C},{"F3",0x3D},{"F4",0x3E},{"F5",0x3F},{"F6",0x40},{"F7",0x41},{"F8",0x42},{"F9",0x43},{"F10",0x44},{"F11",0x57},{"F12",0x58},{"Num7",0x47},{"Num8",0x48},{"Num9",0x49},{"Num4",0x4B},{"Num5",0x4C},{"Num6",0x4D},{"Num1",0x4F},{"Num2",0x50},{"Num3",0x51},{"Num0",0x52},
    {"RightCtrl",0xE01D},{"RightAlt",0xE038},{"Home",0xE047},{"Up",0xE048},{"PageUp",0xE049},{"Left",0xE04B},{"Right",0xE04D},{"End",0xE04F},{"Down",0xE050},{"PageDown",0xE051},{"Insert",0xE052},{"Delete",0xE053},
    {"MouseLeft",CHIRAL_MOUSE_LEFT},{"MouseRight",CHIRAL_MOUSE_RIGHT},{"MouseMiddle",CHIRAL_MOUSE_MIDDLE},{"MouseX1",CHIRAL_MOUSE_X1},{"MouseX2",CHIRAL_MOUSE_X2} };
static std::string Trim(const std::string& s) { size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : s.substr(a, b - a + 1); }
static std::vector<std::string> Split(const std::string& s, char c) { std::vector<std::string> r; size_t a = 0; for (;;) { size_t b = s.find(c, a); r.push_back(Trim(s.substr(a, b == std::string::npos ? b : b - a))); if (b == std::string::npos) return r; a = b + 1; } }
static bool Number(const std::string& s, int base, unsigned long max, uint32_t& out) { if (s.empty() || !isxdigit((unsigned char)s[0])) return false; char* e; unsigned long v = strtoul(s.c_str(), &e, base); if (*e || v > max) return false; out = v; return true; }
static bool Valid(const Combo& c) {
    if (c.off) return true; if ((!c.pad && !c.keys[0]) || c.pad >> 19 || c.taps < 1 || c.taps > 3 || c.hold > 10000 || (c.hold && c.release)) return false;
    for (int i = 0; i < 4; i++) if (c.keys[i]) { if (entrada::KeyIndex(c.keys[i]) < 0 || (i && !c.keys[i - 1])) return false; for (int j = 0; j < i; j++) if (c.keys[j] == c.keys[i]) return false; } return true;
}
static bool Parse(const std::string& text, Combo& out) {   // "pad L1+R2, key LeftCtrl+K, x2, hold 500, release" u "off"
    Combo c; std::string s = Trim(text); if (!_stricmp(s.c_str(), "off")) { c.off = true; out = c; return true; }
    for (const std::string& p : Split(s, ',')) {
        size_t sp = p.find_first_of(" \t"); std::string w = p.substr(0, sp), v = sp == std::string::npos ? "" : Trim(p.substr(sp));
        if (!_stricmp(w.c_str(), "pad") && !c.pad) { for (auto& n : Split(v, '+')) { uint32_t b = 0; for (auto& k : kPad) if (!_stricmp(k.n, n.c_str())) b = k.c; if (!b) return false; c.pad |= b; } }
        else if (!_stricmp(w.c_str(), "key") && !c.keys[0]) { int i = 0; for (auto& n : Split(v, '+')) { uint32_t b = 0; for (auto& k : kKey) if (!_stricmp(k.n, n.c_str())) b = k.c; if (!b && (n.compare(0, 2, "0x") || !Number(n, 16, 0xFFFF, b))) return false; if (i == 4) return false; c.keys[i++] = b; } }
        else if (!_stricmp(p.c_str(), "x1") || !_stricmp(p.c_str(), "x2") || !_stricmp(p.c_str(), "x3")) c.taps = p[1] - '0';
        else if (!_stricmp(w.c_str(), "hold")) { if (!Number(v, 10, 10000, c.hold)) return false; }
        else if (!_stricmp(p.c_str(), "release")) c.release = true; else return false;
    }
    if (!Valid(c)) return false; out = c; return true;
}
static std::string Text(const Combo& c) {
    if (c.off) return "off"; std::string r, k; char t[32];
    for (int i = 0; i < 19; i++) if (c.pad >> i & 1) { r += r.empty() ? "pad " : "+"; r += kPad[i].n; }
    for (uint32_t x : c.keys) if (x) { k += k.empty() ? "key " : "+"; const char* n = nullptr; for (auto& q : kKey) if (q.c == x) n = q.n; if (!n) { sprintf_s(t, "0x%02X", x); n = t; } k += n; }
    if (!k.empty()) r += (r.empty() ? "" : ", ") + k; if (c.taps > 1) { sprintf_s(t, ", x%u", c.taps); r += t; } if (c.hold) { sprintf_s(t, ", hold %u", c.hold); r += t; } if (c.release) r += ", release"; return r;
}

// ---- Binds.ini ---------------------------------------------------------------------------------------------------------------
static const char kIniHead[] = "; Buttons and keys of your mods. Change a line and restart the game. \"off\" turns one off. Delete a line to get the mod's own back.\r\n"
    "; pad L1+R2 = together. key LeftCtrl+K = together (US keyboard places; LeftOf1 = the key left of 1). Either of the two works.\r\n"
    "; Then, if wanted: x2 = twice quickly, hold 500 = keep them half a second, release = when let go. Example: open = pad L1+R2, key K, x2\r\n";
} // namespace atajos
