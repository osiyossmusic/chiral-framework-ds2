// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// andar.h (H14): que un personaje ande hasta un sitio. Se incluye dentro de actor.h.
// - Las animaciones son del juego y se cargan de sus propios archivos, como los modelos: aqui no va ninguna. Se anaden a una COPIA en memoria de la ficha de animaciones del personaje.
// - De cada una se usa un trozo que se repite sin salto (medido hueso a hueso). El juego les quita el avance, asi que la entidad se mueve aqui lo mismo que avanzaria la animacion: los pies no patinan, y en pausa o a camara lenta se para o va lenta con ella.
// - Linea recta hacia el destino. El suelo y las paredes, con rayo.h.
struct Gait { const char* name; Root pack; uint32_t in, group; uint8_t id[16]; float dur, c0, c1, speed, lo, hi, lift, left; const uint8_t* data; uint32_t len; bool ok, asked; };
static Gait g_gait[2] = {   // el mismo esqueleto de 80 huesos que los modelos de arriba. speed: metros por segundo a velocidad 1. lift: cuanto hay que subirla. left: en que parte del trozo va delante el pie izquierdo
    { "walk", { {0xC5,0x2D,0xB9,0xFE,0x06,0xDC,0x41,0x02,0x9D,0x5F,0x7F,0x77,0x48,0xEA,0x46,0x64}, 0 }, 8498, 8498, {0xBE,0x8C,0x14,0x01,0x60,0xEB,0x44,0x5E,0x9B,0x86,0x9D,0xF4,0x0B,0xEF,0x63,0x26}, 12.46245f, 3.1667f, 4.5f, 1.02f, 0.5f, 1.65f, 0.055f, 0.81f, nullptr, 0, false, false },
    { "run", { {0xE7,0x1C,0x9B,0x78,0xAF,0xD0,0x41,0x89,0x85,0x48,0xC0,0x12,0x3C,0xCB,0xAE,0xE9}, 0 }, 2374, 3341, {0x63,0x89,0x49,0x3E,0x9A,0x39,0x45,0x92,0xBE,0x13,0xA4,0xC9,0x69,0xE6,0xE1,0xF9}, 12.5125f, 8.8667f, 9.5333f, 3.69f, 0.55f, 1.504f, 0, 0.39f, nullptr, 0, false, false } };
