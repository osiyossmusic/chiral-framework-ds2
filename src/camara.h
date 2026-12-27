// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// camara.h (H14): la camara, solo leyendo: donde esta, hacia donde mira y en que sitio de la pantalla cae un punto.
// - [[Player+0xC8]+0x18] = Camera: +0x20 sitio (3 doubles) y ejes (9 floats: derecha, frente, arriba), +0x6C angulo en grados, +0x70 ancho entre alto, +0x74 perspectiva, +0x7C 0 = el angulo es vertical.
// - Puede cambiar en cualquier fotograma: no se guarda nada y todo se comprueba. Si algo no cuadra, "no se sabe".
#pragma once
#include "entidades.h"

namespace camara {
static bool g_view = false, g_off = false;   // g_view: la firma que comprueba +0xC8, +0x18 y +0x20
static bool Has() { return g_view && mundo::HasSam() && !g_off; }
static float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static bool Read(ChCamera& c) {
    uintptr_t s = 0, pl = 0, v = 0, k = 0, vt = 0; float m[9], deg = 0, asp = 0; uint8_t persp = 0, wide = 0; if (!Has() || !(s = mundo::Sam()) || !mundo::R(s + 0x338, pl) || !mundo::R(pl + 0xC8, v) || !v || !mundo::R(v + 0x18, k) || !k || !mundo::R(k, vt) || vt < entidades::g_lo || vt >= entidades::g_hi) return false;
    if (!mundo::Rd(k + 0x20, c.pos, 24) || !mundo::Rd(k + 0x38, m, 36) || !mundo::R(k + 0x6C, deg) || !mundo::R(k + 0x70, asp) || !mundo::R(k + 0x74, persp) || !mundo::R(k + 0x7C, wide) || !persp) return false;
    const float *r = m, *f = m + 3, *u = m + 6; if (!isfinite(c.pos[0]) || !isfinite(c.pos[1]) || !isfinite(c.pos[2]) || !(deg > 1 && deg < 179) || !(asp > 0.2f && asp < 10) || !(fabs(Dot(f, f) - 1) < 0.02f) || !(fabs(Dot(u, u) - 1) < 0.02f) || !(fabs(Dot(r, r) - 1) < 0.02f) || !(fabs(Dot(f, u)) < 0.02f)) return false;
    float x[3] = { f[1] * u[2] - f[2] * u[1], f[2] * u[0] - f[0] * u[2], f[0] * u[1] - f[1] * u[0] }; if (!(Dot(x, r) > 0.98f)) return false;   // la derecha tiene que ser frente x arriba
    memcpy(c.right, r, 12); memcpy(c.forward, f, 12); memcpy(c.up, u, 12); c.aspect = asp; float a = deg * 0.0174532925f; if (wide && asp > 1) { c.fov_x = a; c.fov_y = 2 * atanf(tanf(a / 2) / asp); } else { c.fov_y = a; c.fov_x = 2 * atanf(tanf(a / 2) * asp); } return true;
}
static int Project(const ChCamera& c, const double* p, float* xy) {
    float d[3] = { (float)(p[0] - c.pos[0]), (float)(p[1] - c.pos[1]), (float)(p[2] - c.pos[2]) }, z = Dot(d, c.forward); if (!(z > 0.05f)) return 0;
    xy[0] = 0.5f + Dot(d, c.right) / z / tanf(c.fov_x / 2) / 2; xy[1] = 0.5f - Dot(d, c.up) / z / tanf(c.fov_y / 2) / 2; return xy[0] >= 0 && xy[0] <= 1 && xy[1] >= 0 && xy[1] <= 1;
}
static int Get(ChCamera* o) { if (!o || o->size < sizeof(ChCamera)) return 0; ChCamera c = { o->size }; if (!Read(c)) return 0; *o = c; return 1; }
static int Screen(const double* p, float* xy) { ChCamera c = { sizeof(c) }; if (!p || !xy || !isfinite(p[0]) || !isfinite(p[1]) || !isfinite(p[2]) || !Read(c)) return -1; return Project(c, p, xy); }
} // namespace camara
