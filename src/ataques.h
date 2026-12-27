// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// ataques.h: cada disparo, explosion y golpe del juego, de en alguien o no, y si alcanza a un personaje de un mod. SOLO LECTURA: no cambia el ataque ni a quien va.
// Los personajes de los mods no tienen cuerpo para el juego: las balas y los golpes los atraviesan sin que nadie avise. Aqui se mira si pasan por donde estan.
// - Disparos: DSBulletSystem guarda los del momento en una cola (+0xC cuantos, 32 como mucho; +0x10 fichas de 0x120 bytes) y la vacia una vez por actualizacion, en Attack.Flush. Se lee justo antes.
//   Ficha: +0x8 quien dispara y +0x28 el arma (punteros debiles: objeto + 0x20), +0x76 tipo de ataque, +0x78 de donde sale (double), +0x90 velocidad (float), +0x110 su numero.
// - Explosiones y golpes: las tres funciones con las que el juego busca a quien alcanzan, unas instrucciones despues de su comienzo (chiral_ataques.asm): el comienzo lo comprueban otros mods.
//   El juego las llama en cada fotograma mientras dura el golpe: se avisa una vez.
// - Si un golpe alcanza a un personaje de un mod es una estimacion: su cuerpo es un segmento de 0,3 a 1,5 m de alto sobre sus pies, con las distancias que se vieron bien en el juego con Tomorrow.
// - Los ganchos se ponen la primera vez que un mod pide estos avisos, con Sam ya jugando. Desde ellos nunca se llama a un mod.
#pragma once
#include "golpes.h"
#include "actor.h"
#include "rayo.h"
#include "ganchos.h"

extern "C" void ChiralAttackStub0(); extern "C" void ChiralAttackStub1(); extern "C" void ChiralAttackStub2(); extern "C" { void* g_chiralAttackBack[3] = {}; }
struct AttackRegs { float x[6][4]; uintptr_t rcx, rdx, r8, r9, rax, r10, r11; };   // como los guarda chiral_ataques.asm

namespace ataques {
struct Dirs { uintptr_t flush, blast, sphere, capsule; bool sure; }; static Dirs d = {};   // sure: el codigo entre el comienzo de esas funciones y cada punto es el conocido
static bool g_off = false; static volatile LONG g_state = 0, g_want = 0, g_lost = 0, g_fault = 0; static volatile LONG g_n[7] = {};   // g_state: 0 sin poner, 1 puesto, -1 no se pudo. g_n: disparos, explosiones, esferas, capsulas, sin contexto, avisados, a personajes
static bool Has() { return golpes::d.attacker && golpes::d.ctx[1] && entidades::Has() && !g_off && d.flush && d.blast && d.sphere && d.capsule && d.sure && g_state >= 0; }
struct Raw { ChAttack a; uint32_t number; double t; };   // number: el del ataque (contexto +0x128); el mismo mientras dura
enum { QUEUE = 512, PERFRAME = 64, BULLETS = 256 }; static std::vector<Raw> g_new; static SRWLOCK g_lk = SRWLOCK_INIT;

// ---- en los hilos del juego: solo apuntar ----
static bool Good(const double* p) { return isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]) && fabs(p[0]) < 1e6 && fabs(p[1]) < 1e6 && fabs(p[2]) < 1e6; }
static void Add(Raw& r) { r.t = fotograma::Now(); AcquireSRWLockExclusive(&g_lk); bool fits = g_new.size() < QUEUE; if (fits) g_new.push_back(r); ReleaseSRWLockExclusive(&g_lk); if (!fits) InterlockedIncrement(&g_lost); }   // el sitio ya esta pedido: dentro de la cerradura no hay nada que pueda fallar
static void By(ChAttack& a, uintptr_t e, const ChEntity& o) { a.attacker = o.id; a.attacker_kind = o.kind; if (e == mundo::Sam()) a.flags |= CHIRAL_ATTACK_BY_SAM; }
static void Bullets(uintptr_t sys) {
    int n = 0; if (!mundo::R(sys + 0xC, n) || n <= 0) return; if (n > 32) n = 32;
    for (int i = 0; i < n; i++) {
        const uintptr_t p = sys + 0x10 + 0x120 * (uintptr_t)i; Raw r = {}; ChAttack& a = r.a; a.kind = CHIRAL_ATTACK_SHOT; a.part = a.reaction = -1; float v[3]; uint16_t t = 0; if (!mundo::Rd(p + 0x78, a.pos, 24) || !Good(a.pos) || !mundo::Rd(p + 0x90, v, 12)) continue;
        double s = sqrt((double)v[0] * v[0] + (double)v[1] * v[1] + (double)v[2] * v[2]); if (!(s > 0.01 && s < 1e5)) continue; a.speed = (float)s; for (int k = 0; k < 3; k++) a.dir[k] = (float)(v[k] / s); a.flags = CHIRAL_ATTACK_DIR; memcpy(a.end, a.pos, 24); if (mundo::R(p + 0x76, t)) a.type = t; mundo::R(p + 0x110, r.number);
        uintptr_t e = 0, w = 0; ChEntity o; if (golpes::Weak(p + 0x28, w) && golpes::Alive(w, o)) a.weapon = o.id; else w = 0; if (golpes::Weak(p + 8, e) && golpes::Alive(e, o) && golpes::Body(o)) By(a, e, o); else if ((e && golpes::Holder(e, e, o)) || (w && golpes::Holder(w, e, o))) By(a, e, o); InterlockedIncrement(&g_n[0]); Add(r);
    }
}
static void Shape(uint32_t which, uintptr_t c, uintptr_t p, uintptr_t q, float radius) {   // which: 0 explosion, 1 esfera, 2 capsula
    Raw r = {}; ChAttack& a = r.a; uint16_t t = 0; if (!golpes::Is(c, golpes::d.ctx)) { InterlockedIncrement(&g_n[4]); return; } a.kind = which ? CHIRAL_ATTACK_BLOW : CHIRAL_ATTACK_BLAST; a.part = a.reaction = -1; mundo::R(c + 0x128, r.number); if (mundo::R(c + 0x12C, t)) a.type = t;
    if (t == golpes::ATK_AIM || t == golpes::ATK_LIGHT || !(radius >= 0 && radius < 200) || !mundo::Rd(p, a.pos, 24) || !Good(a.pos)) return; if (!q || !mundo::Rd(q, a.end, 24) || !Good(a.end)) memcpy(a.end, a.pos, 24);
    a.radius = radius; golpes::Doer w = golpes::Who(c); a.weapon = w.weapon; if (w.entity) By(a, w.entity, w.who); InterlockedIncrement(&g_n[1 + which]); Add(r);
}
template <class F> static void Safe(F f) { __try { f(); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_want, 0); InterlockedExchange(&g_state, -1); InterlockedExchange(&g_fault, 1); } }
typedef void(__fastcall* FlushFn)(uintptr_t); static FlushFn o_Flush = nullptr;
static void __fastcall h_Flush(uintptr_t sys) { if (g_want) Safe([&] { Bullets(sys); }); o_Flush(sys); }   // antes: despues, el juego ya borro quien y con que

