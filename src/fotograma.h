// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// fotograma.h: el fotograma del juego (H2). El juego llama en cada fotograma a la casilla 2 de EntityManagerGame. Aqui se cambia ese puntero
// (un dato, no codigo) por Slot, que llama al original y despues a los mods. Ningun otro mod ve sus bytes cambiados.
// Un mod que falla se apaga solo, y el registro dice cual y donde.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <vector>
#include <algorithm>
#include "chiral.h"
#include "atajos.h"

namespace fotograma {

typedef void* (__fastcall* SlotFn)(void*, void*, void*, void*);
struct Cb { ChFrameFn fn; void* user; ChMod mod; int prio; ChHandle h; volatile LONG on; double ms; int n; bool slow; ChInputFn in; uint32_t kinds; };   // fn: cada fotograma; in: cada pulsacion (H3)
struct Task { ChHandle h; ChMod mod; ChRunFn fn; void* user; double due, every; };   // H4: run (due 0) y timer. Los de una vez se borran al hacerse
static std::vector<Task> g_runs, g_timers; static std::vector<atajos::Bind*> g_binds; enum { MAXTASKS = 5000 };   // por mod
static volatile LONG g_hold[258] = {};   // por mod: 0 normal, 1 aun dentro de su ChiralMod_Load (lo suyo espera), -1 rechazado
static LONG Hold(ChMod m) { return m < _countof(g_hold) ? g_hold[m] : 0; }
static uint64_t (*g_flags)() = nullptr;
static SRWLOCK g_lock = SRWLOCK_INIT; static std::vector<Cb*> g_all; static volatile LONG g_gen = 0; static ChHandle g_next = 1;   // los Cb no se liberan: otro hilo puede estar mirandolos
static SlotFn g_orig = nullptr; static volatile LONG g_state = 0;   // 0 sin poner, 1 puesto, -1 no se pudo
static volatile LONG g_go = 0;   // 1 cuando la base esta lista: antes no se llama a ningun mod
static volatile DWORD g_tid = 0;
static void (*g_say)(int, const char*, ...) = nullptr; static void (*g_name)(ChMod, char*, size_t) = nullptr;
static void (*g_each)(const ChFrame*, void*) = nullptr;   // lo propio de la base (diagnostico), antes que los mods
static void (*g_input)(const ChInputEvent&) = nullptr; static void (*g_pre)(const ChFrame*) = nullptr; static void (*g_publish)(const std::vector<atajos::Bind*>&) = nullptr; static void (*g_crash)(ChMod) = nullptr; static void (*g_drop)(ChMod) = nullptr;   // g_pre: los mods de Lua que toca arrancar (H5)

static ChHandle Add(ChMod mod, ChFrameFn fn, void* user, int prio, ChInputFn in = nullptr, uint32_t kinds = 0) {
    Cb* c = new Cb{ fn, user, mod, prio, 0, 1, 0, 0, false, in, kinds };
    AcquireSRWLockExclusive(&g_lock); c->h = g_next++; g_all.push_back(c);
    std::stable_sort(g_all.begin(), g_all.end(), [](const Cb* a, const Cb* b) { return a->prio > b->prio; });
    ReleaseSRWLockExclusive(&g_lock); InterlockedIncrement(&g_gen); return c->h;
}
static ChHandle AddTask(ChMod mod, ChRunFn fn, void* user, bool timer, double due, double every) {
    AcquireSRWLockExclusive(&g_lock); auto& v = timer ? g_timers : g_runs; int n = 0; for (auto& t : v) n += t.mod == mod; ChHandle h = n < MAXTASKS && Hold(mod) >= 0 ? g_next++ : 0; if (h) v.push_back({ h, mod, fn, user, due, every }); ReleaseSRWLockExclusive(&g_lock); return h;
}
static ChHandle AddBind(atajos::Bind* b) {   // 0 = ese mod ya tiene uno con ese nombre
    AcquireSRWLockExclusive(&g_lock); bool dup = Hold(b->mod) < 0; for (auto* o : g_binds) if (o->mod == b->mod && !_stricmp(o->id, b->id)) dup = true; if (!dup) { b->h = g_next++; g_binds.push_back(b); } ReleaseSRWLockExclusive(&g_lock); InterlockedIncrement(&g_gen); return dup ? 0 : b->h;
}
static bool Cancel(ChMod mod, ChHandle h) {
    bool ok = false; AcquireSRWLockExclusive(&g_lock);
    for (auto* v : { &g_runs, &g_timers }) for (size_t i = 0; i < v->size() && !ok; i++) if ((*v)[i].h == h && (*v)[i].mod == mod) { v->erase(v->begin() + i); ok = true; }
    for (size_t i = 0; i < g_binds.size() && !ok; i++) if (g_binds[i]->h == h && g_binds[i]->mod == mod) { InterlockedExchange(&g_binds[i]->on, 0); g_binds.erase(g_binds.begin() + i); ok = true; }
    for (size_t i = 0; i < g_all.size() && !ok; i++) if (g_all[i]->h == h && g_all[i]->mod == mod) { InterlockedExchange(&g_all[i]->on, 0); g_all.erase(g_all.begin() + i); ok = true; break; }
    ReleaseSRWLockExclusive(&g_lock); if (ok) InterlockedIncrement(&g_gen); return ok;
}
static void CancelMod(ChMod mod) {   // todo lo de un mod que no llego a cargar
    if (g_drop) g_drop(mod);
    AcquireSRWLockExclusive(&g_lock);
    for (auto* v : { &g_runs, &g_timers }) v->erase(std::remove_if(v->begin(), v->end(), [&](const Task& t) { return t.mod == mod; }), v->end());
    for (size_t i = 0; i < g_binds.size();) if (g_binds[i]->mod == mod) { InterlockedExchange(&g_binds[i]->on, 0); g_binds.erase(g_binds.begin() + i); } else i++;
    for (size_t i = 0; i < g_all.size();) if (g_all[i]->mod == mod) { InterlockedExchange(&g_all[i]->on, 0); g_all.erase(g_all.begin() + i); } else i++;
    ReleaseSRWLockExclusive(&g_lock); InterlockedIncrement(&g_gen);
}
static void Where(void* at, char* out, size_t n) {
    HMODULE m = nullptr; char p[MAX_PATH] = "?"; GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)at, &m);
    if (m) GetModuleFileNameA(m, p, MAX_PATH); const char* b = strrchr(p, '\\'); _snprintf_s(out, n, _TRUNCATE, "%s+0x%llX", b ? b + 1 : p, (unsigned long long)((uintptr_t)at - (uintptr_t)m));
}
// Dentro del filtro puede no quedar pila (recursion sin fin) y seguir cogida alguna cerradura: ahi solo se apunta. Lo demas, despues de deshacer la llamada.
struct Fault { DWORD code; void* at; };
static int Crash(EXCEPTION_POINTERS* x, volatile LONG* on, Fault* o) { DWORD c = x->ExceptionRecord->ExceptionCode; if ((c == EXCEPTION_BREAKPOINT || c == EXCEPTION_SINGLE_STEP) && IsDebuggerPresent()) return EXCEPTION_CONTINUE_SEARCH; if (on) InterlockedExchange(on, 0); o->code = c; o->at = x->ExceptionRecord->ExceptionAddress; return EXCEPTION_EXECUTE_HANDLER; }
static void Failed(ChMod mod, const char* kind, const Fault& o) {
    char w[300], who[64] = "?"; Where(o.at, w, sizeof(w)); if (g_name) g_name(mod, who, sizeof(who));
    if (g_say) g_say(CHIRAL_LOG_ERROR, "Mod %s: its %s function failed (code 0x%08lX at %s). It is turned off until the game restarts; everything else goes on.", who, kind, o.code, w); if (g_crash) g_crash(mod);
}
// Llama a algo de un mod; si falla, lo dice, lo apaga (on) y devuelve false. El juego sigue.
template <class F> static bool Safe(ChMod mod, const char* kind, volatile LONG* on, F& f) { Fault o = {}; __try { f(); return true; } __except (Crash(GetExceptionInformation(), on, &o)) { if (GetExceptionCode() == EXCEPTION_STACK_OVERFLOW) _resetstkoflw(); } Failed(mod, kind, o); return false; }
static void Call(Cb* c, const ChFrame* f, const ChInputEvent* e = nullptr) { auto go = [&] { if (e) c->in(e, c->user); else c->fn(f, c->user); }; Safe(c->mod, e ? "input" : "frame", &c->on, go); }
// Los run y timer que tocan. Se busca cada uno con el candado y se llama sin el: cancelar a otro desde dentro vale para este mismo fotograma.
static void Tasks(double now, ChHandle limit) {   // limit: lo pedido desde que empezo este fotograma espera al siguiente
    for (;;) {
        Task t = {}; AcquireSRWLockExclusive(&g_lock); for (size_t i = 0; i < g_runs.size(); i++) if (g_runs[i].h < limit && !Hold(g_runs[i].mod)) { t = g_runs[i]; g_runs.erase(g_runs.begin() + i); break; } ReleaseSRWLockExclusive(&g_lock);
        if (!t.h) break; auto go = [&] { t.fn(t.user); }; Safe(t.mod, "run", nullptr, go);
    }
    static std::vector<std::pair<double, ChHandle>> due; due.clear(); AcquireSRWLockShared(&g_lock); for (auto& t : g_timers) if (t.h < limit && t.due <= now && !Hold(t.mod)) due.push_back({ t.due, t.h }); ReleaseSRWLockShared(&g_lock); std::sort(due.begin(), due.end());
    for (auto& d : due) {
        Task t = {}; AcquireSRWLockExclusive(&g_lock); for (size_t i = 0; i < g_timers.size(); i++) if (g_timers[i].h == d.second) { t = g_timers[i]; if (t.every > 0) { double n = t.due + t.every; g_timers[i].due = n > now ? n : now + t.every; } else g_timers.erase(g_timers.begin() + i); break; } ReleaseSRWLockExclusive(&g_lock);
        if (!t.h) continue; auto go = [&] { t.fn(t.user); }; if (!Safe(t.mod, "timer", nullptr, go) && t.every > 0) Cancel(t.mod, t.h);
    }
}

