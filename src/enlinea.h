// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// enlinea.h (H11): si la sesion en linea del juego esta iniciada, y las construcciones que el juego tiene en el mapa, con su origen (del mundo, de Sam o de otro jugador).
// SOLO LECTURA: no envia nada, no llama a ninguna funcion de red y no da nombres ni cuentas de otros jugadores. Asi debe seguir.
// - Sesion: [DSNetLoginManagerSteam]+8 == 3, lo mismo que mira DSNetOnlineObjectCommand/IsLogin.
// - Construcciones: [DSConstructionManager] +0x60 cerradura SRW, +0xB8 cuantas, +0xC0 lista; el indice de cada una sale de [+0x68] y la ficha, de la tabla +0x58. Es lo que hace GetNearestConstructionPointId.
// - Ficha: +0x8 entidad (-1 = ninguna), +0x10 posicion, +0x80 zona, +0x160 numero, +0x164 tipo, +0x16C origen (0, 1, 2), +0x192 y +0x195 fuera de uso, +0x1E0 nivel.
#pragma once
#include <algorithm>
#include <vector>
#include "mundo.h"
#include "fotograma.h"
#include "sam.h"

namespace enlinea {
typedef uint8_t(__fastcall* AreaFn)(uint32_t);   // la zona de la ficha es la de ahora; solo consulta
static uintptr_t g_login = 0, g_loginVt = 0, g_mgr = 0, g_mgrVt = 0; static AreaFn g_area = nullptr; static volatile LONG g_bad = 0;
static bool HasOnline() { return g_login && g_loginVt; }
static bool HasList() { return g_mgr && g_mgrVt && g_area && !g_bad; }

static int Online() { uintptr_t o = 0, vt = 0; uint8_t s = 0; if (!HasOnline() || !mundo::R(g_login, o) || !o || !mundo::R(o, vt) || vt != g_loginVt || !mundo::R(o + 8, s) || s > 7) return CHIRAL_ONLINE_UNKNOWN; return s == 3 ? CHIRAL_ONLINE_ON : CHIRAL_ONLINE_OFF; }

struct Raw { ChStructure s; uint16_t area; };
// 1 = leidas; 0 = no hay mapa cargado o la lista esta ocupada; -1 = algo no cuadra
static int ReadAll(uintptr_t m, std::vector<Raw>& out) {
    int n = 0; uintptr_t list = 0, table = 0; if (!mundo::R(m + 0xB8, n) || !mundo::R(m + 0xC0, list) || !mundo::R(m + 0x58, table) || n < 0 || n > 32768) return -1; if (!n) return 1; if (!list || !table) return -1;
    for (int i = 0; i < n; i++) {
        uintptr_t e = 0, p = 0; int64_t h = 0, ent = 0; uint8_t off[4], cat = 0, org = 0; Raw r = {}; if (!mundo::R(list + 8 * (uintptr_t)i, e) || !e || !mundo::R(e + 0x68, h) || !mundo::R(table + 8 * (uintptr_t)((h >> 41) & 0x7FFF), p) || !p) continue;
        if (!mundo::R(p + 8, ent) || ent == -1 || !mundo::R(p + 0x192, off) || off[0] || off[3] || !mundo::R(p + 0x164, cat) || !mundo::R(p + 0x16C, org) || cat >= 35 || org > 2 || !mundo::R(p + 0x160, r.s.id) || r.s.id == -1 || !mundo::R(p + 0x1E0, r.s.level) || !mundo::R(p + 0x80, r.area) || !mundo::Rd(p + 0x10, r.s.pos, 24)) continue;
        if (!isfinite(r.s.pos[0]) || !isfinite(r.s.pos[1]) || !isfinite(r.s.pos[2])) continue; r.s.kind = cat; r.s.origin = org; out.push_back(r);
    }
    return 1;
}
static bool Here(uint16_t a, bool& in) { __try { in = g_area(a) != 0; return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
// Solo en el hilo del juego. Nunca espera la cerradura: si el juego la tiene, se deja para despues.
static int All(std::vector<Raw>& out) {
    out.clear(); uintptr_t m = 0, vt = 0; if (!HasList() || !mundo::R(g_mgr, m) || !m || !mundo::R(m, vt) || vt != g_mgrVt) return 0; SRWLOCK* k = (SRWLOCK*)(m + 0x60);
    if (!TryAcquireSRWLockShared(k)) return 0; int r = ReadAll(m, out); ReleaseSRWLockShared(k); if (r != 1) { out.clear(); return r; }
    static std::vector<std::pair<uint16_t, bool>> seen; seen.clear();   // una pregunta por zona, no por construccion
    for (size_t i = 0; i < out.size();) { bool in = false, known = false; for (auto& x : seen) if (x.first == out[i].area) { in = x.second; known = true; } if (!known && !Here(out[i].area, in)) { InterlockedExchange(&g_bad, 1); out.clear(); sam::g_say(CHIRAL_LOG_ERROR, "Structures: the game's function failed. They are off until the game restarts."); return -1; } if (!known) seen.push_back({ out[i].area, in }); if (in) i++; else { out[i] = out.back(); out.pop_back(); } }
    return 1;
}
static int Near(const double* pos, double radius, uint32_t origins, ChStructure* out, uint32_t cap) {
    if (!fotograma::g_tid || GetCurrentThreadId() != fotograma::g_tid || !HasList() || !mundo::Sam()) return -1; static std::vector<Raw> v; if (All(v) != 1) return -1; static std::vector<std::pair<double, const Raw*>> c; c.clear();
    for (auto& r : v) { double d = sam::Far(r.s.pos, pos); if (d <= radius && (!origins || (origins >> r.s.origin & 1))) c.push_back({ d, &r }); } std::sort(c.begin(), c.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first < b.first : a.second->s.id < b.second->s.id; });
    for (uint32_t i = 0; i < cap && i < c.size(); i++) out[i] = c[i].second->s; return (int)c.size();
}

// Avisos. Lo que ya estaba al cargar no se avisa: solo lo de otros jugadores que aparece despues. Se mira una vez por segundo y solo si alguien escucha.
static int g_was = -1; static bool g_base = false; static double g_next = 0; static std::vector<int32_t> g_seen; static std::vector<ChStructure> g_queue; static bool (*g_luaWants)(uint32_t) = nullptr;
static bool Wanted(uint32_t kind) { bool w = false; AcquireSRWLockShared(&sam::g_lock); for (auto e : sam::g_evs) w |= (e->kinds & kind) != 0; ReleaseSRWLockShared(&sam::g_lock); return w || (g_luaWants && g_luaWants(kind)); }
static void Step(const ChFrame* f) {
    int on = Online(); if (on != g_was) { int b = g_was < 0 ? CHIRAL_ONLINE_UNKNOWN : g_was; g_was = on; if (on != b) { static int k = 0; if (k++ < 100) sam::g_say(CHIRAL_LOG_INFO, "Online session: %s.", on == CHIRAL_ONLINE_ON ? "on" : on == CHIRAL_ONLINE_OFF ? "off" : "unknown"); ChEvent e = { sizeof(e), CHIRAL_EV_ONLINE, f->number }; e.online = on; e.online_before = b; sam::Tell(e); } }
    if (!HasList()) return; if (!mundo::Sam() || (mundo::Flags() & (CHIRAL_ST_LOADING | CHIRAL_ST_ZONE_CHANGE | CHIRAL_ST_FAST_TRAVEL))) { g_base = false; g_seen.clear(); g_queue.clear(); g_next = fotograma::Now() + 5; return; }   // 5 s para que el mapa termine de llegar
    for (int i = 0; i < 8 && !g_queue.empty(); i++) { ChEvent e = { sizeof(e), CHIRAL_EV_STRUCTURE, f->number }; e.structure = g_queue.front(); g_queue.erase(g_queue.begin()); sam::Tell(e); }
    double now = fotograma::Now(); if (now < g_next) return; g_next = now + 1; if (!Wanted(CHIRAL_EV_STRUCTURE)) { g_base = false; g_seen.clear(); return; }
    static std::vector<Raw> v; if (All(v) != 1) return; std::vector<int32_t> ids; int n[3] = {}; for (auto& r : v) { n[r.s.origin]++; if (r.s.origin == CHIRAL_ORIGIN_OTHER_PLAYER) { ids.push_back(r.s.id); if (g_base && !std::binary_search(g_seen.begin(), g_seen.end(), r.s.id) && g_queue.size() < 256) g_queue.push_back(r.s); } }
    if (!g_base) { static int k = 0; if (k++ < 20) sam::g_say(CHIRAL_LOG_INFO, "Structures on the map: %d of the world, %d of the player, %d of other players.", n[0], n[1], n[2]); } std::sort(ids.begin(), ids.end()); g_seen.swap(ids); g_base = true;
}
static const char* const kKind[] = { "delivery_base", "prepper_shelter", "safe_house", "postbox", "watchtower", "catapult", "generator", "timefall_shelter", "enemy_post", "zipline", "ladder", "climbing_anchor", "bridge", "road",
    "catapult_shell", "chiral_bridge", "jump_ramp", "mine", "mining_station", "chiral_jammer", "fast_travel_station", "electric_wall", "shield", "fixed_gun", "turret_terminal", "monorail", "boring_machine", "mining_shelf",
    "searchlight", "weapon_factory", "mech_factory", "factory_terminal", "water_gun", "chiral_shock_cannon", "compact_light" };
static_assert(_countof(kKind) == 35, "EDSConstructionPointCategory");
static const char* const kOrigin[] = { "world", "player", "other_player" };
} // namespace enlinea
