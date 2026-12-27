// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// ocultar.h (H6): que el juego no vea botones o teclas (input_hide y bind) o no reciba nada (input_block). Aqui, las reglas y los filtros; donde se ponen, en puertas.h.
// - El hilo del juego publica en cada fotograma las reglas que valen ahora. Los filtros corren en el hilo que lea cada mando, sin candados: miran la ultima foto publicada.
// - Generaliza el R3 de Sam's Dooms y el bloqueo de otro mod, los dos probados en el juego.
// - Un boton que ya pasaba sigue pasando hasta soltarlo, y uno oculto sigue oculto hasta soltarlo: el juego nunca ve medio apreton.
#pragma once
#include <windows.h>
#include <string.h>
#include <math.h>
#include <vector>
#include "mandos.h"
#include "entrada.h"

namespace ocultar {
enum { NB = 19, MAXR = 48 };
struct Act { uint32_t pad, with, wait; };
struct KAct { int16_t k[4]; int n; };   // teclas de un atajo: la que llegue con las demas ya pulsadas no la ve el juego
struct Snap { int n; Act a[MAXR]; bool anyKey; uint8_t key[entrada::NKEYS]; int nk; KAct c[MAXR]; };
static Snap g_ring[64] = {}; static Snap* volatile g_snap = &g_ring[0]; static int g_at = 0;   // 64 turnos: ninguna lectura dura tanto
static volatile LONG g_frameT = 0;   // ultimo fotograma: si el juego se para medio segundo (cargas), las reglas no valen
static volatile LONG g_what = 0, g_until = 0;   // lo bloqueado, y hasta cuando
static DWORD Tick() { DWORD t = GetTickCount(); return t ? t : 1; }
static uint32_t What(DWORD now) { return g_what && (int)(now - (DWORD)g_until) < 0 ? (uint32_t)g_what : 0; }
static const Snap* Rules(DWORD now) { static const Snap none = {}; return g_frameT && (int)(now - (DWORD)g_frameT) <= 500 ? g_snap : &none; }

struct Gate { uint8_t st[NB]; DWORD t[NB]; bool suelta; };   // st: 0 suelto, 1 esperando, 2 repitiendo un toque corto, 3 oculto, 4 pasa
static uint32_t Pass(Gate& g, uint32_t b, const Snap* s, DWORD now) {   // lo que tiene que ver el juego
    uint32_t o = 0;
    for (int i = 0; i < NB; i++) {
        uint32_t bit = 1u << i, wait = 0; bool dn = (b & bit) != 0, hide = false; if (!dn && !g.st[i]) continue;
        for (int k = 0; k < s->n; k++) if (s->a[k].pad & bit) { uint32_t w = s->a[k].with & ~bit; if ((b & w) == w) hide = true; else if (s->a[k].wait > wait) wait = s->a[k].wait; }
        uint8_t& st = g.st[i]; bool v = false;
        switch (st) {
        case 0: g.t[i] = now; st = hide ? 3 : wait ? 1 : 4; v = st == 4; break;
        case 1: if (!dn) { st = 2; g.t[i] = now; v = true; } else if (hide) st = 3; else if (!wait || now - g.t[i] >= wait) { st = 4; v = true; } break;
        case 2: if (now - g.t[i] < 50) v = true; else st = 0; break;
        case 3: if (!dn) st = 0; break;
        default: if (dn) v = true; else st = 0; }
        if (v) o |= bit;
    }
    return o;
}
// Bloqueo entero. Al acabar, los botones que sigan pulsados no llegan hasta soltarlos (cerrar con Circulo no cierra tambien la pausa); las palancas y lo demas, enseguida.
static bool Shut(Gate& g, DWORD now) {
    if (What(now) & CHIRAL_BLOCK_PAD) { g.suelta = true; return true; } if (g.suelta) { g.suelta = false; for (auto& s : g.st) s = 3; } return false;
}
struct Bits { uint32_t raw, btn; };
static uint32_t From(const Bits* m, int n, uint32_t raw) { uint32_t b = 0; for (int i = 0; i < n; i++) if (raw & m[i].raw) b |= m[i].btn; return b; }
static uint32_t To(const Bits* m, int n, uint32_t raw, uint32_t was, uint32_t now) { for (int i = 0; i < n; i++) if ((was ^ now) & m[i].btn) raw = now & m[i].btn ? raw | m[i].raw : raw & ~m[i].raw; return raw; }

// scePadReadState: +0 botones, +4 a +7 palancas (0x80 = centro), +8 y +9 L2 y R2, +0x34 panel tactil. L3 y R3, vistos en el juego; los demas, los de siempre de libScePad.
static const Bits kSce[] = { {0x1, CHIRAL_BTN_CREATE}, {0x2, CHIRAL_BTN_L3}, {0x4, CHIRAL_BTN_R3}, {0x8, CHIRAL_BTN_OPTIONS}, {0x10, CHIRAL_BTN_DPAD_UP}, {0x20, CHIRAL_BTN_DPAD_RIGHT}, {0x40, CHIRAL_BTN_DPAD_DOWN}, {0x80, CHIRAL_BTN_DPAD_LEFT}, {0x100, CHIRAL_BTN_L2}, {0x200, CHIRAL_BTN_R2},
    {0x400, CHIRAL_BTN_L1}, {0x800, CHIRAL_BTN_R1}, {0x1000, CHIRAL_BTN_TRIANGLE}, {0x2000, CHIRAL_BTN_CIRCLE}, {0x4000, CHIRAL_BTN_CROSS}, {0x8000, CHIRAL_BTN_SQUARE}, {0x10000, CHIRAL_BTN_PS}, {0x100000, CHIRAL_BTN_TOUCHPAD} };
static void Sony(Gate& g, uint8_t* d, DWORD now) {
    uint32_t raw; memcpy(&raw, d, 4); if (Shut(g, now)) { memset(d, 0, 4); memset(d + 4, 0x80, 4); d[8] = d[9] = 0; memset(d + 0x34, 0, 0x18); return; }
    uint32_t b = From(kSce, _countof(kSce), raw) | (d[8] > 8 ? CHIRAL_BTN_L2 : 0) | (d[9] > 8 ? CHIRAL_BTN_R2 : 0), o = Pass(g, b, Rules(now), now); if (o == b) return;
    raw = To(kSce, _countof(kSce), raw, b, o); memcpy(d, &raw, 4); if ((b ^ o) & CHIRAL_BTN_L2) d[8] = o & CHIRAL_BTN_L2 ? 255 : 0; if ((b ^ o) & CHIRAL_BTN_R2) d[9] = o & CHIRAL_BTN_R2 ? 255 : 0; if ((b & ~o) & CHIRAL_BTN_TOUCHPAD) memset(d + 0x34, 0, 0x18);
}
// XInput: el juego no mira un informe cuyo numero no ha cambiado, asi que el numero lo pone Chiral.
static const Bits kXi[] = { {1, CHIRAL_BTN_DPAD_UP}, {2, CHIRAL_BTN_DPAD_DOWN}, {4, CHIRAL_BTN_DPAD_LEFT}, {8, CHIRAL_BTN_DPAD_RIGHT}, {0x10, CHIRAL_BTN_OPTIONS}, {0x20, CHIRAL_BTN_CREATE}, {0x40, CHIRAL_BTN_L3}, {0x80, CHIRAL_BTN_R3}, {0x100, CHIRAL_BTN_L1}, {0x200, CHIRAL_BTN_R1}, {0x400, CHIRAL_BTN_PS}, {0x1000, CHIRAL_BTN_CROSS}, {0x2000, CHIRAL_BTN_CIRCLE}, {0x4000, CHIRAL_BTN_SQUARE}, {0x8000, CHIRAL_BTN_TRIANGLE} };
struct XiGate { Gate g; mandos::XiPad last; uint32_t pk; bool set; };
static void Xbox(XiGate& x, mandos::XiState* s, DWORD now) {
    auto& p = s->p; if (Shut(x.g, now)) memset(&p, 0, sizeof(p));
    else { uint32_t b = From(kXi, _countof(kXi), p.b) | (p.l2 > 8 ? CHIRAL_BTN_L2 : 0) | (p.r2 > 8 ? CHIRAL_BTN_R2 : 0), o = Pass(x.g, b, Rules(now), now); if (o != b) { p.b = (uint16_t)To(kXi, _countof(kXi), p.b, b, o); if ((b ^ o) & CHIRAL_BTN_L2) p.l2 = o & CHIRAL_BTN_L2 ? 255 : 0; if ((b ^ o) & CHIRAL_BTN_R2) p.r2 = o & CHIRAL_BTN_R2 ? 255 : 0; } }
    if (!x.set) x.pk = s->pk; if (!x.set || memcmp(&x.last, &p, sizeof(p))) { x.set = true; x.last = p; x.pk++; } s->pk = x.pk;
}
// Windows.Gaming.Input: +0 hora, +8 botones, +0x10 gatillos (2) y palancas (4). El juego se salta la lectura si la hora es la de la anterior: la pone Chiral, y siempre crece.
static const Bits kWgi[] = { {1, CHIRAL_BTN_OPTIONS}, {2, CHIRAL_BTN_CREATE}, {4, CHIRAL_BTN_CROSS}, {8, CHIRAL_BTN_CIRCLE}, {0x10, CHIRAL_BTN_SQUARE}, {0x20, CHIRAL_BTN_TRIANGLE}, {0x40, CHIRAL_BTN_DPAD_UP}, {0x80, CHIRAL_BTN_DPAD_DOWN}, {0x100, CHIRAL_BTN_DPAD_LEFT}, {0x200, CHIRAL_BTN_DPAD_RIGHT}, {0x400, CHIRAL_BTN_L1}, {0x800, CHIRAL_BTN_R1}, {0x1000, CHIRAL_BTN_L3}, {0x2000, CHIRAL_BTN_R3} };
struct WgiRead { uint64_t t; uint32_t b, pad; double e[6]; }; struct WgiGate { Gate g; uint64_t t; uint32_t b; double e[6]; bool set; };
static void Wgi(WgiGate& x, WgiRead* s, DWORD now) {
    if (Shut(x.g, now)) { s->b = 0; memset(s->e, 0, sizeof(s->e)); }
    else { uint32_t b = From(kWgi, _countof(kWgi), s->b) | (s->e[0] > 0.03 ? CHIRAL_BTN_L2 : 0) | (s->e[1] > 0.03 ? CHIRAL_BTN_R2 : 0), o = Pass(x.g, b, Rules(now), now); if (o != b) { s->b = To(kWgi, _countof(kWgi), s->b, b, o); if ((b ^ o) & CHIRAL_BTN_L2) s->e[0] = o & CHIRAL_BTN_L2 ? 1 : 0; if ((b ^ o) & CHIRAL_BTN_R2) s->e[1] = o & CHIRAL_BTN_R2 ? 1 : 0; } }
    if (!x.set || x.b != s->b || memcmp(x.e, s->e, sizeof(x.e))) { x.set = true; x.b = s->b; memcpy(x.e, s->e, sizeof(x.e)); x.t = s->t > x.t ? s->t : x.t + 1; } s->t = x.t;
}
// Teclado y raton. Una pulsacion que el juego no debe ver le llega como suelta. g_vk: por codigo de Windows, lo que esta pulsado y oculto (para GetKeyState).
static volatile LONG g_vk[8] = {};
static bool VkOn(int v) { return (g_vk[(v & 255) >> 5] >> (v & 31) & 1) != 0; }
static void VkSet(int v, bool on) { LONG bit = 1l << (v & 31); if (on) InterlockedOr(&g_vk[(v & 255) >> 5], bit); else InterlockedAnd(&g_vk[(v & 255) >> 5], ~bit); }
static int Side(const RAWKEYBOARD& k) { int v = k.VKey & 0xFF; bool e = (k.Flags & RI_KEY_E0) != 0; return v == VK_SHIFT ? (k.MakeCode == 0x36 ? VK_RSHIFT : VK_LSHIFT) : v == VK_CONTROL ? (e ? VK_RCONTROL : VK_LCONTROL) : v == VK_MENU ? (e ? VK_RMENU : VK_LMENU) : v; }   // GetKeyState tambien se puede preguntar por el lado
// Teclas que el juego tiene por pulsadas. Al abrir un menu con W mantenida, W ya no avisa sola (repite la ultima tecla): su suelta viaja en lugar del siguiente aviso, que el juego no iba a ver.
struct KeyDn { USHORT mk, fl, vk; }; static KeyDn g_kdn[256] = {};   // solo los toca el hilo que lee los avisos del juego
static bool SendUp(RAWKEYBOARD& k) { for (int i = 1; i < 256; i++) if (KeyDn& d = g_kdn[i]; d.vk) { VkSet(d.vk, true); VkSet(i, true); k.MakeCode = d.mk; k.Flags = (USHORT)(d.fl | RI_KEY_BREAK); k.VKey = d.vk; k.Message = WM_KEYUP; d = {}; return true; } return false; }
static volatile LONG g_lost = 0;   // el juego perdio el foco: lo que se suelte fuera no llega aqui
static volatile LONG g_mdn = 0;   // botones del raton que el juego tiene por pulsados
static uint8_t g_kheld[entrada::NKEYS] = {};   // lo pulsado de verdad; solo lo toca el hilo que lee los avisos
static bool Combo(const Snap* s, int i) { for (int q = 0; q < s->nk; q++) { const KAct& a = s->c[q]; bool in = false, all = true; for (int j = 0; j < a.n; j++) if (a.k[j] == i) in = true; else all &= g_kheld[a.k[j]] != 0; if (in && all) return true; } return false; }
static int RawIn(RAWINPUT* r, DWORD now) {   // devuelve lo que giro la rueda
    const Snap* s = Rules(now); uint32_t w = What(now); if (g_lost && InterlockedExchange(&g_lost, 0)) { memset(g_kdn, 0, sizeof(g_kdn)); memset(g_kheld, 0, sizeof(g_kheld)); InterlockedExchange(&g_mdn, 0); }
    if (r->header.dwType == RIM_TYPEKEYBOARD) {
        RAWKEYBOARD& k = r->data.keyboard; int v = k.VKey & 0xFF, i = entrada::KeyIndex((k.Flags & RI_KEY_E0 ? 0xE000u : 0u) | k.MakeCode); int sd = Side(k) & 255; KeyDn& me = g_kdn[sd]; const bool two = sd != v;   // Mayus, Ctrl y Alt: dos teclas con un mismo codigo
        if (i >= 0) g_kheld[i] = !(k.Flags & RI_KEY_BREAK);
        if (k.Flags & RI_KEY_BREAK) { VkSet(sd, false); VkSet(v, two && VkOn(sd ^ 1)); bool had = me.vk != 0; me = {}; if (!had && (w & CHIRAL_BLOCK_KEYS)) SendUp(k); return 0; }
        if ((w & CHIRAL_BLOCK_KEYS) || (i >= 0 && (s->key[i] || (!me.vk && Combo(s, i))))) { VkSet(v, true); VkSet(Side(k), true); } else if (!VkOn(sd)) { if (two) VkSet(v, false); me = { k.MakeCode, (USHORT)(k.Flags & (RI_KEY_E0 | RI_KEY_E1)), (USHORT)v }; return 0; }   // ya sin bloqueo: solo las que siguen pulsadas desde entonces
        if (me.vk) me = {}; else if ((w & CHIRAL_BLOCK_KEYS) && SendUp(k)) return 0;
        k.Flags |= RI_KEY_BREAK; k.Message = k.Message == WM_SYSKEYDOWN ? WM_SYSKEYUP : WM_KEYUP; return 0;
    }
    if (r->header.dwType != RIM_TYPEMOUSE) return 0; RAWMOUSE& m = r->data.mouse; int wheel = m.usButtonFlags & RI_MOUSE_WHEEL ? (SHORT)m.usButtonData : 0; bool shut = (w & CHIRAL_BLOCK_MOUSE) != 0;
    static const struct { USHORT dn, up; int vk; } b[5] = { {RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, VK_LBUTTON}, {RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, VK_RBUTTON}, {RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, VK_MBUTTON}, {RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, VK_XBUTTON1}, {RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, VK_XBUTTON2} };
    for (int i = 0; i < 5; i++) { LONG q = 1l << i; if (m.usButtonFlags & b[i].up) g_kheld[256 + i] = 0; if (m.usButtonFlags & b[i].dn) g_kheld[256 + i] = 1; if (m.usButtonFlags & b[i].up) { VkSet(b[i].vk, false); InterlockedAnd(&g_mdn, ~q); } else if (shut && (g_mdn & q)) { InterlockedAnd(&g_mdn, ~q); m.usButtonFlags |= b[i].up; VkSet(b[i].vk, true); }   // se abrio un menu con el boton pulsado: el juego lo recibe suelto
        if ((m.usButtonFlags & b[i].dn) && (shut || s->key[256 + i] || Combo(s, 256 + i))) { VkSet(b[i].vk, true); m.usButtonFlags &= ~b[i].dn; } else if (m.usButtonFlags & b[i].dn) InterlockedOr(&g_mdn, q); }
    if (shut) { if (!(m.usFlags & MOUSE_MOVE_ABSOLUTE)) m.lLastX = m.lLastY = 0; m.usButtonFlags &= ~(RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL); } return wheel;
}
static SHORT KeyOut(int v, SHORT r, DWORD now) { uint32_t w = What(now); bool mouse = v >= 1 && v <= 6 && v != 3; return VkOn(v) || (w & (mouse ? CHIRAL_BLOCK_MOUSE : CHIRAL_BLOCK_KEYS)) ? (SHORT)(r & 1) : r; }

// ---- lo pedido por los mods ------------------------------------------------------------------------------------------------------
struct Rule { ChHandle h; ChMod mod; ChHide r; }; struct Block { ChHandle h; ChMod mod; uint32_t what, keep; DWORD last; };
static SRWLOCK g_lock = SRWLOCK_INIT; static std::vector<Rule> g_rules; static std::vector<Block> g_blocks; static volatile LONG g_want = 0, g_wantWheel = 0, g_lastUse = 0; static DWORD g_refuse[258] = {}, g_ask[258] = {};   // cuando se solto el jugador, y la ultima vez que ese mod insistio
static bool Refused(ChMod m) {   // con el candado. Tres segundos; y a quien lo pide sin parar, hasta que pare un segundo
    DWORD now = Tick(); if (!g_refuse[m]) return false; if (now - g_refuse[m] < 3000 || (g_ask[m] && now - g_ask[m] < 1000)) { g_ask[m] = now; return true; } g_refuse[m] = g_ask[m] = 0; return false;
}
static void (*g_told)(ChMod, const char*) = nullptr; static bool (*g_hold)(ChMod) = nullptr;   // g_hold: el mod aun no ha terminado de cargar
struct Lock { Lock() { AcquireSRWLockExclusive(&g_lock); } ~Lock() { ReleaseSRWLockExclusive(&g_lock); } };
static void Sum() {   // con el candado
    uint32_t w = 0; DWORD now = Tick(); int far_ = 0; for (auto& b : g_blocks) { w |= b.what; int l = (int)(b.last + b.keep - now); if (l > far_) far_ = l; } InterlockedExchange(&g_until, (LONG)(now + far_)); InterlockedExchange(&g_what, (LONG)w); if (w) InterlockedExchange(&g_lastUse, (LONG)now);
}
static bool Cancel(ChMod mod, ChHandle h) {
    bool blk = false, ok = false; { Lock l; for (size_t i = 0; i < g_rules.size(); i++) if (g_rules[i].h == h && g_rules[i].mod == mod) { g_rules.erase(g_rules.begin() + i); return true; } for (size_t i = 0; i < g_blocks.size(); i++) if (g_blocks[i].h == h && g_blocks[i].mod == mod) { g_blocks.erase(g_blocks.begin() + i); blk = ok = true; Sum(); break; } }
    if (blk && g_told) g_told(mod, "cancel"); return ok;
}
static void Drop(ChMod mod, const char* why, bool rules) {   // mod 0 = todos
    std::vector<ChMod> who; { Lock l; for (size_t i = 0; i < g_blocks.size();) if (!mod || g_blocks[i].mod == mod) { who.push_back(g_blocks[i].mod); g_blocks.erase(g_blocks.begin() + i); } else i++; if (rules) for (size_t i = 0; i < g_rules.size();) if (g_rules[i].mod == mod) g_rules.erase(g_rules.begin() + i); else i++; if (!who.empty()) Sum(); }
    for (ChMod m : who) if (g_told) g_told(m, why);
}
static void Expire(bool focus) {   // cada 50 ms, desde su hilo: ni un fotograma parado lo retiene
    std::vector<ChMod> who; { Lock l; DWORD now = Tick(); if (!focus) for (auto& b : g_blocks) b.last = now; for (size_t i = 0; i < g_blocks.size();) if (now - g_blocks[i].last > g_blocks[i].keep) { who.push_back(g_blocks[i].mod); g_blocks.erase(g_blocks.begin() + i); } else i++; if (!g_blocks.empty() || !who.empty()) Sum(); }
    for (ChMod m : who) if (g_told) g_told(m, "timeout");
}
template <class B> static void Publish(uint64_t flags, const B& binds) {   // hilo del juego, en cada fotograma
    static Snap s; memset(&s, 0, sizeof(s)); auto add = [&](uint32_t pad, uint32_t with, uint32_t wait) { if (s.n < MAXR) s.a[s.n++] = { pad, with, wait }; };
    { Lock l; for (auto& r : g_rules) if (!(g_hold && g_hold(r.mod)) && (r.r.when ? r.r.when : CHIRAL_ST_PLAYING) & flags) { if (r.r.pad) add(r.r.pad, r.r.with, r.r.with ? (r.r.wait_ms ? r.r.wait_ms : 120) : 0); for (uint32_t k : r.r.keys) { int i = k ? entrada::KeyIndex(k) : -1; if (i >= 0) { s.key[i] = 1; s.anyKey = true; } } } }
    for (auto* b : binds) if (b->hide && b->on && b->ready && !b->c.off && !b->wait && (b->when == CHIRAL_WHEN_ALWAYS || (b->when & flags))) { uint32_t h = b->hide & b->c.pad; if (h) add(h, b->c.pad & ~h, b->c.pad & ~h ? 120u : 0u); }
    for (auto* b : binds) if (b->hideKeys && b->on && b->ready && !b->c.off && !b->wait && s.nk < MAXR && (b->when == CHIRAL_WHEN_ALWAYS || (b->when & flags))) { KAct a = {}; for (uint32_t k : b->c.keys) { int i = k ? entrada::KeyIndex(k) : -1; if (i >= 0) a.k[a.n++] = (int16_t)i; } if (a.n) { s.c[s.nk++] = a; s.anyKey = true; } }
    if (s.n || s.anyKey) InterlockedExchange(&g_lastUse, (LONG)Tick()); if (memcmp(&s, g_snap, sizeof(s))) { g_at = (g_at + 1) & 63; g_ring[g_at] = s; InterlockedExchangePointer((void* volatile*)&g_snap, &g_ring[g_at]); } InterlockedExchange(&g_frameT, (LONG)Tick());
}
} // namespace ocultar