static const char* Install() {
    struct { uintptr_t at; void* to; void** back; } const h[] = { { d.flush, (void*)h_Flush, (void**)&o_Flush }, { d.blast, (void*)ChiralAttackStub0, &g_chiralAttackBack[0] }, { d.sphere, (void*)ChiralAttackStub1, &g_chiralAttackBack[1] }, { d.capsule, (void*)ChiralAttackStub2, &g_chiralAttackBack[2] } };
    for (auto& x : h) if (ganchos::Jump(x.at)) return "another mod already uses that place";
    for (int i = 0; i < 4; i++) if (!puertas::Hook((void*)h[i].at, h[i].to, h[i].back)) { while (i--) MH_DisableHook((void*)h[i].at); return "the game's code could not be hooked"; } return nullptr;   // el gancho quitado no se libera: podria haber alguien dentro
}

// ---- en el hilo del juego ----
struct Known { ChHandle actor; uint32_t number, type; uint64_t by, with; double t; };   // actor 0 = ya avisado; si no, ya alcanzo a ese personaje
static std::vector<Known> g_known; static const double kSame = 0.25;   // el juego repite el golpe en cada fotograma mientras dura
static bool Again(ChHandle h, const Raw& r, double now, bool add = true) { for (auto& k : g_known) if (k.actor == h && k.number == r.number && k.type == r.a.type && k.by == r.a.attacker && k.with == r.a.weapon) { k.t = now; return true; } if (!add) return false; if (g_known.size() >= 1024) return true; g_known.push_back({ h, r.number, r.a.type, r.a.attacker, r.a.weapon, now }); return false; }   // llena, mejor callar que repetir
// Lo mas cerca que estan dos segmentos; at, el punto del primero
static double Near(const double* a, const double* b, const double* c, const double* e, double* at) {
    double u[3], v[3], w[3]; for (int i = 0; i < 3; i++) { u[i] = b[i] - a[i]; v[i] = e[i] - c[i]; w[i] = a[i] - c[i]; } auto dot = [](const double* x, const double* y) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; }; auto cl = [](double x) { return x < 0 ? 0 : x > 1 ? 1 : x; };
    double A = dot(u, u), B = dot(u, v), C = dot(v, v), D = dot(u, w), E = dot(v, w), den = A * C - B * B, s = den > 1e-9 ? cl((B * E - C * D) / den) : 0, t = C > 1e-9 ? cl((B * s + E) / C) : 0; s = A > 1e-9 ? cl((B * t - D) / A) : 0; t = C > 1e-9 ? cl((B * s + E) / C) : 0;
    double z = 0; for (int i = 0; i < 3; i++) { double x = a[i] + s * u[i], y = c[i] + t * v[i]; if (at) at[i] = x; z += (x - y) * (x - y); } return sqrt(z);
}
static bool Wall(const double* a, const double* b) { if (sam::Far(a, b) < 0.05) return false; rayo::Hit h; ChEntity o; if (rayo::Cast(a, b, &h) != 1) return false; uint64_t id = 0; return !(h.owner > 0x10000 && mundo::R(h.owner + 0x320, id) && entidades::One(id, o) && o.entity == h.owner && golpes::Body(o)); }   // una persona en medio no es una pared
struct Mark { ChHandle h; ChMod mod; double lo[3], hi[3]; };
static void Struck(const ChFrame* f, const Mark& m, const ChAttack& a, const double* at) {
    { bool still = false; actor::Feeling([&](const actor::Actor& x) { still |= x.h == m.h; }); if (!still) return; }   // el mod lo quito al recibir otro golpe de este mismo fotograma
    ChEvent e = { sizeof(e), CHIRAL_EV_ACTOR, f->number }; e.what = CHIRAL_STRUCK; e.by = m.mod; e.actor = m.h; e.attack = a; memcpy(e.attack.point, at, 24); e.attack.flags |= CHIRAL_ATTACK_POINT;
    if (!(a.flags & CHIRAL_ATTACK_DIR)) { double x = m.lo[0] - at[0], y = m.lo[1] - at[1], l = sqrt(x * x + y * y); if (l > 0.02) { e.attack.dir[0] = (float)(x / l); e.attack.dir[1] = (float)(y / l); e.attack.flags |= CHIRAL_ATTACK_DIR; } }   // empuja hacia fuera
    InterlockedIncrement(&g_n[6]); static int k = 0; if (k++ < 200) sam::g_say(CHIRAL_LOG_DEBUG, "Attack: %s type %u of %llX reached actor %u.", a.kind == CHIRAL_ATTACK_SHOT ? "shot" : a.kind == CHIRAL_ATTACK_BLAST ? "blast" : "blow", a.type, (unsigned long long)a.attacker, (unsigned)m.h); sam::Tell(e);
}
struct Bullet { ChAttack a; double gone, left; }; static std::vector<Bullet> g_fly;
static void Clear() { InterlockedExchange(&g_want, 0); g_known.clear(); g_fly.clear(); AcquireSRWLockExclusive(&g_lk); g_new.clear(); ReleaseSRWLockExclusive(&g_lk); }
static void Start() {   // la primera vez que hace falta, con Sam ya jugando
    if (g_state || !Has() || !mundo::Sam() || !(mundo::Flags() & CHIRAL_ST_PLAYING)) return; puertas::Turn t(0); if (!t.ok) return; g_new.reserve(QUEUE);
    const char* bad = sam::g_crumb && !sam::g_crumb("attacks") ? "the game closed right after turning them on last time" : Install(); InterlockedExchange(&g_state, bad ? -1 : 1); if (bad) sam::g_say(CHIRAL_LOG_WARN, "Attacks: not available (%s).", bad); else sam::g_say(CHIRAL_LOG_INFO, "Attacks: ready (four places in the game's code, only to look).");
}
static void Step(const ChFrame* f) {
    static std::vector<Mark> who; who.clear(); bool feels = actor::Feeling([&](const actor::Actor& a) { Mark m = { a.h, a.mod }; memcpy(m.lo, a.pos, 24); memcpy(m.hi, a.pos, 24); m.lo[2] += 0.3; m.hi[2] += 1.5; who.push_back(m); }); const bool ev = enlinea::Wanted(CHIRAL_EV_ATTACK);
    static bool told = false; if (g_fault && !told) { told = true; sam::g_say(CHIRAL_LOG_ERROR, "Attacks: reading one failed. They are off until the game restarts."); } if (!ev && !feels) { if (g_want || !g_fly.empty()) Clear(); return; }
    golpes::Reactions(); Start(); if (g_state != 1) return; if (mundo::Flags() & (CHIRAL_ST_LOADING | CHIRAL_ST_ZONE_CHANGE | CHIRAL_ST_FAST_TRAVEL)) { Clear(); return; } InterlockedExchange(&g_want, 1);
    static std::vector<Raw> l; l.clear(); l.reserve(QUEUE); AcquireSRWLockExclusive(&g_lk); l.swap(g_new); ReleaseSRWLockExclusive(&g_lk); const double now = fotograma::Now(); int n = 0; LONG lost = InterlockedExchange(&g_lost, 0);
    static double prev = 0; const double gap = now - prev; prev = now; if (gap > 0.1 || (mundo::Flags() & CHIRAL_ST_PAUSED)) for (auto& k : g_known) k.t += gap;   // una pausa o un tiron a mitad de un golpe no lo hacen nuevo
    for (size_t i = 0; i < g_known.size();) if (now - g_known[i].t > kSame) { g_known[i] = g_known.back(); g_known.pop_back(); } else i++;
    for (auto& r : l) {
        if (now - r.t > 0.5 + gap) continue;   // apuntado justo al empezar una carga: es de la zona de antes
        ChAttack& a = r.a; a.reaction = golpes::Reaction(a.type); const bool shot = a.kind == CHIRAL_ATTACK_SHOT; if (shot && !who.empty()) { if (g_fly.size() < BULLETS) g_fly.push_back({ a, 0, 5 }); else lost++; }
        if (!shot) for (auto& m : who) { double at[3], mid[3] = { m.lo[0], m.lo[1], (m.lo[2] + m.hi[2]) / 2 }; if (Near(a.pos, a.end, m.lo, m.hi, at) >= a.radius + (a.kind == CHIRAL_ATTACK_BLOW ? 0.4 : 0) || Again(m.h, r, now, false)) continue; if (a.kind == CHIRAL_ATTACK_BLAST) { const double up[3] = { at[0], at[1], at[2] + 0.3 }; if (Wall(up, mid)) continue; } if (Again(m.h, r, now)) continue;   // desde un poco mas arriba: una granada estalla en el suelo
            Struck(f, m, a, at); }
        if (!ev || (!shot && Again(0, r, now, n < PERFRAME))) continue; if (++n > PERFRAME) { lost++; continue; } InterlockedIncrement(&g_n[5]);
        static int k = 0; if (k++ < 400) sam::g_say(CHIRAL_LOG_DEBUG, "Attack: %s type %u number %u by %llX (%s%s) with %llX at %.1f %.1f %.1f, radius %.2f, speed %.0f, reaction %d.", shot ? "shot" : a.kind == CHIRAL_ATTACK_BLAST ? "blast" : "blow", a.type, r.number, (unsigned long long)a.attacker, a.attacker ? entidades::kKind[a.attacker_kind < entidades::KINDS ? a.attacker_kind : 4] : "?", a.flags & CHIRAL_ATTACK_BY_SAM ? ", Sam" : "", (unsigned long long)a.weapon, a.pos[0], a.pos[1], a.pos[2], a.radius, a.speed, a.reaction);
        ChEvent e = { sizeof(e), CHIRAL_EV_ATTACK, f->number }; e.attack = a; sam::Tell(e);
    }
    if (who.empty()) g_fly.clear(); const double dt = (mundo::Flags() & CHIRAL_ST_PLAYING) ? (f->delta > 0.1 ? 0.1 : f->delta > 0 ? f->delta : 0) * mundo::Speed() : 0;
    for (size_t i = 0; dt > 0 && i < g_fly.size();) {   // cada bala, el trozo que recorre en este fotograma
        Bullet& b = g_fly[i]; double p[3], q[3], at[3]; const double to = b.gone + b.a.speed * dt; for (int k = 0; k < 3; k++) { p[k] = b.a.pos[k] + b.a.dir[k] * b.gone; q[k] = b.a.pos[k] + b.a.dir[k] * to; } b.gone = to; b.left -= dt; bool end = to > 200 || b.left <= 0;
        for (auto& m : who) if (Near(p, q, m.lo, m.hi, at) < 0.5) { double from[3]; for (int k = 0; k < 3; k++) from[k] = b.a.pos[k] + b.a.dir[k] * 0.3; ChAttack a = b.a; end = true; if (!Wall(from, at)) Struck(f, m, a, at); break; }
        if (end) { g_fly[i] = g_fly.back(); g_fly.pop_back(); } else i++;
    }
    if (lost) { static int k = 0; if (k++ < 20) sam::g_say(CHIRAL_LOG_WARN, "Attacks: %ld in one frame did not fit.", lost); }
}
} // namespace ataques
extern "C" void ChiralAttack(uint32_t which, const AttackRegs* r) { if (ataques::g_want) ataques::Safe([&] { ataques::Shape(which, r->rcx, r->rdx, which == 2 ? r->r8 : 0, r->x[which == 2 ? 3 : 2][0]); }); }