static double Now() { static LARGE_INTEGER q = {}; LARGE_INTEGER t; if (!q.QuadPart) QueryPerformanceFrequency(&q); QueryPerformanceCounter(&t); return (double)t.QuadPart / (double)q.QuadPart; }
static double g_inside = 0;   // lo que tardaron Chiral y lo que los mods le piden, en el fotograma anterior
static void Mods(void* arg) {
    static std::vector<Cb*> list; static LONG gen = -1; static ChFrame f = {}; static double t0 = 0, last = 0;   // solo los usa el hilo del juego
    double now = Now(); if (!t0) { t0 = now; last = now; }
    f.size = sizeof(f); f.number++; f.time = now - t0; f.delta = now - last; last = now;
    static std::vector<atajos::Bind*> binds; static std::vector<atajos::Fire> fires; static atajos::Engine eng; ChHandle limit;
    AcquireSRWLockShared(&g_lock); limit = g_next; if (gen != g_gen) { gen = g_gen; list = g_all; binds = g_binds; } ReleaseSRWLockShared(&g_lock);
    static ChInputEvent ev[entrada::NEV]; int n = entrada::Step(f.number, t0, ev);
    if (g_publish) g_publish(binds); if (g_each) g_each(&f, arg); if (g_pre) g_pre(&f);
    if (g_input) for (int i = 0; i < n; i++) g_input(ev[i]);
    for (int i = 0; i < n; i++) for (Cb* c : list) if (c->in && c->on && !Hold(c->mod) && (c->kinds & ev[i].kind)) { ChInputEvent e = ev[i]; Call(c, &f, &e); }   // una copia: un mod no cambia lo que ve el siguiente
    if (!binds.empty()) {   // H4
        static uint8_t kst[entrada::NKEYS]; uint32_t held, dev; bool focus; { entrada::Lock l; held = entrada::g_core.snap.buttons; dev = entrada::g_core.padDev; focus = entrada::g_core.focus && !entrada::g_core.blur; entrada::g_core.blur = false; memcpy(kst, entrada::g_core.kst, sizeof(kst)); }
        for (auto* b : binds) b->wait = Hold(b->mod) != 0;
        eng.Step(binds, ev, n, focus, g_flags ? g_flags() : 0, f.time, held, kst, dev, fires);
        for (auto& x : fires) if (x.b->on && !Hold(x.b->mod)) { ChBindEvent e = { sizeof(e), x.dev, x.b->id, x.t }; auto go = [&] { x.b->fn(&e, x.b->user); }; Safe(x.b->mod, "bind", &x.b->on, go); }
    }
    Tasks(now, limit);   // con el reloj de Now(): se pueden pedir antes del primer fotograma
    for (Cb* c : list) {
        if (!c->on || !c->fn || Hold(c->mod)) continue;
        double a = Now(); Call(c, &f); c->ms += (Now() - a) * 1000;
        if (++c->n == 600) { double m = c->ms / 600; c->ms = 0; c->n = 0; if (m > 1.0 && !c->slow) { c->slow = true; char who[64] = "?"; if (g_name) g_name(c->mod, who, sizeof(who)); if (g_say) g_say(CHIRAL_LOG_WARN, "Mod %s takes %.1f ms of every frame: the game may run slower.", who, m); } }
    }
    g_inside = Now() - now;
}
// Durante la carga el juego llama dos veces por fotograma (visto en la b3): modo 1 y, 1,8 ms despues, modo 0. El modo es el primer byte del
// segundo argumento: 2 jugando, 3 en el terminal, 0 en el selector y el modo foto. La de modo 1 se salta: asi on_frame es una vez por fotograma.
// Si solo llegara el modo 1 (no visto nunca), a los 100 ms vuelve a contar. Solo la usa el hilo del juego.
static bool Repetida(void* arg, double now) {
    static double other = 0; static uint8_t prev = 0; uint8_t mode = 0; __try { mode = *(volatile uint8_t*)arg; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    if (!other || mode != 1) other = now; bool r = mode == 1 && (prev != 1 || now - other < 0.1); prev = mode; return r;   // prev: tras un tiron, la primera de la pareja tambien se salta
}
static void* __fastcall Slot(void* a, void* b, void* c, void* d) {
    void* r = g_orig(a, b, c, d);
    if (!g_go) return r;
    static volatile LONG busy = 0;   // un solo hilo y sin entrar dos veces
    if (!InterlockedExchange(&busy, 1)) { DWORD t = GetCurrentThreadId(); if (!g_tid) g_tid = t; if (g_tid == t && !Repetida(b, Now())) Mods(b); InterlockedExchange(&busy, 0); }
    return r;
}
// slot = direccion de la casilla; expected = a donde debe apuntar. Con el turno de los mods tomado. Devuelve null si va bien, o el motivo.
static const char* Install(uintptr_t slot, uintptr_t expected) {
    InterlockedExchange(&g_state, -1); uintptr_t was = 0;
    __try { was = *(volatile uintptr_t*)slot; } __except (EXCEPTION_EXECUTE_HANDLER) { return "its table cannot be read"; }
    if (was != expected) return "another mod or a game update changed it";
    DWORD old = 0, x = 0; if (!VirtualProtect((void*)slot, 8, PAGE_READWRITE, &old)) return "Windows did not allow it";
    g_orig = (SlotFn)was; void* got = InterlockedCompareExchangePointer((void* volatile*)slot, (void*)Slot, (void*)was);
    VirtualProtect((void*)slot, 8, old, &x);
    if (got != (void*)was) return "another mod changed it at the same time";
    InterlockedExchange(&g_state, 1); return nullptr;
}

} // namespace fotograma
