// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// partida.h (H13): clima y hora, pedidos, carga, y avisos de partida guardada o cargada. SOLO LECTURA; todo en el hilo del juego.
// - Clima: [DSWeatherManager]; dos consultas del juego que solo leen. Hora: [[GameModule]+0x58]+0x20 (0 a 24) y +0x28 (dia).
// - Pedidos: [[DSMissionSystem]+0x10] +0x38 cuantos y +0x40 lista; ficha +0x22 estado, +0x28 numero, +0x10 recurso (uuid en +0x10, numero visible en +0x3C).
// - Carga: [DSBaggageManager] +0x30 cuantas y +0x38 tabla de 0x160 bytes cada una; cerradura SRW en +0x36738 (nunca se espera).
// - Guardar y cargar: SaveGameSystem es una cola de ordenes. Se mira la primera en cada fotograma: no se engancha nada.
#pragma once
#include <map>
#include "entidades.h"

namespace partida {
typedef float(__fastcall* RainFn)(const double*); typedef uint8_t(__fastcall* TypeFn)(void*, const double*, float); typedef float(__fastcall* WeightFn)(uintptr_t);
static uintptr_t g_weather = 0, g_weatherVt = 0, g_game = 0, g_gameVt = 0, g_orders = 0, g_ordersVt = 0, g_cargo = 0, g_cargoVt = 0, g_itemVt = 0, g_app = 0, g_saveVt = 0; static RainFn g_rain = nullptr; static TypeFn g_type = nullptr; static WeightFn g_weigh = nullptr;
static volatile LONG g_badW = 0, g_badC = 0; static uintptr_t g_lock = 0, g_phase = 0, g_phaseVt = 0; static bool g_load = false;   // g_load: la firma que comprueba los pesos de Sam
static bool g_offW = false, g_offC = false;   // g_lock: solo comprueba que la cerradura sigue en +0x36738
static bool HasWeather() { return g_weather && g_weatherVt && g_rain && g_type && !g_badW && !g_offW; } static bool HasTime() { return g_game && g_gameVt; } static bool HasOrders() { return g_orders && g_ordersVt; } static bool HasCargo() { return g_cargo && g_cargoVt && g_itemVt && g_weigh && g_lock && !g_badC && !g_offC; } static bool HasSaves() { return g_app && g_saveVt; }
static bool Here() { return fotograma::g_tid && GetCurrentThreadId() == fotograma::g_tid; }
static bool Obj(uintptr_t at, uintptr_t cls, uintptr_t& o) { uintptr_t vt = 0; return mundo::R(at, o) && o && mundo::R(o, vt) && vt == cls; }
template <class F> static bool Do(F f) { __try { f(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) {} return false; }

static int World(ChWorld& w) {
    uintptr_t o = 0, r = 0; double p[3]; bool any = false; w.flags = 0; w.weather = 0; w.day = 0; w.rain = w.hour = 0; w.threat = 0; w.speed = 1;
    if (HasWeather() && !(mundo::Flags() & (CHIRAL_ST_LOADING | CHIRAL_ST_ZONE_CHANGE | CHIRAL_ST_FAST_TRAVEL)) && mundo::SamPos(p) && Obj(g_weather, g_weatherVt, o) && mundo::R(o + 0x6B10, r) && r) {   // +0x6B10: su rejilla; el juego no mira si falta
        float v = 0; uint8_t t = 9; if (!Do([&] { v = g_rain(p); t = g_type(nullptr, p, 0); })) { InterlockedExchange(&g_badW, 1); sam::g_say(CHIRAL_LOG_ERROR, "Weather: the game's function failed. It is off until the game restarts."); }
        else if (isfinite(v) && t <= 3) { any = true; w.flags |= CHIRAL_WORLD_WEATHER; w.weather = t; w.rain = v < 0 ? (v < -1 ? 1 : -v) : 0; uint8_t b = 0; if (mundo::R(o + 0x6B52, b) && b) w.flags |= CHIRAL_WORLD_AURORA; if (mundo::R(o + 0x6B54, b) && b) w.flags |= CHIRAL_WORLD_SANDSTORM; }
    }
    float h = -1; int d = 0; if (HasTime() && Obj(g_game, g_gameVt, o) && mundo::R(o + 0x58, r) && r && mundo::R(r + 0x20, h) && mundo::R(r + 0x28, d) && h >= 0 && h <= 24 && d >= 0) { any = true; w.flags |= CHIRAL_WORLD_TIME; w.hour = h; w.day = d; }
    // La fase de la musica: [g_phase]+0x20 = DSBgmPhaseResource (o nada), +0x20 su numero en EDSBgmPhase
    uint8_t f = 0; uintptr_t q = 0; if (g_phase && g_phaseVt && mundo::Sam() && mundo::R(g_phase, o) && o && mundo::R(o + 0x20, r) && (!r || (mundo::R(r, q) && q == g_phaseVt && mundo::R(r + 0x20, f)))) { any = true; w.flags |= CHIRAL_WORLD_THREAT; w.threat = !f ? CHIRAL_THREAT_NONE : f == 1 ? CHIRAL_THREAT_BT_NOTICE : f == 2 ? CHIRAL_THREAT_BT_DANGER : f <= 7 ? CHIRAL_THREAT_BT_CATCHER : f <= 15 ? CHIRAL_THREAT_PEOPLE : CHIRAL_THREAT_OTHER; } { float s = mundo::SpeedRaw(); if (s >= 0) { any = true; w.flags |= CHIRAL_WORLD_SPEED; w.speed = s; } } return any;
}
static int Load(ChSam* s) {   // +0x444 lo que lleva y +0x44C lo que puede, en el jugador; la bateria, en [Sam+0x56D0]
    uintptr_t e = mundo::Sam(), p = 0, b = 0; float a = 0, m = 0; if (!s || s->size < sizeof(ChSam)) return 0; uint32_t z = s->size; memset(s, 0, sizeof(*s)); s->size = z; if (!g_load || !e || !mundo::R(e + 0x338, p)) return 0;
    if (mundo::R(p + 0x444, a) && mundo::R(p + 0x44C, m) && isfinite(a) && isfinite(m) && a >= 0 && a < 1e5 && m > 0 && m < 1e5) { s->flags |= CHIRAL_SAM_WEIGHT; s->weight = a; s->max_weight = m; }
    if (mundo::R(e + 0x56D0, b) && b && mundo::R(b + 0x16C60, a) && mundo::R(b + 0x16C64, m) && isfinite(a) && isfinite(m) && a >= 0 && m > 0 && m < 1e6 && a <= m * 1.01f) { s->flags |= CHIRAL_SAM_BATTERY; s->battery = a; s->max_battery = m; } return s->flags != 0;
}
static const uint32_t EVERY = ~0u;   // tambien los escondidos
static int Orders(uint32_t state, ChOrder* out, uint32_t cap) {
    uintptr_t o = 0, m = 0, l = 0; int n = 0, k = 0; if (!Here() || !HasOrders() || !mundo::Sam() || !Obj(g_orders, g_ordersVt, o) || !mundo::R(o + 0x10, m) || !m || !mundo::R(m + 0x38, n) || n < 0 || n > 20000 || !mundo::R(m + 0x40, l) || (n && !l)) return -1;
    for (int i = 0; i < n; i++) {
        uintptr_t f = 0, r = 0; uint64_t id = 0; ChOrder c = {}; if (!mundo::R(l + 8 * (uintptr_t)i, f) || !f || !mundo::R(f + 0x22, c.state) || (state == EVERY ? false : state ? c.state != state : c.state == CHIRAL_ORDER_HIDDEN) || !mundo::R(f + 0x28, id)) continue;
        c.number = (uint32_t)(id & 0x1FFFFFFF); c.type = (uint8_t)(id >> 32 & 0x3F); c.category = (uint8_t)(id >> 40 & 0xF); if (mundo::R(f + 0x10, r) && r) { mundo::Rd(r + 0x10, c.uuid, 16); mundo::R(r + 0x3C, c.display); } if ((uint32_t)k < cap) out[k] = c; k++;
    }
    return k;
}
static float Part(uintptr_t b, uint32_t at, uintptr_t rec, uint32_t mx) { float a; uint32_t m; return mundo::R(b + at, a) && mundo::R(rec + mx, m) && isfinite(a) && m > 0 ? (a < 0 ? 0 : a > (float)m ? 1 : a / (float)m) : -1; }   // el maximo es un entero (0x122EAE0)
// Quien lleva cada cosa. Los portadores son un arbol (+0x48 cuantos hijos, +0x50 cuales): la mochila puesta cuelga de Sam, y al dejarla en el suelo ya no. Es como suma el juego su peso (0x11996A0).
struct Who { uintptr_t p[64]; uint8_t mark[64]; int n = 0; uint8_t Of(uintptr_t c) const { for (int i = 0; i < n; i++) if (p[i] == c) return mark[i]; return 0; }
    void Add(uintptr_t c, uint8_t m, int deep) { int k = 0; uintptr_t l = 0, h = 0; if (!c || n >= 64 || deep > 4 || Of(c)) return; p[n] = c; mark[n++] = m; if (mundo::R(c + 0x48, k) && k > 0 && k <= 32 && mundo::R(c + 0x50, l) && l) for (int i = 0; i < k; i++) if (mundo::R(l + 8 * (uintptr_t)i, h)) Add(h, m, deep + 1); } };
static int Cargo(const double* pos, double radius, ChCargo* out, uint32_t cap) {
    uintptr_t g = 0, base = 0; int n = 0; double sp[3]; if (!Here() || !HasCargo() || !mundo::SamPos(sp) || !Obj(g_cargo, g_cargoVt, g)) return -1; SRWLOCK* k = (SRWLOCK*)(g + 0x36738); bool got = false; uint64_t was = 0; if (!mundo::R(g + 0x36738, was) || (was && ((was & 15) != 1 || was > 0x1000))) { static int told = 0; if (told++ < 5) sam::g_say(CHIRAL_LOG_WARN, "Cargo: busy now (%llX).", (unsigned long long)was); return -1; }   // libre o con pocos lectores; otra cosa, ni tocarla
    if (!Do([&] { got = TryAcquireSRWLockShared(k) != 0; }) || !got) return -1;
    struct Raw { ChCargo c; uintptr_t b; double d; }; static std::vector<Raw> v; v.clear(); bool ok = mundo::R(g + 0x30, n) && mundo::R(g + 0x38, base) && n >= 0 && n <= 32768 && (!n || base); Who who; uintptr_t me = 0, cart = 0, l = 0, bp = 0, it = 0, sl = 0, at = 0; int extra = 0; uint8_t hand = 0;
    if (mundo::R(g + 0x24288, me)) who.Add(me, 1, 0); if (mundo::R(g + 0x242A8, it) && it && mundo::R(it + 0x98, sl) && sl && mundo::R(sl, hand) && (hand == 8 || hand == 9) && mundo::R(sl + 8, at) && who.Of(at) == 1 && mundo::R(g + 0x24290, bp)) who.Add(bp, 1, 0);   // la mochila en la mano, como la cuenta el juego (0x10B8B11)
    if (mundo::R(g + 0x24298, extra) && extra > 0 && extra <= 16 && mundo::R(g + 0x242A0, l) && l) for (int i = 0; i < extra; i++) if (mundo::R(l + 8 * (uintptr_t)i, cart)) who.Add(cart, 2, 0);
    for (int i = 0; ok && i < n; i++) {
        uintptr_t b = base + 0x160 * (uintptr_t)i, vt = 0, rec = 0, slot = 0, by = 0; uint8_t st = 0; uint64_t ord = 0; Raw r = {}; if (!mundo::R(b, vt) || vt != g_itemVt || !mundo::R(b + 0x83, st) || !st || st == 3 || !mundo::R(b + 0x18, r.c.id) || !mundo::R(b + 0x38, rec) || !rec || !mundo::Rd(b + 0x40, r.c.pos, 24)) continue;
        if (mundo::R(b + 0x98, slot) && slot && mundo::R(slot + 8, by) && by) { mundo::R(by + 0x10, r.c.carrier); r.c.with_sam = who.Of(by); } if (r.c.carrier == 1 || r.c.carrier == 19) { if (r.c.with_sam == 1) memcpy(r.c.pos, sp, 24); }   // a la espalda: donde esta Sam
        if (!isfinite(r.c.pos[0]) || !isfinite(r.c.pos[1]) || !isfinite(r.c.pos[2])) continue; if (pos ? !((r.d = sam::Far(r.c.pos, pos)) <= radius) : !r.c.with_sam) continue; if (!pos) r.d = i;
        if (mundo::R(b + 0x28, ord)) r.c.order = (uint32_t)(ord & 0x1FFFFFFF); r.c.container = Part(b, 0x84, rec, 0x68); r.c.contents = Part(b, 0x88, rec, 0x64); r.b = b; v.push_back(r);
    }
    ReleaseSRWLockShared(k); if (!ok) return -1; std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.d != b.d ? a.d < b.d : a.c.id < b.c.id; });
    for (uint32_t i = 0; i < cap && i < v.size(); i++) { float w = 0; uintptr_t vt = 0; uint64_t id = 0; if (!mundo::R(v[i].b, vt) || vt != g_itemVt || !mundo::R(v[i].b + 0x18, id) || id != v[i].c.id) { out[i] = v[i].c; continue; } if (!Do([&] { w = g_weigh(v[i].b); })) { static int bad = 0; w = 0; if (++bad >= 5) { InterlockedExchange(&g_badC, 1); sam::g_say(CHIRAL_LOG_ERROR, "Cargo: the game's function failed. It is off until the game restarts."); return -1; } } v[i].c.weight = isfinite(w) && w > 0 ? w : 0; out[i] = v[i].c; } return (int)v.size();
}