struct Ext { uintptr_t res; uint8_t* box; int n; }; static std::vector<Ext> g_ext; static bool g_walkOff = false;
static double g_walkT = 0; static uint64_t g_frame = 0;   // g_walkT: cuando ando la primera; -1, ya visto
static bool HasWalk() { return HasAnim() && d.clipVt && !g_walkOff; }
static void WalkOff(const char* why) { if (g_walkOff) return; g_walkOff = true; sam::g_say(CHIRAL_LOG_WARN, "Actors: no walking animations (%s). They slide when they go somewhere.", why); }
static void AskGaits() { if (!HasWalk()) return; for (auto& g : g_gait) if (!g.asked) { g.asked = true; if (!Request(g.pack)) return WalkOff("they are not in this game version"); } }
static bool GaitsWait() { if (!HasWalk()) return false; for (auto& g : g_gait) if (!Loaded(g.pack)) return true; return false; }
static bool Clip(uintptr_t a, uintptr_t& data, uint32_t& len, float& dur, float& rate, uint32_t* tag) { return Vt(a, d.clipVt) && mundo::R(a + 0x28, len) && mundo::R(a + 0x30, data) && data && !(data & 15) && mundo::R(a + 0x3C, dur) && mundo::R(a + 0x40, rate) && len > 64 && len < 64u << 20 && mundo::Rd(data, tag, 16); }
// La ficha con las dos animaciones de mas, o la misma si algo no cuadra. n: cuantas tenia
static uintptr_t Extend(uintptr_t res, int& n) {
    if (!HasWalk()) return res; for (auto& x : g_ext) if (x.res == res) { n = x.n; return (uintptr_t)x.box; } int ns = 0; uintptr_t list = 0, secs = 0, idle = 0, data = 0; uint32_t len = 0, t0[4], t1[4]; float dur = 0, rate = 0, r1 = 0;
    if (!mundo::R(res + 0x28, n) || n < 1 || n > 32 || !mundo::R(res + 0x30, list) || !list || !mundo::R(res + 0x38, ns) || ns < 0 || ns > 32 || !mundo::R(res + 0x40, secs) || (ns && !secs) || !mundo::R(list, idle) || !Clip(idle, data, len, dur, rate, t0)) { WalkOff("its own animations are not as expected"); return res; }
    for (auto& g : g_gait) if (!g.ok) { uintptr_t o = Find(Loaded(g.pack), g.in, g.group, d.clipVt, g.id); if (!o || !Clip(o, data, len, dur, r1, t1) || fabs(dur - g.dur) > 0.01f || t1[0] != t0[0] || t1[2] != t0[2] || (t1[3] >> 16) != (t0[3] >> 16) || fabs(r1 - rate) > 0.01f) { WalkOff(o ? "one is not as expected" : "one was not found"); return res; } g.data = (const uint8_t*)data; g.len = len; g.ok = true; }   // la misma marca, los mismos huesos y la misma cadencia
    static bool first = true; if (first) { first = false; if (!sam::g_crumb("actor_walk")) { WalkOff("the game closed right after they were used last time"); return res; } }
    uint8_t* b = (uint8_t*)VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!b) return res; uintptr_t* l = (uintptr_t*)(b + 0x100); float* s = (float*)(b + 0x300); if (!mundo::Rd(res, b, 0x80) || !mundo::Rd(list, l, 8 * (size_t)n) || (ns && !mundo::Rd(secs, s, 4 * (size_t)ns))) { VirtualFree(b, 0, MEM_RELEASE); WalkOff("its own animations could not be read"); return res; }
    for (int i = ns; i < n; i++) s[i] = 0.3f;
    for (int i = 0; i < 2; i++) { uint8_t* a = b + 0x400 + 0x100 * i; if (!mundo::Rd(idle, a, 0xA0)) { VirtualFree(b, 0, MEM_RELEASE); WalkOff("its own animations could not be read"); return res; } const Gait& g = g_gait[i];
        *(uint32_t*)(a + 8) = (*(uint32_t*)(a + 8) & 0xFFC00000) | 0x100000; *(uint32_t*)(a + 0x28) = *(uint32_t*)(a + 0x2C) = g.len; *(const uint8_t**)(a + 0x30) = g.data; *(uint32_t*)(a + 0x38) = 0; *(float*)(a + 0x3C) = g.dur; memset(a + 0x44, 0, 12); memset(a + 0x50, 0, 16); *(uint64_t*)(a + 0x78) = 0; l[n + i] = (uintptr_t)a; s[n + i] = 0.3f; }   // sin avance propio, sin sucesos y sin datos de rig
    *(uint32_t*)(b + 8) = (*(uint32_t*)(b + 8) & 0xFFC00000) | 0x100000; *(int*)(b + 0x28) = *(int*)(b + 0x2C) = *(int*)(b + 0x38) = *(int*)(b + 0x3C) = n + 2; *(uintptr_t**)(b + 0x30) = l; *(float**)(b + 0x40) = s; g_ext.push_back({ res, b, n }); return (uintptr_t)b;
}

