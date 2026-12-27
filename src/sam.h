// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// sam.h (H7): avisos de lo que cambia en el juego (on_event) y llevar a Sam a otro sitio (sam_teleport).
// - El hilo del juego mira a Sam y los estados al empezar cada fotograma. Otro Sam = otra direccion u otra ranura (+0x320). Un traslado = el mismo Sam, 5 m o mas entre dos fotogramas seguidos.
// - Para moverlo se llama a la funcion del juego que usa Sam's Dooms (SetTransform: Sam, transformacion, 0, 1). Solo se llama; no se engancha nada.
#pragma once
#include "mundo.h"
#include "fotograma.h"

namespace sam {
struct Ev { ChHandle h; ChMod mod; uint32_t kinds; uint64_t mask; ChEventFn fn; void* user; volatile LONG on; };
static SRWLOCK g_lock = SRWLOCK_INIT; static std::vector<Ev*> g_evs; static volatile LONG g_n = 0;   // los Ev no se liberan
static void (*g_say)(int, const char*, ...) = nullptr; static uint64_t (*g_flags)() = nullptr; static bool (*g_crumb)(const char*) = nullptr; static void (*g_safe)(const char*) = nullptr; static void (*g_lua)(const ChEvent&) = nullptr;
typedef void(__fastcall* SetFn)(uintptr_t, const void*, int, int); static uintptr_t g_set = 0; static int (*g_ground)(const double*, double*) = nullptr; static volatile LONG g_bad = 0;
static uintptr_t g_who = 0; static uint32_t g_slot = 0; static double g_pos[3] = {}, g_last = 0, g_jump = -10, g_byT = -10; static bool g_has = false; static ChMod g_by = 0; static uint64_t g_was = 0;   // solo el hilo del juego

static ChHandle Add(ChMod mod, uint32_t kinds, uint64_t mask, ChEventFn fn, void* user) { Ev* e = new Ev{ 0, mod, kinds, mask ? mask : ~0ull, fn, user, 1 }; AcquireSRWLockExclusive(&fotograma::g_lock); e->h = fotograma::g_next++; ReleaseSRWLockExclusive(&fotograma::g_lock); AcquireSRWLockExclusive(&g_lock); g_evs.push_back(e); ReleaseSRWLockExclusive(&g_lock); InterlockedIncrement(&g_n); return e->h; }
static bool Cancel(ChMod mod, ChHandle h) { bool ok = false; AcquireSRWLockExclusive(&g_lock); for (size_t i = 0; i < g_evs.size(); i++) if (g_evs[i]->h == h && g_evs[i]->mod == mod) { InterlockedExchange(&g_evs[i]->on, 0); g_evs.erase(g_evs.begin() + i); ok = true; break; } ReleaseSRWLockExclusive(&g_lock); return ok; }
static void CancelMod(ChMod mod) { AcquireSRWLockExclusive(&g_lock); for (size_t i = 0; i < g_evs.size();) if (g_evs[i]->mod == mod) { InterlockedExchange(&g_evs[i]->on, 0); g_evs.erase(g_evs.begin() + i); } else i++; ReleaseSRWLockExclusive(&g_lock); }
static void Tell(const ChEvent& ev) {
    static std::vector<Ev*> l; AcquireSRWLockShared(&g_lock); l = g_evs; ReleaseSRWLockShared(&g_lock);
    for (Ev* e : l) { if (!e->on || !(e->kinds & ev.kind) || fotograma::Hold(e->mod) || (ev.kind == CHIRAL_EV_ACTOR && e->mod != ev.by) || (ev.kind == CHIRAL_EV_STATE && !((ev.flags ^ ev.flags_before) & e->mask))) continue; ChEvent c = ev; auto go = [&] { e->fn(&c, e->user); }; fotograma::Safe(e->mod, "event", &e->on, go); }
    if (g_lua) g_lua(ev);
}
static double Far(const double* a, const double* b) { double x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrt(x * x + y * y + z * z); }
static void Step(const ChFrame* f) {
    uint64_t fl = g_flags ? g_flags() : 0; if (fl != g_was) { ChEvent e = { sizeof(e), CHIRAL_EV_STATE, f->number, fl, g_was }; g_was = fl; Tell(e); }
    uintptr_t s = mundo::Sam(); uint32_t slot = 0; if (s) mundo::R(s + 0x320, slot); double p[3]; bool has = s && mundo::SamPos(p), same = s == g_who && slot == g_slot; double now = fotograma::Now();
    if (!same) { g_who = s; g_slot = slot; ChEvent e = { sizeof(e), CHIRAL_EV_SAM, f->number }; e.sam = s; g_jump = -10; Tell(e); }
    else if (has && g_has && (now - g_last < 0.25 || g_byT > g_last)) { double d = Far(p, g_pos); if (d >= 5) { ChEvent e = { sizeof(e), CHIRAL_EV_SAM_TELEPORTED, f->number }; e.sam = s; memcpy(e.from, g_pos, 24); memcpy(e.to, p, 24); e.by = (now - g_byT < 1 || g_byT > g_last) ? g_by : 0; g_by = 0; g_jump = now; char n[64] = "the game or a mod outside Chiral"; if (e.by && fotograma::g_name) fotograma::g_name(e.by, n, sizeof(n)); static int k = 0; if (k++ < 100) g_say(e.by ? CHIRAL_LOG_INFO : CHIRAL_LOG_DEBUG, "Sam: moved %.0f m by %s.", d, n); memcpy(g_pos, p, 24); Tell(e); } }
    if (has) { memcpy(g_pos, p, 24); g_last = now; } g_has = has;
}
static int Move(ChMod mod, const double* where, const double* yaw, uint32_t flags) {
    double put[3] = {}; const double* to = where ? put : nullptr; if (where) memcpy(put, where, 24);
    if (!g_set || g_bad) return g_bad ? CHIRAL_TP_FAILED : CHIRAL_TP_OFF; if (!to || (flags & ~(CHIRAL_TP_ANY_DISTANCE | CHIRAL_TP_GROUND))) return CHIRAL_TP_ARG; for (int i = 0; i < 3; i++) if (!isfinite(to[i]) || fabs(to[i]) > 1e6) return CHIRAL_TP_ARG; if (yaw && !isfinite(*yaw)) return CHIRAL_TP_ARG;
    if (!fotograma::g_tid || GetCurrentThreadId() != fotograma::g_tid) return CHIRAL_TP_THREAD; uintptr_t s = mundo::Sam(); double p[3]; if (!s || !mundo::SamPos(p)) return CHIRAL_TP_NO_SAM; uint64_t fl = g_flags(); if (!(fl & CHIRAL_ST_PLAYING)) return CHIRAL_TP_STATE;
    if ((fl & CHIRAL_ST_MOUNTED) || mundo::Action() != 1) return CHIRAL_TP_MOUNTED; double now = fotograma::Now(); if (now - g_jump < 1 || now - g_byT < 1) return CHIRAL_TP_BUSY; if (!(flags & CHIRAL_TP_ANY_DISTANCE) && Far(p, to) > 200) return CHIRAL_TP_FAR; if ((flags & CHIRAL_TP_GROUND) && (!g_ground || g_ground(put, &put[2]) != 1)) return CHIRAL_TP_FAILED;
    alignas(16) uint8_t tf[0x40]; if (!mundo::Rd(s + 0xE8, tf, sizeof(tf))) return CHIRAL_TP_NO_SAM; memcpy(tf, to, 24); if (yaw) { float a = (float)sin(*yaw), b = (float)cos(*yaw), m[9] = { a, -b, 0, b, a, 0, 0, 0, 1 }; memcpy(tf + 24, m, sizeof(m)); }
    static bool first = true; if (first) { first = false; if (!g_crumb("teleport")) { InterlockedExchange(&g_bad, 1); g_say(CHIRAL_LOG_WARN, "Teleport is off this time: the game closed right after it was used last time."); return CHIRAL_TP_FAILED; } }
    g_by = mod; g_byT = now; bool ok = false; __try { ((SetFn)g_set)(s, tf, 0, 1); ok = true; } __except (EXCEPTION_EXECUTE_HANDLER) {} if (!ok) { InterlockedExchange(&g_bad, 1); g_say(CHIRAL_LOG_ERROR, "Teleport: the game's function failed. It is off until the game restarts."); return CHIRAL_TP_FAILED; }
    char n[64] = "?"; if (fotograma::g_name) fotograma::g_name(mod, n, sizeof(n)); static int k = 0; if (k++ < 200) g_say(CHIRAL_LOG_INFO, "Teleport by %s: %.1f %.1f %.1f -> %.1f %.1f %.1f.", n, p[0], p[1], p[2], to[0], to[1], to[2]); return CHIRAL_TP_OK;
}
static const char* const kTp[] = { "teleport is off", "call it from the game's thread, for example with run()", "there is no Sam now", "Sam cannot be moved in this state", "Sam is riding or doing something", "Sam was moved less than a second ago", "the position is not valid", "it is more than 200 m away", "it could not be done: no ground there, or the game's function failed" };
} // namespace sam