// Pedidos que cambian de estado, una vez por segundo y solo si alguien lo pidio
static void OrdersStep(const ChFrame* f) {
    static double next = 0; static std::map<uint32_t, uint16_t> was; static bool base = false; static uintptr_t who = 0; double now = fotograma::Now(); if (now < next) return; next = now + 1; uintptr_t s = mundo::Sam();
    if (!HasOrders() || !s || s != who || (mundo::Flags() & CHIRAL_ST_LOADING) || !enlinea::Wanted(CHIRAL_EV_ORDER)) { who = s; base = false; was.clear(); return; } static std::vector<ChOrder> v(512); int n = Orders(EVERY, v.data(), (uint32_t)v.size()); if (n > (int)v.size()) { v.resize(n + 64); n = Orders(EVERY, v.data(), (uint32_t)v.size()); } if (n < 0) return; if (n > (int)v.size()) n = (int)v.size();
    static std::vector<ChEvent> tell; tell.clear(); for (int i = 0; i < n; i++) { const ChOrder& o = v[i]; auto it = was.find(o.number); uint16_t b = it == was.end() ? 0 : it->second; if (it != was.end() && b == o.state) continue; was[o.number] = o.state; if (!base || tell.size() >= 200) continue; ChEvent e = { sizeof(e), CHIRAL_EV_ORDER, f->number }; e.state_before = b; e.order = o; tell.push_back(e); } base = true; auto l = tell; for (auto& e : l) sam::Tell(e);
}