// ---- andar ----
static void Told(Actor& a, uint32_t what, int why = 0) { ChEvent e = { sizeof(e), CHIRAL_EV_ACTOR, g_frame }; e.what = what; e.by = a.mod; e.actor = a.h; e.reason = why; static int k = 0; if ((what == CHIRAL_ARRIVED || what == CHIRAL_BLOCKED) && k++ < 60) sam::g_say(CHIRAL_LOG_DEBUG, "Actor %u %s.", (unsigned)a.h, what == CHIRAL_ARRIVED ? "arrived" : "cannot get there"); sam::Tell(e); }
static double Wrap(double x) { x = fmod(x, 6.283185307179586); return x > 3.141592653589793 ? x - 6.283185307179586 : x < -3.141592653589793 ? x + 6.283185307179586 : x; }
static bool Set(uintptr_t at, float v) { bool ok = false; __try { *(volatile float*)at = v; ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} return ok; }
static void Halt(Actor& a) { if (a.w.gait >= 0 && a.comp && Vt(a.comp, d.animVt)) Ask(a, 0, true); a.w.gait = -1; a.w.v = 0; }
static void StopWalk(Actor& a) { if (a.w.st == CHIRAL_WALK_WALKING) Halt(a); a.w.st = CHIRAL_WALK_STILL; a.w.ease = false; a.w.lag = 0; }
static double Floor(const double* p, double z0) { double z = 0, q[3] = { p[0], p[1], z0 }; return rayo::Ground(q, 1.2, 2.5, &z) == 1 ? z : z0; }
// Lo que los rayos no ven y no debe atravesar: el transporte flotante que Sam lleva atado ([[Sam+0x56C8]+0xC60] = su numero, -1 = ninguno) y el propio Sam. Se rodean, nadie se para dentro y, si se le echan encima, se aparta.
struct Ring { double c[3], r; };
static const double kCart = 1.4, kSam = 0.9, kSlack = 0.3, kStep = 0.5, kLagT = 3, kLagD = 1;   // kStep: al apartarse da un paso de verdad, no un saltito de 30 cm en el que no se le ven mover los pies (visto el 23-dic-2026). kLagT, kLagD: sin avanzar kLagD metros en kLagT segundos, no hay camino   // con 1,0 rozaba las cajas (visto el 23-dic-2026). kSlack: lo que se tolera antes de apartarse
static int RingsReal(Ring* o) {
    int n = 0; uintptr_t s = mundo::Sam(), x = 0; uint64_t id = 0; ChEntity e; if (!s) return 0;
    if (mundo::R(s + 0x56C8, x) && x && mundo::R(x + 0xC60, id) && id && id != ~0ull && entidades::One(id, e)) { memcpy(o[n].c, e.pos, 24); o[n++].r = kCart; }
    if (mundo::SamPos(o[n].c)) o[n++].r = kSam; return n; }
static int (*g_rings)(Ring*) = RingsReal;
static int Rings(const double* p, uint32_t flags, Ring* o) { if (flags & CHIRAL_WALK_THROUGH) return 0; int n = g_rings(o), k = 0; for (int i = 0; i < n; i++) if (fabs(o[i].c[2] - p[2]) < 2.5) o[k++] = o[i]; return k; }
static double Gap(const double* p, const Ring& k) { return hypot(p[0] - k.c[0], p[1] - k.c[1]) - k.r; }
static bool Pressed(const double* p, const Ring* k, int n) { for (int i = 0; i < n; i++) if (Gap(p, k[i]) < -kSlack) return true; return false; }
static bool Free(const double* p, const Ring* k, int n) { for (int i = 0; i < n; i++) if (Gap(p, k[i]) < -1e-6) return false; return true; }
static void Aside(double* to, const double* from, const Ring* k, int n) {   // el sitio libre mas cercano a quien va: el borde del circulo en el que cae o, si se pisan, uno de sus dos cruces
    if (Free(to, k, n)) return; double best[2] = { to[0], to[1] }, least = 1e9; auto Try = [&](double x, double y) { double p[2] = { x, y }, D = hypot(x - from[0], y - from[1]); if (D < least && Free(p, k, n)) { least = D; best[0] = x; best[1] = y; } };
    for (int i = 0; i < n; i++) if (Gap(to, k[i]) < -1e-6) { double x = from[0] - k[i].c[0], y = from[1] - k[i].c[1], m = hypot(x, y); if (m < 0.01) { x = 1; y = 0; m = 1; } Try(k[i].c[0] + x / m * k[i].r, k[i].c[1] + y / m * k[i].r); }
    if (n == 2) { double x = k[1].c[0] - k[0].c[0], y = k[1].c[1] - k[0].c[1], D = hypot(x, y), R = k[0].r, r = k[1].r; if (D > fabs(R - r) && D < R + r) { double t = (D * D + R * R - r * r) / (2 * D), h = sqrt((std::max)(0.0, R * R - t * t)); x /= D; y /= D; for (int s = -1; s <= 1; s += 2) Try(k[0].c[0] + x * t - y * h * s, k[0].c[1] + y * t + x * h * s); } }
    to[0] = best[0]; to[1] = best[1]; }
