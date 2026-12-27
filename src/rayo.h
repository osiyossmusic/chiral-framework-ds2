// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// rayo.h (H14): rayos contra el mundo de fisica del juego (ray y ground). Solo consulta: se llama a la funcion del juego, no se engancha nada.
// - Funcion: (sin usar, segmento [inicio, fin] en doubles, impactos de 0x50, maximo, filtro, nulo, 1) -> cuantos. Probada en el juego, en este mismo punto del fotograma.
// - Filtro: PhysicsBroadPhaseCollisionFilter: +8 capa (99, lo que frena al jugador), +0xC 0xFF. Impacto: +0 cuerpo (+0x48 su entidad), +0x18 sitio, +0x30 normal, +0x40 fraccion.
// - No se le pide al juego que ignore a Sam (esa funcion coge dos cerraduras): se piden 16 impactos y se descartan los suyos.
#pragma once
#include "entidades.h"

namespace rayo {
typedef int(__fastcall* RayFn)(void*, const double*, void*, int, void*, void*, uint8_t);
static uintptr_t g_fn = 0, g_filter = 0, g_world = 0; static volatile LONG g_bad = 0; static bool g_off = false; enum { HITS = 16, MAXLEN = 200, PERMOD = 64 };
static bool Has() { return g_fn && g_filter && g_world && !g_bad && !g_off; }
struct Hit { double pos[3]; float n[3], dist; uintptr_t owner; };
static bool Mover(uintptr_t o) {   // el cuerpo con el que anda un personaje, por el nombre de su clase
    static uintptr_t vts[64]; static bool is[64]; static int k = 0; uintptr_t vt = 0, col = 0; uint32_t td = 0; char n[96] = {}; if (!mundo::R(o, vt) || vt < entidades::g_lo + 8 || vt >= entidades::g_hi) return false;
    for (int i = 0; i < k; i++) if (vts[i] == vt) return is[i]; bool r = mundo::R(vt - 8, col) && col >= entidades::g_lo && col < entidades::g_hi && mundo::R(col + 0xC, td) && mundo::Rd(entidades::g_lo + td + 0x10, n, 95) && strstr(n, "CharacterMover"); if (k < 64) { vts[k] = vt; is[k++] = r; } return r;
}
static bool Sams(uintptr_t body, uintptr_t sam, const double* sp, const double* at) {   // Sam, algo que lleva encima (hasta 4 niveles de padres) o su cuerpo de andar
    uintptr_t e = 0; if (mundo::R(body + 0x48, e) && e > 0x10000) for (int k = 0; k < 4 && e > 0x10000; k++) { if (e == sam) return true; uintptr_t up = 0; for (int o = 0x70; o <= 0x80; o += 8) { uintptr_t q = 0; if (mundo::R(e + o, q) && q == sam) return true; if (!up && o == 0x80 && q != e) up = q; } e = up; }
    return Mover(body) && fabs(at[0] - sp[0]) < 0.8 && fabs(at[1] - sp[1]) < 0.8 && fabs(at[2] - sp[2]) < 2.5;
}
// 1 = choca, 0 = libre, -1 = no se puede
static int Cast(const double* a, const double* b, Hit* out) {
    if (!Has() || !fotograma::g_tid || GetCurrentThreadId() != fotograma::g_tid) return -1; uintptr_t s = mundo::Sam(); double sp[3]; if (!s || !mundo::SamPos(sp) || (mundo::Flags() & (CHIRAL_ST_LOADING | CHIRAL_ST_ZONE_CHANGE | CHIRAL_ST_FAST_TRAVEL))) return -1;
    uintptr_t w = 0, in = 0; if (!mundo::R(g_world, w) || !w || !mundo::R(w + 0x2B0, in) || !in) return -1;   // el juego no lo comprueba, y ya con una cerradura cogida
    static bool first = true; if (first) { first = false; if (sam::g_crumb && !sam::g_crumb("rays")) { InterlockedExchange(&g_bad, 1); sam::g_say(CHIRAL_LOG_WARN, "Rays are off this time: the game closed right after the first one last time."); return -1; } }
    alignas(16) uint8_t f[0x40] = {}, h[HITS * 0x50] = {}; *(uintptr_t*)f = g_filter; *(int*)(f + 8) = 99; *(int*)(f + 0xC) = 0xFF; for (int i = 0; i < HITS; i++) *(int64_t*)(h + i * 0x50 + 8) = -1; double seg[6] = { a[0], a[1], a[2], b[0], b[1], b[2] }; int n = 0; bool ok = false;
    __try { n = ((RayFn)g_fn)(nullptr, seg, h, HITS, f, nullptr, 1); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} if (!ok) { InterlockedExchange(&g_bad, 1); sam::g_say(CHIRAL_LOG_ERROR, "Rays: the game's function failed. They are off until the game restarts."); return -1; }
    float best = 2; double L = sam::Far(a, b); if (n > HITS) n = HITS;
    for (int i = 0; i < n; i++) { const uint8_t* q = h + i * 0x50; uintptr_t body = *(const uintptr_t*)q; float t = *(const float*)(q + 0x40); const double* p = (const double*)(q + 0x18); if (!isfinite(t) || t < 0 || t >= best || !isfinite(p[0]) || !isfinite(p[1]) || !isfinite(p[2]) || (body && Sams(body, s, sp, p))) continue; best = t; if (out) { memcpy(out->pos, p, 24); memcpy(out->n, q + 0x30, 12); out->dist = (float)(t * L); out->owner = 0; if (body) mundo::R(body + 0x48, out->owner); } }
    return best <= 1;
}
static int Ground(const double* p, double up, double down, double* z) { double a[3] = { p[0], p[1], p[2] + up }, b[3] = { p[0], p[1], p[2] - down }; Hit h; int r = Cast(a, b, &h); if (r == 1 && z) *z = h.pos[2]; return r; }

// ---- lo que piden los mods ----
static bool Turn(ChMod m, uint64_t frame) { static uint64_t f = 0; static uint8_t n[258] = {}; if (frame != f) { f = frame; memset(n, 0, sizeof(n)); } return m < 258 && n[m] < PERMOD && ++n[m]; }
static bool Good(const double* p) { return p && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]) && fabs(p[0]) < 1e6 && fabs(p[1]) < 1e6 && fabs(p[2]) < 1e6; }
static bool Here() { return fotograma::g_tid && GetCurrentThreadId() == fotograma::g_tid; }
static int Ask(ChMod m, uint64_t frame, const double* a, const double* b, uint32_t flags, ChRayHit* o) {
    if (!Here() || !Has() || !Good(a) || !Good(b) || flags || (o && o->size < sizeof(ChRayHit)) || !(sam::Far(a, b) <= MAXLEN) || !(sam::Far(a, b) > 0) || !Turn(m, frame)) return -1; Hit h = {}; int r = Cast(a, b, &h); if (!o || r < 0) return r;
    uint32_t z = o->size; memset(o, 0, sizeof(*o)); o->size = z; if (r) { memcpy(o->pos, h.pos, 24); memcpy(o->normal, h.n, 12); o->distance = h.dist; uint64_t id = 0; ChEntity e; if (h.owner > 0x10000 && mundo::R(h.owner + 0x320, id) && entidades::One(id, e) && e.entity == h.owner) o->entity = id; } return r;
}
static int AskGround(ChMod m, uint64_t frame, const double* p, double up, double down, double* z) { if (!Here() || !Has() || !Good(p) || !z || !(up >= 0) || !(down >= 0) || !(up + down <= MAXLEN) || !Turn(m, frame)) return -1; if (up == 0 && down == 0) { up = 2; down = 50; } return Ground(p, up, down, z); }
} // namespace rayo
