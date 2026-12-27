// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// cuerpo.h: donde esta cada hueso de una persona, una maquina, Sam o un personaje de un mod (solo lectura), y el icono del escaner sobre un enemigo.
// - Huesos: entidad+0xC8 = SkinnedModel: +0x48 su entidad, +0xA4 escala, +0x230 postura en uso (0 o 1). Postura, en +0xD0 + 0xB0 * i: +0x20 esqueleto, +0x28 estado (3 = lista), +0x40 y +0x48 principio y fin de las matrices 3x4 (float), relativas a la entidad.
//   Esqueleto: +0x30 cuantos, +0x38 huesos de 0x20 bytes (nombre en +0x10, padre en +0x1C). El juego escribe una postura mientras se lee la otra: se lee dos veces y, si no coincide, se prueba con la otra o no se da nada.
// - Icono: lo mismo que hace el escaner al apuntar (0xF2F810): apuntar al enemigo en la lista de marcados y mandarle MsgDsNotify 0x0BE4459B. Visto en el juego con Tomorrow v139 a v143. Lo quita el juego.
#pragma once
#include "golpes.h"
#include "actor.h"

namespace cuerpo {
static uintptr_t g_model = 0; static bool Has() { return g_model != 0; } enum { MAXB = 512 };
static bool Read(uintptr_t P, uintptr_t& sk, int& n, float (*m)[12]) {
    int st = 0; uintptr_t a[2] = {}; return mundo::R(P + 0x28, st) && st == 3 && mundo::R(P + 0x20, sk) && sk > 0x10000 && mundo::R(sk + 0x30, n) && n > 0 && n <= MAXB && mundo::Rd(P + 0x40, a, 16) && a[0] > 0x10000 && a[1] - a[0] == (uintptr_t)n * 0x30 && mundo::Rd(a[0], m, (size_t)n * 0x30);
}
static void Name(uintptr_t p, char* out, size_t cap) {   // a trozos, sin pasarse de la pagina
    size_t k = 0; *out = 0; if (p < 0x10000) return; while (k + 1 < cap) { size_t z = 0x1000 - ((p + k) & 0xFFF); if (z > cap - 1 - k) z = cap - 1 - k; if (z > 16) z = 16; if (!mundo::Rd(p + k, out + k, z)) break; for (size_t i = 0; i < z; i++) { uint8_t c = (uint8_t)out[k + i]; if (!c) return; if (c < 32 || c > 126) { *out = 0; return; } } k += z; } out[k] = 0;
}
static int Bones(uintptr_t e, ChBone* out, uint32_t cap) {   // cuantos tiene; 0 = no se le puede leer ninguno
    uintptr_t m = 0, vt = 0, own = 0, sk = 0, l = 0; int ix = 0, n = 0; float s = 1; struct { double p[3]; float r[9]; } t; static float A[MAXB][12], B[MAXB][12];
    if (!e || !mundo::R(e + 0xC8, m) || m < 0x10000 || !mundo::R(m, vt) || vt != g_model || !mundo::R(m + 0x48, own) || own != e || !mundo::R(m + 0x230, ix) || (ix & ~1) || !mundo::Rd(e + 0xE8, &t, 60)) return 0; if (!mundo::R(m + 0xA4, s) || !(s > 0.05f && s < 20)) s = 1;
    for (int i = 0; i < 3; i++) if (!isfinite(t.p[i])) return 0; for (float x : t.r) if (!isfinite(x) || fabs(x) > 1.01f) return 0;
    for (int k = 0; k < 2; k++, ix ^= 1) {
        const uintptr_t P = m + 0xD0 + 0xB0 * (uintptr_t)ix; uintptr_t sk2 = 0; int n2 = 0; if (!Read(P, sk, n, A) || !Read(P, sk2, n2, B) || sk != sk2 || n != n2 || memcmp(A, B, (size_t)n * 0x30) || !mundo::R(sk + 0x38, l) || l < 0x10000) continue;
        bool ok = true; for (int j = 0; j < n && ok; j++) for (int c = 3; c < 12; c += 4) ok = ok && isfinite(A[j][c]) && fabs(A[j][c]) < 200; if (!ok) continue;
        for (int j = 0; j < n && (uint32_t)j < cap; j++) {
            ChBone& b = out[j]; memset(&b, 0, sizeof(b)); uint8_t J[0x20]; int16_t up = -1; if (!mundo::Rd(l + 0x20 * (uintptr_t)j, J, sizeof(J))) return 0; memcpy(&up, J + 0x1C, 2); b.parent = up >= 0 && up < n && up != j ? up : -1; { char w[sizeof(b.name)]; Name(*(uintptr_t*)(J + 0x10), w, sizeof(w)); strcpy_s(b.name, w); }
            float x = A[j][3] * s, y = A[j][7] * s, z = A[j][11] * s; for (int i = 0; i < 3; i++) b.pos[i] = t.p[i] + x * t.r[i] + y * t.r[3 + i] + z * t.r[6 + i];
        }
        return n;
    }
    return 0;
}
static int Of(uint64_t id, ChBone* out, uint32_t cap) { uintptr_t s = mundo::Sam(); ChEntity o; if (!golpes::Here() || !Has() || !s) return -1; if (!id) return Bones(s, out, cap); return entidades::One(id, o) ? Bones(o.entity, out, cap) : 0; }
static int OfActor(ChMod mod, ChHandle h, ChBone* out, uint32_t cap) { actor::Actor* a = nullptr; if (!golpes::Here() || !Has()) return -1; return actor::Ready(mod, h, a) == CHIRAL_ACTOR_OK ? Bones(a->e, out, cap) : 0; }

// ---- el icono ----
typedef void(__fastcall* AddFn)(uintptr_t, uint64_t*, uint64_t*); typedef bool(__fastcall* HasFn)(uintptr_t, uint64_t*); typedef void(__fastcall* SendFn)(uintptr_t, uintptr_t, void*, int);
static struct { uintptr_t list, add, has, notify, send; } g_mark = {}; static bool g_markBad = false;
static bool HasMarks() { return g_mark.list && g_mark.add && g_mark.has && g_mark.notify && g_mark.send && !g_markBad && !golpes::g_noEnemies && entidades::Has(); }
static int MarkCall(uintptr_t e, uint64_t id, uintptr_t mgr) {
    alignas(16) uint8_t msg[0x40] = {}; *(uintptr_t*)msg = g_mark.notify; *(uint32_t*)(msg + 0x10) = 0x0BE4459B; msg[0x18] = 1;
    __try { uint64_t h = id, none = ~0ull; if (((HasFn)g_mark.has)(mgr, &h)) return 1; h = id; ((AddFn)g_mark.add)(0, &h, &none); h = id; if (!((HasFn)g_mark.has)(mgr, &h)) return 0; ((SendFn)g_mark.send)(e + 0x2D0, e + 0x2A8, msg, 0); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) {} return -1;
}
static int Mark(uint64_t id, uint64_t frame) {   // 1 = lo lleva; 0 = el juego no lo admite ahora; -1 = apagado, o no es el momento
    static uint64_t f = 0; static int n = 0; static bool first = true; ChEntity o; uint64_t fl = 0; uintptr_t mgr = 0; const int kind = (int)(id >> 56); if (!golpes::Here() || !HasMarks() || !mundo::Sam() || !(mundo::Flags() & CHIRAL_ST_PLAYING)) return -1;
    if (!(kind == 1 || (kind >= 33 && kind <= 36)) || !entidades::One(id, o) || (o.flags & CHIRAL_ENT_DEAD) || !mundo::R(o.entity + 0x98, fl) || !(fl >> 27 & 1) || !mundo::R(g_mark.list, mgr) || mgr < 0x10000) return 0;
    if (frame != f) { f = frame; n = 0; } if (++n > 16) return -1;
    if (first) { first = false; if (sam::g_crumb && !sam::g_crumb("marks")) { g_markBad = true; sam::g_say(CHIRAL_LOG_WARN, "Marks are off this time: the game closed right after the first one last time."); return -1; } }
    int r = MarkCall(o.entity, id, mgr); if (r < 0) { g_markBad = true; sam::g_say(CHIRAL_LOG_ERROR, "Marks: the game's function failed. They are off until the game restarts."); } return r;
}
} // namespace cuerpo