static bool Clear(double head, double D, const double* p, const Ring& k) { double x = k.c[0] - p[0], y = k.c[1] - p[1], n = hypot(x, y), t = fabs(Wrap(head - atan2(y, x))); if (n < k.r) return n < 0.01 || t > 1.5707; return t >= asin(k.r / n) - 1e-4 || D <= sqrt(n * n - k.r * k.r); }
static double Around(double head, double D, const double* p, const Ring* k, int n, int& side) {   // el rumbo libre que menos se desvia. side = el circulo que rodea y por que lado: lo mantiene hasta tener el paso libre, o iria de uno a otro sin llegar
    bool ok = true; for (int i = 0; i < n; i++) ok = ok && Clear(head, D, p, k[i]); if (ok) { side = 0; return head; } double best = head, cost = 1e9; int s1 = 0;
    for (int i = 0; i < n; i++) for (int s = -1; s <= 1; s += 2) { double x = k[i].c[0] - p[0], y = k[i].c[1] - p[1], m = hypot(x, y), h = Wrap(atan2(y, x) + s * (m < k[i].r ? 1.5708 : asin(k[i].r / m))); bool yes = true; for (int q = 0; q < n; q++) yes = yes && Clear(h, D, p, k[q]); int me = s * (i + 1); double c = fabs(Wrap(h - head)) + (!side || me == side ? 0 : s * side > 0 ? 5 : 10); if (yes && c < cost) { cost = c; best = h; s1 = me; } }
    side = s1; return best; }
static void Arrive(Actor& a) { Halt(a); a.w.st = CHIRAL_WALK_ARRIVED; a.w.ease = true; a.w.stuck = a.w.lag = 0; if (a.w.tell) { a.w.tell = false; a.w.told = CHIRAL_ARRIVED; } }
static void Stuck(Actor& a) {
    if (a.w.aside) { memcpy(a.w.to, a.pos, 24); memcpy(a.w.goal, a.pos, 24); a.w.cornered = true; a.w.aside = false; Arrive(a); return; }   // solo se apartaba y no hay sitio: se queda, no aparece en la pared   // no se llega: aparece alli, o se queda y avisa
    if (a.w.flags & CHIRAL_WALK_NO_SNAP) { Halt(a); a.w.st = CHIRAL_WALK_BLOCKED; a.w.tell = false; a.w.told = CHIRAL_BLOCKED; return; }
    { static int k = 0; if (k++ < 40) sam::g_say(CHIRAL_LOG_DEBUG, "Actor %u appears there: %s, %.1f m to go.", (unsigned)a.h, a.w.stuck > 1.9 ? "no progress in 3 s" : a.w.stuck > 1.5 ? "no way through" : "it is far or at another height", sam::Far(a.pos, a.w.to)); }
    memcpy(a.pos, a.w.to, 24); a.pos[2] = Floor(a.pos, a.w.to[2]); if (a.w.hasYaw) a.yaw = a.w.yaw; Arrive(a);
}
// En lo alto de un risco con el destino moviendose daba pasos sueltos que ponian el atasco a cero, y se quedo alli 30 s (visto el 23-dic-2026). Lejos del destino y sin avanzar: no hay camino.
static bool Lost(WalkSt& w, const double* p, double D, double go) {
    if (D <= 2 || w.aside) { w.lag = 0; return false; } double need = 0.25 * w.max * kLagT; if (need > kLagD) need = kLagD;   // a paso muy lento se le pide menos
    if (w.lag <= 0 || hypot(p[0] - w.mark[0], p[1] - w.mark[1]) >= need) { w.mark[0] = p[0]; w.mark[1] = p[1]; w.lag = 0; }   // un corral: mientras salga de el, avanza. Medir solo al cumplirse el plazo daba por atascada a la que iba y volvia (visto al revisarlo)
    w.lag += go; if (w.lag < kLagT) return false; w.lag = 0; return true; }