// La orden que va primera en la cola: guardar acaba en el estado 3 o 4; cargar pasa por 0x10 a 0x13 y desaparece. +0x193 dice como fue el ultimo guardado, y solo vale en ese momento.
static uintptr_t g_o = 0; static uint8_t g_st = 0; static bool g_skip = false;
static void Told(uint64_t frame, uint32_t what) { static const char* const n[] = { "", "saved", "the save failed", "loaded", "the load failed" }; static int k = 0; if (k++ < 200) sam::g_say(CHIRAL_LOG_DEBUG, "Save game: %s.", n[what - CHIRAL_SAVED + 1]); ChEvent e = { sizeof(e), CHIRAL_EV_SAVE, frame }; e.what = what; sam::Tell(e); }
static void Step(const ChFrame* f) {
    uintptr_t a = 0, s, vt = 0, l = 0, o = 0; int n = 0; if (!HasSaves() || !mundo::R(g_app, a) || !a) return; s = a + 0x298; if (!mundo::R(s, vt) || vt != g_saveVt || !mundo::R(s + 0xA8, n) || n < 0 || n > 1000) { g_o = 0; return; } uint8_t st = 0, q = 0; if (n && (!mundo::R(s + 0xB0, l) || !l || !mundo::R(l, o) || !o || !mundo::R(o + 0x10, st))) return;
    { static int k = 0; if ((o != g_o || st != g_st) && k < 200) { k++; sam::g_say(CHIRAL_LOG_DEBUG, "Save game: order %d, step 0x%X (%d waiting).", o != 0, st, n); } }
    if (g_o && (o != g_o || (st < g_st && (g_st == 3 || g_st == 4 || (g_st >= 0x10 && g_st <= 0x13)) && st < 3))) {   // acabo; la siguiente puede ocupar el mismo sitio
        uint8_t was = g_st, r = 0; bool skip = g_skip; g_o = 0; if (was == 3 || was == 4) { if (!skip && mundo::R(s + 0x193, r) && (r == 1 || r == 2)) Told(f->number, r == 1 ? CHIRAL_SAVED : CHIRAL_SAVE_FAILED); }
        else if (was >= 0x10 && was <= 0x13) Told(f->number, CHIRAL_LOADED); else if (was == 0xB || was == 0xC || was == 0xD || was == 0x17) Told(f->number, CHIRAL_LOAD_FAILED);
    }
    g_o = o; g_st = st; g_skip = o && mundo::R(o + 0x149, q) && q == 4;
}
} // namespace partida
