// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// entidades.h (H13): lo que hay alrededor (personas, criaturas, maquinas, carga, vehiculos...), y avisos cuando aparece, desaparece, pierde salud o muere. SOLO LECTURA.
// - EntityManagerGame: por cada tipo (EDSContentType, 0 a 68) una ficha en +0x20E0 + tipo*0xE8: +0xD8 cuantos caben y +0xE0 la lista de punteros, con huecos a 0.
// - Entidad: +0xE8 posicion, +0x100 giro, +0x198 bando (+0x20 su nombre), +0x320 su numero: el tipo en el byte alto y el hueco en los bits 41 a 55.
#pragma once
#include <algorithm>
#include <map>
#include <vector>
#include "mundo.h"
#include "fotograma.h"
#include "sam.h"
#include "enlinea.h"

namespace entidades {
enum { KINDS = 69, LISTS = 58, CAP = 16384, MAXALL = 20000 }; static uintptr_t g_mgr = 0, g_mgrVt = 0, g_lo = 0, g_hi = 0;   // g_lo y g_hi: la imagen del juego
static bool Has() { return g_mgr && g_mgrVt; }
static const char* const kKind[KINDS] = { "player", "bandit", "bandit_cp", "baggage", "unknown", "catcher", "gazer", "unknown", "ladder", "bridge", "field_rope", "trace_point", "signboard", "vehicle_motorbike", "vehicle_truck", "vehicle_speed_car", "vehicle_coffin", "baggage_system_warehouse", "fixed_gun", "collectible", "mission_delivered_storage", "baggage_system_terminal_shelf", "private_room_storage", "area_change_storage", "player_backup", "jellyfish", "shell_launcher", "unknown", "catcher_dummy", "capturable_animal", "higgs", "construction", "ghost_mech_cp", "mech_soldier", "deng", "drone", "baggage_dog", "mech_bike", "mech_octopus", "chiral_creature_rat", "chiral_creature_snake", "chiral_creature_spider", "chiral_creature_bat", "hunter", "capsule_catcher", "weapon", "throwable", "hologram", "monorail", "neil", "support_hunter", "ew_mine", "backpack", "red_samurai", "chiral_creature_gold_rat", "octopus_mech_tar_wall", "rescued_npc", "magellan", "gods_hand", "gimmick", "annihilation_strand_marker", "firing_target", "smoke", "dps_measurer", "catcher_floating_rock", "disable_bulletmark_entity", "unknown", "unknown", "odradek_body" };
static uintptr_t g_dmgType = 0, g_life[5] = {}, g_lowType = 0, g_lowVt = 0;   // la vida de los personajes no jugables va en un componente aparte
static bool HasHealth() { return Has() && g_dmgType && g_life[0]; }
static bool IsLife(uintptr_t vt) { for (auto x : g_life) if (x && vt == x) return true; return false; }   // la base y las de bandidos, guerreros, mecas y Neil
// Los componentes de una entidad: +0xA8 punteros, +0xB0 cuantos, +0xB8 sus tipos (u16, en orden). El tipo pedido es {numero, cuantos hijos tiene}. Lo mismo que hace el juego, solo leyendo.
static uintptr_t Component(uintptr_t e, uintptr_t type) {
    uint16_t t[2]; int n = 0; uintptr_t ids = 0, ptrs = 0, c = 0; uint16_t v[512]; if (!type || !mundo::Rd(type, t, 4) || !mundo::R(e + 0xB0, n) || n <= 0 || n > 512 || !mundo::R(e + 0xB8, ids) || !mundo::R(e + 0xA8, ptrs) || !mundo::Rd(ids, v, 2 * (size_t)n)) return 0;
    for (int i = 0; i < n; i++) if (v[i] >= t[0] && (uint16_t)(v[i] - t[0]) <= t[1]) return mundo::R(ptrs + 8 * (uintptr_t)i, c) ? c : 0; return 0;
}
static bool Num(float a, float m) { return isfinite(a) && isfinite(m) && m > 0 && m < 1e9f && a > -1e9f && a <= m * 100; }
static void Health(uintptr_t e, ChEntity& o) {
    uint64_t f = 0; if (mundo::R(e + 0x98, f) && (f >> 8 & 1)) o.flags |= CHIRAL_ENT_DEAD; if (f >> 9 & 1) o.flags |= CHIRAL_ENT_ASLEEP;   // MsgEntitySleep (0x1368A0); visto el 23-dic-2026: las 13 maquinas sin vida lo tenian
    float a = 0, m = 0; uintptr_t c = 0, l = 0, vt = 0; bool ok = false;
    if (o.kind == 0) { ok = mundo::R(e + 0x56C8, c) && c && mundo::R(c + 0x2D0, l) && l && mundo::R(l + 0xD8, a) && mundo::R(l + 0xDC, m) && Num(a, m); }
    else {
        uint8_t v = 0; if (HasHealth() && (c = Component(e, g_dmgType)) != 0 && mundo::R(c + 0x168, l) && l && mundo::R(l, vt) && IsLife(vt) && mundo::R(l + 0x28, v) && (v & 1)) ok = mundo::R(l + 0x34, a) && mundo::R(l + 0x38, m) && Num(a, m);
        if (!ok) { float x = 0, y = 0; uintptr_t r = 0; if (mundo::R(e + 0xD0, c) && c && mundo::R(c + 0x74, a) && mundo::R(c + 0x30, r) && r && mundo::R(r + 0x24, x) && mundo::R(c + 0x84, y)) { m = x + y; ok = Num(a, m); } }
        int s = 0; if (o.kind == 1 && (c = Component(e, g_lowType)) != 0 && mundo::R(c, vt) && vt == g_lowVt && mundo::R(c + 0x2D8, s) && s > 1 && s <= 8) o.flags |= CHIRAL_ENT_DOWN;
    }
    if (ok) { o.health = a < 0 ? 0 : a; o.health_max = m; o.flags |= CHIRAL_ENT_HEALTH; if (a <= 0 && o.kind >= 33 && o.kind <= 38 && !(o.flags & CHIRAL_ENT_ASLEEP)) o.flags |= CHIRAL_ENT_DEAD; }   // una maquina sin vida esta destruida, y el juego no le pone la marca (visto el 23-dic-2026: «Meca fantasma eliminado» con la vida en 0)
}

static bool Fill(uintptr_t e, int kind, ChEntity& o) {   // false = no es una entidad viva de ese tipo
    uintptr_t vt = 0, fac = 0, s = 0; memset(&o, 0, sizeof(o)); if (!mundo::R(e, vt) || vt < g_lo || vt >= g_hi || !mundo::R(e + 0x320, o.id) || (int)(o.id >> 56) != kind || !mundo::Rd(e + 0xE8, o.pos, 24) || !isfinite(o.pos[0]) || !isfinite(o.pos[1]) || !isfinite(o.pos[2])) return false;
    float m[4]; if (mundo::Rd(e + 0x100, m, 16) && isfinite(m[0]) && isfinite(m[3])) o.yaw = atan2f(m[0], m[3]); o.entity = e; o.kind = (uint8_t)kind; if (mundo::Rd(e + 0x10, o.uuid, 16) && (o.uuid[6] >> 4) == 3) o.flags |= CHIRAL_ENT_SAME_UUID;   // version 3: calculado, no al azar
    char n[24] = {}; if (mundo::R(e + 0x198, fac) && fac && mundo::R(fac + 0x20, s) && s && mundo::Rd(s, n, 23)) { int i = 0; while (n[i] >= 0x20 && n[i] < 0x7F) i++; if (!n[i]) memcpy(o.faction, n, 24); }
    o.team = (uint8_t)(!strcmp(o.faction, "Player") || kind == 0 ? CHIRAL_TEAM_PLAYER : !strncmp(o.faction, "Friendly", 8) ? CHIRAL_TEAM_FRIEND : !strcmp(o.faction, "Wildlife") ? CHIRAL_TEAM_WILDLIFE  : !strcmp(o.faction, "Bandit") || !strcmp(o.faction, "Mech") || !strcmp(o.faction, "BT") || !strcmp(o.faction, "EnemyToAll") ? CHIRAL_TEAM_ENEMY : o.faction[0] ? CHIRAL_TEAM_OTHER : CHIRAL_TEAM_NONE); Health(e, o); return true;
}
// Todas las de esos tipos a menos de radius. -1 = no se puede ahora
static int All(uint64_t lo, uint64_t hi, const double* pos, double radius, std::vector<ChEntity>& out) {
    out.clear(); uintptr_t em = 0, vt = 0; if (!Has() || !mundo::R(g_mgr, em) || !em || !mundo::R(em, vt) || vt != g_mgrVt) return -1; static uintptr_t list[CAP];
    for (int k = 0; k < LISTS; k++) {
        if (!((k < 64 ? lo >> k : hi >> (k - 64)) & 1)) continue; int cap = 0; uintptr_t arr = 0, t = em + 0x20E0 + (uintptr_t)k * 0xE8; if (!mundo::R(t + 0xD8, cap) || cap <= 0 || cap > CAP || !mundo::R(t + 0xE0, arr) || !arr || !mundo::Rd(arr, list, 8 * (size_t)cap)) continue;
        for (int i = 0; i < cap && out.size() < MAXALL; i++) { double p[3]; ChEntity e; if (!list[i] || (radius >= 0 && (!mundo::Rd(list[i] + 0xE8, p, 24) || !(sam::Far(p, pos) <= radius))) || !Fill(list[i], k, e)) continue; out.push_back(e); }
    }
    return 1;
}
static const uint64_t kAlive = 1ull << 1 | 1ull << 5 | 1ull << 6 | 1ull << 25 | 1ull << 29 | 1ull << 30 | 0x7FFull << 33 | 1ull << 44 | 1ull << 49 | 1ull << 50 | 1ull << 53 | 1ull << 54 | 1ull << 56;   // personas, criaturas y maquinas (33 a 43, seguidas)
static_assert(sizeof(ChEntity) == 128, "chiral.h");
static int Near(const double* pos, double radius, uint64_t lo, uint64_t hi, ChEntity* out, uint32_t cap) {
    if (!fotograma::g_tid || GetCurrentThreadId() != fotograma::g_tid || !mundo::Sam()) return -1; if (!lo && !hi) lo = kAlive; static std::vector<ChEntity> v; if (All(lo, hi, pos, radius, v) != 1) return -1;
    static std::vector<std::pair<double, const ChEntity*>> c; c.clear(); uintptr_t me = mundo::Sam(); for (auto& e : v) if (e.entity != me) c.push_back({ sam::Far(e.pos, pos), &e }); std::sort(c.begin(), c.end(), [](auto& a, auto& b) { return a.first != b.first ? a.first < b.first : a.second->id < b.second->id; });
    for (uint32_t i = 0; i < cap && i < c.size(); i++) out[i] = *c[i].second; return (int)c.size();
}
// Por su numero: el tipo dice la lista, y los bits 41 a 55, el hueco.
static bool One(uint64_t id, ChEntity& o) {
    uintptr_t em = 0, vt = 0, arr = 0, e = 0; int cap = 0, k = (int)(id >> 56), i = (int)(id >> 41 & 0x7FFF); if (k >= LISTS || !Has() || !mundo::R(g_mgr, em) || !em || !mundo::R(em, vt) || vt != g_mgrVt) return false; uintptr_t t = em + 0x20E0 + (uintptr_t)k * 0xE8;
    return mundo::R(t + 0xD8, cap) && i < cap && cap <= CAP && mundo::R(t + 0xE0, arr) && arr && mundo::R(arr + 8 * (uintptr_t)i, e) && e && Fill(e, k, o) && o.id == id;
}
static int Info(uint64_t id, ChEntity* out) { if (!fotograma::g_tid || GetCurrentThreadId() != fotograma::g_tid) return -1; ChEntity o; uintptr_t s = mundo::Sam(); if (!s) return -1; if (!(id ? One(id, o) : Fill(s, 0, o))) return 0; *out = o; return 1; }

// Avisos: aparece y desaparece (dos veces por segundo) y salud (diez), hasta 300 m. Solo si alguien los pidio.
struct Seen { ChEntity e; bool now; }; static std::map<uint64_t, Seen> g_seen; static uintptr_t g_sam = 0; static double g_scan = 0, g_poll = 0; static std::vector<std::pair<uint32_t, ChEntity>> g_queue; static ChEntity g_me = {}; static bool g_meOk = false;
static void Drop() { g_seen.clear(); g_queue.clear(); g_meOk = false; g_scan = g_poll = 0; }
static void Changed(uint64_t frame, const ChEntity& was, const ChEntity& is) {
    uint32_t w = 0; uint16_t up = (uint16_t)(is.flags & ~was.flags); bool both = (is.flags & was.flags & CHIRAL_ENT_HEALTH) != 0;
    bool machine = is.kind >= 33 && is.kind <= 38;
    if ((up & CHIRAL_ENT_DEAD) && machine && !((was.flags & CHIRAL_ENT_HEALTH) && was.health > 0)) return;   // una maquina solo muere aqui si se le vio la vida bajar a 0: al despertar o al aparecer rota no es una muerte
    if (up & CHIRAL_ENT_DEAD) w = CHIRAL_DIED; else if ((up & CHIRAL_ENT_DOWN) && !(was.flags & CHIRAL_ENT_ASLEEP)) w = CHIRAL_FELL;   // si acaba de despertar, ya estaba en el suelo
    else if (both && is.health < was.health - 0.01f) w = is.health <= 0 && is.kind == 0 ? CHIRAL_DIED : CHIRAL_HURT; else if (both && is.health > was.health + 0.01f) w = CHIRAL_HEALED;
    if (w == CHIRAL_DIED && is.kind == 0 && ((was.flags & CHIRAL_ENT_DEAD) || (both && was.health <= 0))) return;   // de Sam se nota dos veces: por la vida y por la marca
    if (!w) return; ChEvent e = { sizeof(e), CHIRAL_EV_HEALTH, frame }; e.what = w; e.health_before = was.flags & CHIRAL_ENT_HEALTH ? was.health : -1; e.entity = is; sam::Tell(e);
}
static void Step(const ChFrame* f) {
    if (!Has()) return; uintptr_t s = mundo::Sam(); if (s != g_sam || !s || (mundo::Flags() & CHIRAL_ST_LOADING)) { g_sam = s; Drop(); if (!s || (mundo::Flags() & CHIRAL_ST_LOADING)) { g_sam = 0; return; } }
    bool ent = enlinea::Wanted(CHIRAL_EV_ENTITY), hp = enlinea::Wanted(CHIRAL_EV_HEALTH); if (!ent && !hp) { Drop(); return; } double now = fotograma::Now(), p[3]; if (!mundo::SamPos(p)) return;
    if (now >= g_scan) {
        g_scan = now + 0.5; static std::vector<ChEntity> v; if (All(kAlive, 0, p, 330, v) == 1) {
            for (auto& x : g_seen) x.second.now = false;
            for (auto& e : v) { auto it = g_seen.find(e.id); if (it != g_seen.end()) it->second.now = true; else if (sam::Far(e.pos, p) <= 300) { g_seen[e.id] = { e, true }; if (ent) g_queue.push_back({ CHIRAL_APPEARED, e }); } }
            for (auto it = g_seen.begin(); it != g_seen.end();) if (!it->second.now) { if (ent) { ChEntity g = it->second.e; g.entity = 0; g_queue.push_back({ CHIRAL_GONE, g }); } it = g_seen.erase(it); } else ++it;
        }
    }
    for (int i = 0; i < 32 && !g_queue.empty(); i++) { ChEvent e = { sizeof(e), CHIRAL_EV_ENTITY, f->number }; e.what = g_queue.front().first; e.entity = g_queue.front().second; if (e.what == CHIRAL_APPEARED) { ChEntity o; if (One(e.entity.id, o)) e.entity = o; else e.entity.entity = 0; } g_queue.erase(g_queue.begin()); sam::Tell(e); }
    if (now < g_poll) return; g_poll = now + 0.1; ChEntity o; static std::vector<std::pair<ChEntity, ChEntity>> c; c.clear();
    if (Fill(s, 0, o)) { if (g_meOk && hp) c.push_back({ g_me, o }); g_me = o; g_meOk = true; } for (auto& x : g_seen) if (One(x.first, o)) { if ((x.second.e.flags & CHIRAL_ENT_DEAD) && o.kind >= 33 && o.kind <= 38 && !(o.flags & CHIRAL_ENT_HEALTH)) o.flags |= CHIRAL_ENT_DEAD;   /* un resto que el juego duerme sigue destruido: no muere otra vez al despertar */ if (hp) c.push_back({ x.second.e, o }); x.second.e = o; } for (auto& x : c) Changed(f->number, x.first, x.second);   // se avisa al final: un mod puede cancelar o pedir cosas desde dentro
}
} // namespace entidades