static void Walk(Actor& a, double dt, bool playing) {   // cada fotograma, con el personaje listo
    WalkSt& w = a.w; uintptr_t an = 0; float t = 0, rate = 0; int cur = -1, rq = -1; bool on = a.comp && Vt(a.comp, d.animVt) && mundo::R(a.comp + 0x50, an) && an && mundo::R(an + 0xC, t) && mundo::R(an + 0x14, rate) && mundo::R(a.comp + 0x21C, cur) && mundo::R(a.comp + 0x240, rq) && isfinite(t) && isfinite(rate); double go = playing ? dt : 0; Ring ring[2]; int nr = w.st == CHIRAL_WALK_WALKING || w.st == CHIRAL_WALK_ARRIVED ? Rings(a.pos, w.flags, ring) : 0; bool press = Pressed(a.pos, ring, nr);
    if (w.st == CHIRAL_WALK_ARRIVED) { w.aside = false; if (!press) w.cornered = false; }
    if (press && w.st == CHIRAL_WALK_ARRIVED && !w.cornered) { w.aside = true; w.side = 0; memcpy(w.goal, a.pos, 24); w.ease = false; w.hasFz = false; w.st = CHIRAL_WALK_WALKING; w.v = w.stuck = 0; w.gait = -1; }   // se le echo encima: se aparta, sin avisar otra vez
    if (w.st == CHIRAL_WALK_WALKING) { memcpy(w.to, w.goal, 24); Ring big[2] = {}; for (int i = 0; i < nr; i++) { big[i] = ring[i]; if (w.aside) big[i].r += kStep; } Aside(w.to, a.pos, big, nr); } else w.lag = 0;   // desde lo pedido, no desde lo de antes: si el estorbo se va, llega a su sitio
    if (on) { if (cur == w.cur && t >= w.t && t - w.t < 0.25f) go = t - w.t; else if (t == w.t && w.still < 0.5) { w.still += go; go = 0; } if (t != w.t) w.still = 0; w.t = t; w.cur = cur; }   // el tiempo que ha pasado para su animacion: en pausa, nada
    int g = on && a.walks && cur >= a.anims && cur < a.anims + 2 ? cur - a.anims : -1; double z = a.pos[2], x0 = a.pos[0], y0 = a.pos[1], yaw0 = a.yaw, lift0 = w.lift; float want = 0;
    if (w.st == CHIRAL_WALK_WALKING) {
        double dx = w.to[0] - a.pos[0], dy = w.to[1] - a.pos[1], D = sqrt(dx * dx + dy * dy); if (D > 40 && !(w.flags & CHIRAL_WALK_NO_SNAP)) Stuck(a);
        else if (D < 0.08) { if (fabs(a.pos[2] - w.to[2]) > 3) Stuck(a); else Arrive(a); }
        else if (Lost(w, a.pos, D, go)) { w.stuck = 2; Stuck(a); }
        else {
            double v = D / 0.5; if (w.aside && v < 1.4) v = 1.4; if (v > w.max) v = w.max; if (v < 0.51) v = 0.51; double step = 6 * go; w.v += v - w.v > step ? step : v - w.v < -2 * step ? -2 * step : v - w.v; if (w.v < 0.51) w.v = 0.51; want = (float)w.v;
            int gait = w.max < 2.1 ? 0 : w.gait == 1 ? w.v > 1.95 : w.v > (std::min)(2.5, w.max - 0.05); if (a.walks && gait != w.gait && rq < 0) { if (!g_walkT) { g_walkT = fotograma::Now(); sam::g_crumb("actor_walk"); } a.once = -1; if (Ask(a, a.anims + gait, true)) { w.gait = gait; static int k = 0; if (k++ < 60) sam::g_say(CHIRAL_LOG_DEBUG, "Actor %u %ss: %.1f m to go.", (unsigned)a.h, g_gait[gait].name, D); } } if (!a.walks) w.gait = 0;
            double to = atan2(dy, dx); to = Around(to, D, a.pos, ring, nr, w.side); double ux = cos(to), uy = sin(to), turn = Wrap(to - a.yaw), lim = 7 * go, k = turn * (1 - exp(-10 * go)); a.yaw = Wrap(a.yaw + (k > lim ? lim : k < -lim ? -lim : k)); double c = cos(Wrap(to - a.yaw)), move = 0; if (c < 0) c = 0;
            if (a.walks && g >= 0) move = go * rate * g_gait[g].speed; else if (!a.walks) move = go * w.v; if (move > D) move = D; move *= c; if (move > 0 || w.stuck > 0) {
                double p[3] = { a.pos[0] + ux * move, a.pos[1] + uy * move, a.pos[2] }, gz = 0; bool wall = false; int r = rayo::Ground(p, 1.2, 2.2, &gz);
                if (r < 0) p[2] = a.pos[2] + (w.to[2] - a.pos[2]) * move / D;   // sin rayos: en linea recta
                else { if (!r || gz - a.pos[2] > 0.8) wall = true; else p[2] = a.pos[2] + (gz - a.pos[2]) * (1 - exp(-14 * go)); double reach = 0.4 + move; if (reach > D) reach = D; for (double h : { 0.75, 1.45 }) { double s[3] = { a.pos[0], a.pos[1], a.pos[2] + h }, e[3] = { s[0] + ux * reach, s[1] + uy * reach, s[2] + (gz > a.pos[2] ? gz - a.pos[2] : 0) }; rayo::Hit hit; if (!wall && rayo::Cast(s, e, &hit) == 1 && fabs(hit.n[2]) < 0.6) wall = true; } }
                if (wall) { w.stuck += go > 0 ? go : 0; if (w.stuck > 1.5) Stuck(a); } else { w.stuck = 0; memcpy(a.pos, p, 24); } }
        }
    }
    if (w.ease && w.st == CHIRAL_WALK_ARRIVED) { double k = 1 - exp(-6 * go), f = w.fz - a.pos[2]; if (!w.hasFz) { w.fz = Floor(w.to, w.to[2]); w.hasFz = true; f = w.fz - a.pos[2]; } a.pos[0] += (w.to[0] - a.pos[0]) * k; a.pos[1] += (w.to[1] - a.pos[1]) * k; a.pos[2] += f * k; double turn = w.hasYaw ? Wrap(w.yaw - a.yaw) : 0; a.yaw = Wrap(a.yaw + turn * k); if (hypot(w.to[0] - a.pos[0], w.to[1] - a.pos[1]) < 0.005 && fabs(turn) < 0.01 && fabs(f) < 0.005) { a.pos[0] = w.to[0]; a.pos[1] = w.to[1]; a.pos[2] = w.fz; if (w.hasYaw) a.yaw = w.yaw; w.ease = false; if (w.tell) { w.tell = false; w.told = CHIRAL_ARRIVED; } } }
    if (g >= 0) {   // que se repita el trozo, y que el paso vaya con la velocidad
        const Gait& q = g_gait[g]; float x = t * rate, L = q.c1 - q.c0, r = rate; if (want > 0) { r = want / q.speed; r = r < q.lo ? q.lo : r > q.hi ? q.hi : r; } if (r < 0.1f) r = 1; bool in = x >= q.c0 - 0.001f && x < q.c1 + 2;
        if (!in) { x = q.c0 + (w.foot < 0 ? 0 : (float)fmod(w.foot + q.left, 1.0)) * L; w.foot = -1; } while (x >= q.c1) x -= L; w.foot = (float)fmod((x - q.c0) / L - q.left + 1, 1.0); if (fabs(r - rate) > 0.002f && !Set(an + 0x14, r)) r = rate; if (Set(an + 0xC, x / r)) w.t = x / r;   // al cambiar de andar a correr sigue con el mismo pie
    } else if (w.gait < 0) w.foot = -1;
    double up = g >= 0 && w.gait >= 0 ? g_gait[g].lift : 0; w.lift += (up - w.lift) * (1 - exp(-10 * go)); if (fabs(up - w.lift) < 0.0005) w.lift = up; w.shown = w.st == CHIRAL_WALK_WALKING && go > 0 ? (float)(hypot(a.pos[0] - x0, a.pos[1] - y0) / go) : w.st == CHIRAL_WALK_WALKING ? w.shown : 0;
    if (a.pos[0] != x0 || a.pos[1] != y0 || a.pos[2] != z || a.yaw != yaw0 || w.lift != lift0) Put(a);
}
