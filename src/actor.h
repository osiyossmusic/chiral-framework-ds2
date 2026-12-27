// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// actor.h: un personaje del juego sin IA, sin bando y sin colision, para los mods: crearlo, moverlo, animarlo, ocultarlo y quitarlo.
// Sin ganchos. Todo corre en el hilo del juego, dentro del fotograma de Chiral, y sale de lo ya probado en el juego con un mod.
// - Nunca queda en una partida: se quita en cuanto hay cinematica, carga, nave, desmayo..., y no se admite si lleva el componente que guarda posiciones.
// - Si una llamada al juego falla, no se vuelve a llamar a NADA de aqui hasta reiniciar: el juego pudo quedarse con una cerradura cogida (un segundo intento lo congelaria).
#pragma once
#include <objbase.h>
#include <vector>
#include "mundo.h"
#include "fotograma.h"
#include "sam.h"
#include "rayo.h"
#pragma comment(lib, "ole32.lib")

namespace actor {
typedef void* (__fastcall* SpawnFn)(void**, const void*, uintptr_t, const void*, const void*); typedef uintptr_t(__fastcall* FinFn)(void*, void*); typedef void(__fastcall* EntFn)(uintptr_t); typedef void(__fastcall* TfFn)(uintptr_t, const void*);
typedef uintptr_t(__fastcall* AddFn)(uintptr_t, uintptr_t); typedef uintptr_t(__fastcall* GetFn)(uintptr_t, uintptr_t); typedef void(__fastcall* ShowFn)(uintptr_t, bool); typedef void(__fastcall* AsgFn)(uintptr_t, uintptr_t*, uintptr_t, const void*); typedef void(__fastcall* PriFn)(uintptr_t, uintptr_t*, uint8_t);
// Direcciones absolutas, de las firmas. Las seis ultimas son opcionales: sin ellas el actor sale quieto o no se puede ocultar.
struct Dirs { uintptr_t spawn, fin, remove, copy, getComp, saved, mgr, mgrVt, graphVt, assign, prio, noName, entVt, coverVt, setupVt, addComp, always, animStep, animVt, animResVt, show, clipVt; };
static Dirs d = {}; static uintptr_t g_lo = 0, g_hi = 0;   // la imagen del juego
static volatile LONG g_bad = 0; static bool g_off = false, g_dev = false;   // g_dev: DevMode, lo unico que deja pedir un modelo sin probar
static bool Has() { return d.spawn && d.fin && d.remove && d.copy && d.getComp && d.saved && d.mgr && d.mgrVt && d.graphVt && d.assign && d.prio && d.noName && d.entVt && d.coverVt && d.setupVt && g_lo && g_hi && !g_bad && !g_off; }
static bool HasAnim() { return d.addComp && d.always && d.animStep && d.animVt && d.animResVt; }

// Un recurso con nombre propio (raiz): su UUID tal como esta en memoria. ref es del juego una vez pedido y no se suelta nunca, como hace Tomorrow.
struct Root { uint8_t id[16]; uintptr_t ref; };
struct Model { const char* name; bool tested; uint32_t scene, group; uint8_t setup[16]; Root body; uint32_t animGroup; uint8_t animRes[16]; Root anim; const char* crumb; bool off, tried; };
static Model g_models[] = {
    // 470:13, vestida y descalza. Probada en el juego, con las animaciones de su holograma (28940:19: reposo de 26,9 s y cuatro gestos)
    { "tomorrow", true, 469, 470, {0x9D,0x65,0xE1,0xC4,0x6B,0x56,0x4F,0x80,0xA3,0xA8,0xE3,0x41,0xA9,0xD4,0x67,0xCC}, { {0x4B,0xB5,0x70,0x39,0xC3,0xBC,0x4F,0x33,0xA5,0x03,0x66,0x02,0xBC,0xF9,0xF1,0x92}, 0 },
      28940, {0xE7,0x87,0x72,0x4E,0x92,0x8A,0x4E,0xA9,0xAA,0x11,0x9C,0x93,0x85,0xE0,0x21,0x03}, { {0x7C,0x09,0xF2,0x74,0x65,0xA4,0x45,0xA2,0x82,0x53,0xBA,0x79,0x61,0x90,0xC5,0xAB}, 0 }, "actor_tomorrow", false, false },
    // 10852:0, chaqueta, capucha y pantalon corto. Creada y quitada en el juego. Su escena (9180) lleva AutoStart, pero cargarla no la reproduce: nunca se crea su EntityPlaceHolder
    { "tomorrow_hooded", true, 9180, 10852, {0x15,0x73,0xFD,0xDB,0x56,0x54,0x4A,0xC0,0x81,0xE6,0xF0,0x21,0xDD,0x8B,0x58,0xF6}, { {0xAA,0xD3,0x3D,0x80,0xAB,0x2D,0x49,0x7C,0xA0,0x1B,0x74,0x1E,0xFA,0x8D,0x59,0xF7}, 0 },
      28940, {0xE7,0x87,0x72,0x4E,0x92,0x8A,0x4E,0xA9,0xAA,0x11,0x9C,0x93,0x85,0xE0,0x21,0x03}, { {0x7C,0x09,0xF2,0x74,0x65,0xA4,0x45,0xA2,0x82,0x53,0xBA,0x79,0x61,0x90,0xC5,0xAB}, 0 }, "actor_tomorrow_hooded", false, false },
    // 10832:0, camiseta y mono atado a la cintura. SIN PROBAR: su ficha es igual a la de arriba (mismas clases y ajustes). Animacion: la de un holograma con su mismo esqueleto (14237:119, una sola, 11,1 s)
    { "fragile", false, 6162, 10832, {0x71,0x9E,0x1D,0x32,0xFC,0x7E,0x45,0x68,0xBF,0xDB,0x01,0xF0,0x65,0x88,0xCD,0x21}, { {0x3C,0x59,0x55,0x70,0x5A,0x92,0x42,0xE5,0xBB,0x40,0x41,0xDF,0x49,0x03,0x6D,0xCB}, 0 },
      14237, {0x88,0xBB,0x9A,0x27,0x3F,0x0D,0x4A,0x86,0x89,0x0C,0xE8,0x16,0xC4,0xE1,0x77,0x5F}, { {0x54,0x3E,0x3A,0x73,0xF4,0xB8,0x46,0xAD,0x96,0x51,0xA0,0xA0,0x88,0x10,0xA4,0xB7}, 0 }, "actor_fragile", false, false },
    // SIN PROBAR los dos: el mismo esqueleto (73921:0) y las mismas clases de componente que la 470:13. 6745:574, un porteador con abrigo largo; 1468:6, un soldado con mascara de gas
    { "porter", false, 6745, 6745, {0xD9,0xE7,0xF9,0x44,0x7C,0x9E,0x4C,0x96,0x96,0x33,0xBB,0x7E,0x98,0xB2,0x9C,0xBF}, { {0xD7,0xD8,0x21,0xBF,0xFA,0x27,0x4F,0x74,0x86,0x8E,0xB7,0x50,0x59,0xE6,0x67,0x5E}, 0 },
      28940, {0xE7,0x87,0x72,0x4E,0x92,0x8A,0x4E,0xA9,0xAA,0x11,0x9C,0x93,0x85,0xE0,0x21,0x03}, { {0x7C,0x09,0xF2,0x74,0x65,0xA4,0x45,0xA2,0x82,0x53,0xBA,0x79,0x61,0x90,0xC5,0xAB}, 0 }, "actor_porter", false, false },
    { "soldier", false, 1468, 1468, {0x9A,0x87,0x10,0x6F,0x7C,0x6E,0x46,0x49,0x90,0x2B,0x46,0x46,0xC9,0x6F,0x02,0x59}, { {0x06,0xAD,0x5F,0x23,0xBC,0xE1,0x47,0x8C,0xAF,0xD5,0x1D,0xD8,0x99,0xD6,0xC0,0x5F}, 0 },
      28940, {0xE7,0x87,0x72,0x4E,0x92,0x8A,0x4E,0xA9,0xAA,0x11,0x9C,0x93,0x85,0xE0,0x21,0x03}, { {0x7C,0x09,0xF2,0x74,0x65,0xA4,0x45,0xA2,0x82,0x53,0xBA,0x79,0x61,0x90,0xC5,0xAB}, 0 }, "actor_soldier", false, false },
};
struct WalkSt { int st, gait, cur; uint32_t flags; int side; double asked[3], goal[3], to[3], yaw, max, v, stuck, fz, lift, still, mark[2], lag; float t, foot, shown; bool hasYaw, ease, tell, hasFz, aside, cornered; uint32_t told; };   // andar.h
struct Actor { ChHandle h; ChMod mod; Model* m; int st, why; double pos[3], yaw, t; uintptr_t e, sam, comp; uint8_t id[16]; bool byId, visible, moved, walks; int anims, once; double ready; volatile LONG kill; WalkSt w; bool feels; };   // anims: las suyas; con walks, las dos de andar van detras
static SRWLOCK g_lock = SRWLOCK_INIT; static std::vector<Actor*> g_all;   // la lista solo la cambia el hilo del juego; Cancel y CancelMod, desde cualquiera, solo marcan
enum { MAXMINE = 4, MAXKEPT = 64 }; static int g_max = 8;   // g_max: MaxActors en Chiral.ini
static const uint64_t kUnsafe = CHIRAL_ST_ORDER_SUMMARY | CHIRAL_ST_CUTSCENE | CHIRAL_ST_LOADING | CHIRAL_ST_FAST_TRAVEL | CHIRAL_ST_ZONE_CHANGE | CHIRAL_ST_SHIP | CHIRAL_ST_SHIP_ENTRANCE | CHIRAL_ST_HEARTMAN_ROOM |
    CHIRAL_ST_FAINTED | CHIRAL_ST_DEAD | CHIRAL_ST_GAME_OVER | CHIRAL_ST_CREDITS | CHIRAL_ST_MEMORY | CHIRAL_ST_HIGGS_DUEL;   // los de TomUnsafe, probados

static void Off(const char* what) { InterlockedExchange(&g_bad, 1); sam::g_say(CHIRAL_LOG_ERROR, "Actors: the game failed while %s. They are off until the game restarts.", what); }
static bool Vt(uintptr_t p, uintptr_t want) { uintptr_t v = 0; return p && !(p & 7) && mundo::R(p, v) && v == want; }
static bool InGame(uintptr_t p) { return p >= g_lo && p < g_hi; }
static bool MyThread() { return fotograma::g_tid && GetCurrentThreadId() == fotograma::g_tid; }

// ---- cargar ----
static bool Known(uintptr_t mgr, const uint8_t* id) {   // que esa raiz exista en la lista del juego, sin fiarse de su numero (cambia con cada version)
    uintptr_t sys = 0, g = 0, data = 0; int n = 0; if (!mundo::R(mgr + 0x578, sys) || !sys || !mundo::R(sys + 0xC8, g) || !Vt(g, d.graphVt) || !mundo::R(g + 0xF0, n) || n < 1000 || n > 500000 || !mundo::R(g + 0xF8, data) || !data) return false;
    static uint8_t b[16 * 1024]; for (int i = 0; i < n; i += 1024) { int k = n - i < 1024 ? n - i : 1024; if (!mundo::Rd(data + 16ull * i, b, 16ull * k)) return false; for (int j = 0; j < k; j++) if (!memcmp(b + 16 * j, id, 16)) return true; } return false;
}
static bool Request(Root& r) {
    if (r.ref) return true; uintptr_t m = 0, vt = 0, a = 0, p = 0; if (!mundo::R(d.mgr, m) || !Vt(m, d.mgrVt) || !mundo::R(m, vt) || !mundo::R(vt + 0x10, a) || a != d.assign || !mundo::R(vt + 0x40, p) || p != d.prio || !Known(m, r.id)) return false;
    bool ok = false; uint8_t id[16]; memcpy(id, r.id, 16); __try { ((AsgFn)a)(m, &r.ref, d.noName, id); if (r.ref) ((PriFn)p)(m, &r.ref, 7); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} if (!ok) Off("asking for a model"); return ok && r.ref;
}
static uintptr_t Loaded(const Root& r) { uintptr_t e = 0, f = 0, o = 0; return r.ref && mundo::R(r.ref, e) && e && mundo::R(r.ref + 8, f) && (int8_t)(f >> 52) < 0 && mundo::R(e + 0x20, o) ? o : 0; }

// ---- buscar un objeto dentro de lo cargado: de la clase, el grupo y el UUID pedidos. Recorre punteros y listas { cuantos, capacidad, datos } ----
static bool Is(uintptr_t o, uint32_t group, uintptr_t vt, const uint8_t* id) { uint32_t g = 0; uint8_t u[16]; return Vt(o, vt) && mundo::R(o + 0xC, g) && g == group && mundo::Rd(o + 0x10, u, 16) && !memcmp(u, id, 16); }
static uintptr_t Find(uintptr_t root, uint32_t in, uint32_t want, uintptr_t vt, const uint8_t* id) {
    static std::vector<uintptr_t> q; q.clear();
    auto push = [&](uintptr_t p) { uintptr_t v = 0; uint32_t g = 0; if (p < 0x10000 || (p & 7) || InGame(p) || q.size() >= 2048 || !mundo::R(p, v) || !InGame(v) || !mundo::R(p + 0xC, g) || (g != in && g != want)) return; for (auto o : q) if (o == p) return; q.push_back(p); };
    push(root); for (size_t i = 0; i < q.size(); i++) {
        uintptr_t o = q[i]; uint32_t g = 0; if (Is(o, want, vt, id)) return o; if (!mundo::R(o + 0xC, g) || g != in) continue; uint64_t w[96] = {}; for (int b = 0; b < 12; b++) if (!mundo::Rd(o + 64 * b, w + 8 * b, 64)) break;
        for (int k = 2; k < 96; k++) { push((uintptr_t)w[k]); uint32_t n = (uint32_t)w[k - 1], cap = (uint32_t)(w[k - 1] >> 32); uintptr_t l = (uintptr_t)w[k]; if (!n || n > 1024 || cap < n || cap > 4096 || l < 0x10000 || (l & 7) || InGame(l)) continue; uint32_t lim = n * 8 < 1024 ? n * 8 : 1024; for (uint32_t j = 0; j < lim; j++) { uint64_t x; if (!mundo::R(l + 8ull * j, x)) break; push((uintptr_t)x); } }
    }
    return 0;
}

// ---- la entidad ----
static bool Going(uintptr_t e) { uint64_t f = 0; return !mundo::R(e + 0x98, f) || (f >> 29 & 1) || (f >> 31 & 1); }   // el juego ya la esta retirando (0x176A40 y 0x176F30)
static bool Same(const Actor& a) { uint8_t u[16]; return a.e && Vt(a.e, d.entVt) && !Going(a.e) && (!a.byId || (mundo::Rd(a.e + 0x10, u, 16) && !memcmp(u, a.id, 16))); }
static bool Valid(const Actor& a) { return a.sam == mundo::Sam() && Same(a); }
static void Tf(uint8_t* tf, const double* pos, double yaw) { float s = (float)sin(yaw), c = (float)cos(yaw), m[9] = { s, -c, 0, c, s, 0, 0, 0, 1 }; memcpy(tf, pos, 24); memcpy(tf + 24, m, sizeof(m)); }   // columnas: derecha, frente, arriba
static int Covers(uintptr_t e, uintptr_t* out) {   // la cara y el pelo son entidades hijas: van aparte
    int k = 0; uintptr_t c = 0; mundo::R(e + 0x88, c); for (int i = 0; c && i < 16; i++) { uintptr_t up = 0, nx = 0; if (!mundo::R(c + 0x80, up) || up != e) break; if (Vt(c, d.coverVt)) out[k++] = c; if (!mundo::R(c + 0x90, nx)) break; c = nx; } return k;
}
static bool Put(Actor& a) {
    alignas(16) uint8_t tf[0x40]; if (!mundo::Rd(a.e + 0xE8, tf, sizeof(tf))) return false; const double at[3] = { a.pos[0], a.pos[1], a.pos[2] + a.w.lift }; Tf(tf, at, a.yaw); uintptr_t c[16]; int n = Covers(a.e, c); bool ok = false;
    __try { ((TfFn)d.copy)(a.e, tf); for (int i = 0; i < n; i++) ((TfFn)d.copy)(c[i], tf); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} if (!ok) Off("moving an actor"); return ok;
}
static const char* Who(ChMod m) { static char n[64]; strcpy_s(n, "?"); if (fotograma::g_name) fotograma::g_name(m, n, sizeof(n)); return n; }
static void End(Actor& a, int why, const char* text) {   // la quita si sigue ahi. Tras un fallo (g_bad) no se toca
    if (a.st == CHIRAL_ACTOR_REMOVED) return; bool there = a.st >= CHIRAL_ACTOR_PLACING && !g_bad && (Valid(a) || (mundo::Sam() && a.byId && Same(a))), ok = true;   // tambien si solo cambio Sam: si no, el cuerpo se quedaria hasta la siguiente carga
    if (there) { ok = false; __try { ((EntFn)d.remove)(a.e); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
    a.e = a.comp = 0; a.st = CHIRAL_ACTOR_REMOVED; a.why = why; if (!ok) Off("removing an actor"); static int k = 0; if (k++ < 200) sam::g_say(CHIRAL_LOG_INFO, "Actor %s of %s removed: %s.", a.m->name, Who(a.mod), text); a.w.st = CHIRAL_WALK_STILL; a.w.told = 0; if (!a.kill) a.w.told = CHIRAL_REMOVED;   // el aviso, al acabar con ella
}
static bool Create(Actor& a) {
    uintptr_t setup = Find(Loaded(a.m->body), a.m->scene, a.m->group, d.setupVt, a.m->setup), s = mundo::Sam(); alignas(16) uint8_t tf[0x40]; GUID id; if (!setup || !s) { End(a, CHIRAL_ACTOR_ERR_FAILED, "its model is not where it should be"); return false; }
    if (!mundo::Rd(s + 0xE8, tf, sizeof(tf)) || CoCreateGuid(&id) != S_OK) { End(a, CHIRAL_ACTOR_ERR_FAILED, "Sam could not be read"); return false; }
    if (!a.m->tried) { a.m->tried = true; if (!sam::g_crumb(a.m->crumb)) { a.m->off = true; End(a, CHIRAL_ACTOR_ERR_FAILED, "the game closed right after it was created last time"); return false; } }
    static int kc = 0; if (kc++ < 200) sam::g_say(CHIRAL_LOG_INFO, "Actor %s of %s: creating it. The first time, the game can stop for some seconds.", a.m->name, Who(a.mod));
    const double low[3] = { a.pos[0], a.pos[1], a.pos[2] - 4 }; Tf(tf, low, a.yaw);   // nace con los brazos abiertos: bajo el suelo hasta que la animacion la mueva (visto el 23-dic-2026: se la veia asi 0,4 s)
    alignas(16) uint8_t none[0x10] = {}; void* info = nullptr; uintptr_t e = 0; bool ok = false; __try { ((SpawnFn)d.spawn)(&info, tf, setup, none, &id); if (info) e = ((FinFn)d.fin)(info, nullptr); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!ok) { Off("creating an actor"); End(a, CHIRAL_ACTOR_ERR_FAILED, "it could not be created"); return false; } if (!Vt(e, d.entVt)) {   // de otra clase no se usa, pero tampoco se deja en el mundo
        uintptr_t v = 0; ok = true; if (e && !(e & 7) && mundo::R(e, v) && InGame(v)) { a.m->off = true; ok = false; __try { ((EntFn)d.remove)(e); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} } if (!ok) Off("removing an actor"); End(a, CHIRAL_ACTOR_ERR_FAILED, "the game did not create what was expected"); return false; }
    a.e = e; a.sam = s; a.st = CHIRAL_ACTOR_PLACING; a.t = 0; a.once = -1; memcpy(a.id, &id, 16); uint8_t u[16], zero[16] = {}; bool asked = false; a.byId = mundo::Rd(e + 0x10, u, 16) && memcmp(u, zero, 16); if (a.byId) { asked = !memcmp(u, a.id, 16); memcpy(a.id, u, 16); }   // se la reconoce por el UUID que lleve
    uintptr_t c = 1; ok = false; __try { c = ((GetFn)d.getComp)(e + 0xA0, d.saved); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} if (!ok) { Off("checking an actor"); End(a, CHIRAL_ACTOR_ERR_FAILED, "it could not be checked"); return false; }
    if (c) { a.m->off = true; End(a, CHIRAL_ACTOR_ERR_FAILED, "the game would write it in the save"); return false; }
    static int k = 0; if (k++ < 200) sam::g_say(CHIRAL_LOG_INFO, "Actor %s of %s created at %.1f %.1f %.1f%s.", a.m->name, Who(a.mod), a.pos[0], a.pos[1], a.pos[2], asked ? "" : " (its id is not the one asked for)"); return true;
}
static bool Ask(Actor& a, int i, bool loop) { bool ok = false; __try { *(volatile uint8_t*)(a.comp + 0x244) = loop; *(volatile int*)(a.comp + 0x240) = i; ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} return ok; }   // el juego lo recoge en su siguiente paso
#include "andar.h"
static void Animate(Actor& a) {   // solo con la entidad ya en el mundo (bandera 27). Si algo no cuadra, se queda quieta
    uintptr_t root = HasAnim() ? Loaded(a.m->anim) : 0, res = root ? Find(root, a.m->animGroup, a.m->animGroup, d.animResVt, a.m->animRes) : 0, r = 0; uint8_t cu = 0xFF; int n = 0; if (!res || !mundo::R(a.e + 0x30A, cu) || cu > 3) { sam::g_say(CHIRAL_LOG_WARN, "Actor %s: no animations; it stands still.", a.m->name); return; }
    int own = 0; uintptr_t ext = Extend(res, own); bool walks = ext != res; res = ext;
    uintptr_t c = 0; bool ok = false; __try { c = ((AddFn)d.addComp)(a.e, res); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} if (!ok) return Off("adding the animations of an actor");
    if (!Vt(c, d.animVt) || !mundo::R(c + 0x30, r) || !r || !mundo::R(r + 0x28, n) || n < 1 || n > 4096 || (walks && n != own + 2)) { sam::g_say(CHIRAL_LOG_WARN, "Actor %s: its animations are not as expected; it stands still.", a.m->name); return; }
    __try { *(volatile uint8_t*)(a.e + 0x30A) = 1; *(volatile uint8_t*)(c + 0x22C) |= 8; a.comp = c; a.anims = walks ? own : n; a.walks = walks; } __except (EXCEPTION_EXECUTE_HANDLER) {}   // 0x30A: que el juego le avance el tiempo (sin esto, congelada). 0x22C bit 3: el avance lo pone el mod
}
static void Tend(Actor& a) {   // los gestos al azar del holograma: los pide el mod
    uintptr_t l = 0; if (!Vt(a.comp, d.animVt) || !mundo::R(a.comp + 0x238, l) || l < 0x10000) return; __try { *(volatile float*)(l + 8) = 0; *(volatile int*)(l + 0xC) = 0; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (a.once < 0) return; int rq = 0, cur = -1; uintptr_t an = 0, res = 0; float t = 0, len = 0;   // un gesto sin bucle: medio segundo antes de acabar, al reposo. Si no, se queda en el ultimo fotograma
    if (mundo::R(a.comp + 0x240, rq) && rq == -1 && mundo::R(a.comp + 0x21C, cur) && cur == a.once && mundo::R(a.comp + 0x50, an) && an && mundo::R(an + 0xC, t) && mundo::R(an, res) && res && mundo::R(res + 0x3C, len) && len > 0 && len < 600 && t > (len > 1 ? len - 0.5f : len * 0.5f)) { a.once = -1; Ask(a, 0, true); }
}

// ---- cada fotograma, en el hilo del juego y antes que los mods ----
static void Step(const ChFrame* fr) {
    static double last = 0; double now = fotograma::Now(), dt = now - last; last = now; if (dt < 0 || dt > 0.1) dt = 0.1;   // la primera vez el juego se para unos segundos preparando materiales: no cuenta
    std::vector<Actor*> l; AcquireSRWLockShared(&g_lock); l = g_all; ReleaseSRWLockShared(&g_lock); if (l.empty()) return; uint64_t fl = sam::g_flags(); bool made = false, bad = !mundo::Sam() || (fl & kUnsafe) || mundo::NoActor(); const bool play = (mundo::Flags() & CHIRAL_ST_PLAYING) != 0; g_frame = fr ? fr->number : 0;   // con la mochila o un terminal abiertos fl puede ser 0: sigue ahi
    for (Actor* p : l) {
        Actor& a = *p; if (!mundo::Sam() && a.st >= CHIRAL_ACTOR_PLACING && !g_bad && a.byId && Same(a)) continue;   // sin Sam no se llama al juego, pero tampoco se olvida: se quita en cuanto vuelva, si sigue ahi
        if (a.kill) End(a, CHIRAL_ACTOR_ERR_GONE, "its mod asked"); if (a.st == CHIRAL_ACTOR_REMOVED) continue; if (g_bad) { End(a, CHIRAL_ACTOR_ERR_FAILED, "actors are off"); continue; }
        if (bad) { End(a, CHIRAL_ACTOR_ERR_STATE, "Sam is not free in the world"); continue; } if (a.st >= CHIRAL_ACTOR_PLACING && !Valid(a)) { End(a, CHIRAL_ACTOR_ERR_GONE, "the game took it away"); continue; } if (fl & CHIRAL_ST_PLAYING) a.t += dt;
        if (a.st == CHIRAL_ACTOR_LOADING) { if (!Loaded(a.m->body) || (a.m->anim.ref && !Loaded(a.m->anim)) || (a.t < 8 && GaitsWait())) { if (a.t > 60) End(a, CHIRAL_ACTOR_ERR_FAILED, "its model did not load in 60 seconds"); continue; } if (made || !(fl & CHIRAL_ST_PLAYING)) continue; made = true; Create(a); continue; }
        if (a.st == CHIRAL_ACTOR_PLACING) { uint64_t f = 0; if (a.comp) Tend(a); if (a.t < 0.3) continue; if (!mundo::R(a.e + 0x98, f) || !(f >> 27 & 1)) { if (a.t > 5) End(a, CHIRAL_ACTOR_ERR_FAILED, "the game did not put it in the world"); continue; } if (!a.moved) { a.moved = true; Animate(a); if (a.comp) Tend(a); a.t = 0; continue; } if (g_bad) continue; if (Put(a)) { a.st = CHIRAL_ACTOR_READY; a.ready = now; a.w.told = CHIRAL_READY; } }
        if (a.st == CHIRAL_ACTOR_READY && a.ready && now - a.ready > 5) { a.ready = 0; if (sam::g_safe) { sam::g_safe(a.m->crumb); if (a.walks) sam::g_safe("actor_walk"); } }   // cinco segundos bien: si el juego se cierra ahora, no fue por ella
        if (a.comp) Tend(a); if (a.st == CHIRAL_ACTOR_READY) Walk(a, dt, play);
    }
    if (g_walkT > 0 && now - g_walkT > 5) { g_walkT = -1; if (sam::g_safe) sam::g_safe("actor_walk"); }
    for (Actor* p : l) if (uint32_t w = p->w.told) { p->w.told = 0; if (!p->kill) Told(*p, w, p->why); }   // al final: el mod puede pedir otra cosa, o quitarla, desde dentro
    AcquireSRWLockExclusive(&g_lock); for (size_t i = 0; i < g_all.size();) if (g_all[i]->kill && g_all[i]->st == CHIRAL_ACTOR_REMOVED) { delete g_all[i]; g_all.erase(g_all.begin() + i); } else i++; ReleaseSRWLockExclusive(&g_lock);
}

// ---- lo que piden los mods ----
static Actor* Of(ChMod mod, ChHandle h) { Actor* r = nullptr; AcquireSRWLockShared(&g_lock); for (auto* a : g_all) if (a->h == h && a->mod == mod && !a->kill) r = a; ReleaseSRWLockShared(&g_lock); return r; }   // en el hilo del juego no se borra mientras se usa
static bool Good(const double* p) { return p && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]) && fabs(p[0]) < 1e6 && fabs(p[1]) < 1e6 && fabs(p[2]) < 1e6; }
static ChHandle New(ChMod mod, const ChActor* s, int* error) {
    auto no = [&](int e) { if (error) *error = e; return (ChHandle)0; }; if (error) *error = CHIRAL_ACTOR_OK; if (!Has()) return no(CHIRAL_ACTOR_ERR_OFF); if (!MyThread()) return no(CHIRAL_ACTOR_ERR_THREAD);
    if (!s || s->size < sizeof(ChActor) || !s->model || (s->flags & ~(uint32_t)(CHIRAL_ACTOR_ALLOW_UNTESTED | CHIRAL_ACTOR_FEELS_ATTACKS)) || !Good(s->pos) || !isfinite(s->yaw)) return no(CHIRAL_ACTOR_ERR_ARG); Model* m = nullptr; for (auto& x : g_models) if (!_stricmp(x.name, s->model)) m = &x; if (!m) return no(CHIRAL_ACTOR_ERR_MODEL);
    if (!m->tested && !(g_dev && (s->flags & CHIRAL_ACTOR_ALLOW_UNTESTED))) return no(CHIRAL_ACTOR_ERR_NOT_TESTED); if (m->off) return no(CHIRAL_ACTOR_ERR_OFF); double p[3]; uint64_t fl = sam::g_flags(); if ((!(fl & CHIRAL_ST_PLAYING) && !((fl & CHIRAL_ST_MODAL) && (mundo::Flags() & CHIRAL_ST_PLAYING))) || (fl & kUnsafe) || !mundo::SamPos(p)) return no(CHIRAL_ACTOR_ERR_STATE); if (sam::Far(p, s->pos) > 60) return no(CHIRAL_ACTOR_ERR_FAR);
    int live = 0, mine = 0, kept = 0; AcquireSRWLockShared(&g_lock); for (auto* a : g_all) { bool on = a->st != CHIRAL_ACTOR_REMOVED && !a->kill; live += on; mine += on && a->mod == mod; kept += a->mod == mod; } ReleaseSRWLockShared(&g_lock); if (live >= g_max || mine >= MAXMINE || kept >= MAXKEPT) return no(CHIRAL_ACTOR_ERR_LIMIT);
    if (!Request(m->body)) { m->off = true; return no(CHIRAL_ACTOR_ERR_FAILED); } if (HasAnim()) Request(m->anim); AskGaits(); if (g_bad) return no(CHIRAL_ACTOR_ERR_FAILED);
    Actor* a = new Actor{}; a->mod = mod; a->m = m; a->st = CHIRAL_ACTOR_LOADING; a->visible = true; a->feels = (s->flags & CHIRAL_ACTOR_FEELS_ATTACKS) != 0; a->w.gait = a->w.cur = -1; a->w.foot = -1; memcpy(a->pos, s->pos, 24); a->yaw = s->yaw; AcquireSRWLockExclusive(&fotograma::g_lock); a->h = fotograma::g_next++; ReleaseSRWLockExclusive(&fotograma::g_lock); ChHandle h = a->h; AcquireSRWLockExclusive(&g_lock); g_all.push_back(a); ReleaseSRWLockExclusive(&g_lock); return h;
}
static int State(ChMod mod, ChHandle h, ChActorState* o) {
    if (!o || o->size < sizeof(ChActorState) || !MyThread()) return 0; Actor* a = Of(mod, h); if (!a) return 0; uint32_t z = o->size; memset(o, 0, sizeof(*o)); o->size = z; o->state = a->st; o->reason = a->why; o->animation = -1; o->animations = a->anims; o->visible = a->visible; memcpy(o->pos, a->pos, 24); o->yaw = a->yaw;
    if (a->st >= CHIRAL_ACTOR_PLACING && a->st < CHIRAL_ACTOR_REMOVED && Valid(*a)) { o->entity = a->e; if (Vt(a->comp, d.animVt)) mundo::R(a->comp + 0x21C, o->animation); if (o->animation >= a->anims) o->animation = -1; o->walk = a->w.st; o->speed = a->w.shown; } return 1;
}
template <class F> static bool Feeling(F f) { bool r = false; AcquireSRWLockShared(&g_lock); for (auto* a : g_all) if (a->feels && !a->kill) { r = true; if (a->st == CHIRAL_ACTOR_READY && a->visible) f(*a); } ReleaseSRWLockShared(&g_lock); return r; }   // los que quieren saber si les dan
static bool Head(ChMod mod, ChHandle h, double* p) { Actor* a = Of(mod, h); if (!a || a->st != CHIRAL_ACTOR_READY || !a->visible) return false; memcpy(p, a->pos, 24); return true; }   // para los textos
static int Ready(ChMod mod, ChHandle h, Actor*& a) { if (!MyThread()) return CHIRAL_ACTOR_ERR_THREAD; a = Of(mod, h); if (!a) return CHIRAL_ACTOR_ERR_ARG; if (g_bad) return CHIRAL_ACTOR_ERR_FAILED; if (a->st == CHIRAL_ACTOR_REMOVED) return CHIRAL_ACTOR_ERR_GONE; if (a->st != CHIRAL_ACTOR_READY) return CHIRAL_ACTOR_ERR_NOT_READY; return Valid(*a) ? CHIRAL_ACTOR_OK : CHIRAL_ACTOR_ERR_GONE; }
static int Place(ChMod mod, ChHandle h, const double* pos, const double* yaw) {
    Actor* a = nullptr; int r = Ready(mod, h, a); if (r != CHIRAL_ACTOR_OK) return r; if (!Good(pos) || (yaw && !isfinite(*yaw))) return CHIRAL_ACTOR_ERR_ARG; double p[3]; if (!mundo::SamPos(p)) return CHIRAL_ACTOR_ERR_STATE; if (sam::Far(p, pos) > 60) return CHIRAL_ACTOR_ERR_FAR; StopWalk(*a); memcpy(a->pos, pos, 24); if (yaw) a->yaw = *yaw; return Put(*a) ? CHIRAL_ACTOR_OK : CHIRAL_ACTOR_ERR_FAILED;
}
static int Play(ChMod mod, ChHandle h, int i, int loop) {
    Actor* a = nullptr; int r = Ready(mod, h, a); if (r != CHIRAL_ACTOR_OK) return r; if (i < 0 || i >= a->anims) return CHIRAL_ACTOR_ERR_ARG; if (!Vt(a->comp, d.animVt)) return CHIRAL_ACTOR_ERR_FAILED;
    StopWalk(*a); a->once = loop ? -1 : i; return Ask(*a, i, loop != 0) ? CHIRAL_ACTOR_OK : CHIRAL_ACTOR_ERR_FAILED;
}
static int WalkTo(ChMod mod, ChHandle h, const double* to, const double* yaw, float top, uint32_t flags) {
    Actor* a = nullptr; int r = Ready(mod, h, a); if (r != CHIRAL_ACTOR_OK) return r; if (!Good(to) || (yaw && !isfinite(*yaw)) || !(top == 0 || (top >= 0.5f && top <= 5.55f)) || (flags & ~(uint32_t)(CHIRAL_WALK_NO_SNAP | CHIRAL_WALK_THROUGH))) return CHIRAL_ACTOR_ERR_ARG; double p[3]; if (!mundo::SamPos(p)) return CHIRAL_ACTOR_ERR_STATE; if (sam::Far(p, to) > 60) return CHIRAL_ACTOR_ERR_FAR;
    WalkSt& w = a->w; double at[3] = { to[0], to[1], to[2] }; Ring ring[2]; int nr = Rings(a->pos, flags, ring); bool other = sam::Far(to, w.asked) > 0.05 || w.st == CHIRAL_WALK_STILL || w.st == CHIRAL_WALK_BLOCKED, stay = w.st == CHIRAL_WALK_ARRIVED && hypot(to[0] - a->pos[0], to[1] - a->pos[1]) < 0.3 && !Pressed(to, ring, nr);   // si ya esta alli y cabe, no se la mueve por unos centimetros
    if (other) memcpy(w.asked, to, 24); memcpy(w.goal, to, 24); if (!stay) Aside(at, a->pos, ring, nr); to = at; bool there = w.st == CHIRAL_WALK_ARRIVED && hypot(to[0] - a->pos[0], to[1] - a->pos[1]) < 0.3 && fabs(to[2] - a->pos[2]) < 1.5;   // ya esta alli: se acomoda, y solo avisa si es otro sitio
    memcpy(w.to, to, 24); w.hasYaw = yaw != nullptr; w.yaw = yaw ? *yaw : 0; w.max = top == 0 ? 5.55 : top; w.flags = flags; w.hasFz = w.aside = false; if (there) { w.ease = true; if (other) w.tell = true; return CHIRAL_ACTOR_OK; }
    if (w.st != CHIRAL_WALK_WALKING) { w.st = CHIRAL_WALK_WALKING; w.v = w.stuck = w.lag = 0; w.gait = -1; } w.ease = false; if (other) w.tell = true; return CHIRAL_ACTOR_OK;   // vuelve a su sitio tras apartarse: eso no se avisa otra vez
}
static int Show(ChMod mod, ChHandle h, int visible) {   // DEDUCIDO: EntitySymbols/SetVisible, en el cuerpo y en sus partes
    Actor* a = nullptr; int r = Ready(mod, h, a); if (r != CHIRAL_ACTOR_OK) return r; if (!d.show) return CHIRAL_ACTOR_ERR_OFF; if (a->visible == (visible != 0)) return CHIRAL_ACTOR_OK; uintptr_t c[16]; int n = Covers(a->e, c); bool ok = false;
    __try { ((ShowFn)d.show)(a->e, visible != 0); for (int i = 0; i < n; i++) ((ShowFn)d.show)(c[i], visible != 0); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} if (!ok) { Off("hiding an actor"); return CHIRAL_ACTOR_ERR_FAILED; } a->visible = visible != 0; return CHIRAL_ACTOR_OK;
}
static bool Cancel(ChMod mod, ChHandle h) { bool ok = false; AcquireSRWLockExclusive(&g_lock); for (auto* a : g_all) if (a->h == h && a->mod == mod && !a->kill) { InterlockedExchange(&a->kill, 1); ok = true; } ReleaseSRWLockExclusive(&g_lock); return ok; }
static void CancelMod(ChMod mod) { AcquireSRWLockExclusive(&g_lock); for (auto* a : g_all) if (a->mod == mod) InterlockedExchange(&a->kill, 1); ReleaseSRWLockExclusive(&g_lock); }
template <class At> static void Wire(At at, uintptr_t base, uint32_t size) {   // al resolver las firmas: at("nombre") = direccion o 0
    d = { at("Actor.Spawn"), at("Actor.Finalize"), at("Actor.Remove"), at("Entity.CopyTransform"), at("Actor.GetComponent"), at("Actor.SavedPosition"), at("Stream.Manager"), at("Stream.Manager.Class"), at("Stream.Graph.Class"), at("Stream.Assign"), at("Stream.Priority"), at("Stream.NoName"),
        at("Actor.Entity.Class"), at("Actor.Cover.Class"), at("Actor.Setup.Class"), at("Actor.AddComponent"), at("Actor.ConstantUpdate"), at("Actor.AnimationStep"), at("Actor.Animation.Class"), at("Actor.AnimationResource.Class"), at("Actor.SetVisible"), at("Actor.Clip.Class") }; rayo::g_fn = at("World.Ray"); rayo::g_filter = at("World.Ray.Filter.Class"); rayo::g_world = at("World.Physics"); g_lo = base; g_hi = base + size;
}
static const char* const kErr[] = { "", "actors are off", "call it from the game's thread, for example with run()", "something is not valid", "there is no model with that name", "that model is not tested yet: it is only for trying things, with DevMode = on and its untested option", "not now: Sam is not free in the world", "it is more than 60 m from Sam", "too many actors at once", "it is not ready yet", "it is not there any more", "the game failed" };
} // namespace actor
