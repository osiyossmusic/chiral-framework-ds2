// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// sonidos.h (H13): los sonidos del juego, por su nombre (la lista va en el SDK). El juego usa Wwise y DS2.exe exporta sus funciones por nombre: aqui solo se llaman.
// - El numero de cada sonido sale de su nombre (FNV-1 de 32 bits en minusculas, comprobado con tres: los de Sam's Dooms y Tomorrow).
// - Cada mod tiene sus propios emisores, asi que parar los suyos no toca los del juego ni los de otro mod. Si el sonido no esta cargado en ese momento, Wwise devuelve 0 y no pasa nada.
#pragma once
#include "mundo.h"
#include "fotograma.h"

namespace sonidos {
typedef bool(*InitFn)(); typedef int(*RegFn)(uint64_t); typedef int(*PosFn)(uint64_t, const void*, uint8_t); typedef uint32_t(*PostFn)(uint32_t, uint64_t, uint32_t, void*, void*, uint32_t, void*, uint32_t); typedef void(*StopFn)(uint32_t, int, int); typedef void(*AllFn)(uint64_t);
static InitFn g_init = nullptr; static RegFn g_reg = nullptr; static PosFn g_pos = nullptr; static PostFn g_post = nullptr; static StopFn g_stop = nullptr; static AllFn g_all = nullptr;
static uintptr_t g_sys = 0; static volatile LONG g_bad = 0; static bool g_on = true; static void (*g_say)(int, const char*, ...) = nullptr;
enum { SPOTS = 32 };   // emisores por mod: el que suena en un sitio no se mueve hasta que se pidan otros 30
static uint8_t g_known[258][SPOTS] = {}, g_turn[258] = {}; enum { KEPT = 256 }; static uint32_t g_last[258][KEPT] = {}; static int g_at[258] = {};   // solo el hilo del juego

static void Find(HMODULE game) {
    if (!g_on) return;
    g_init = (InitFn)GetProcAddress(game, "?IsInitialized@SoundEngine@AK@@YA_NXZ"); g_reg = (RegFn)GetProcAddress(game, "?RegisterGameObj@SoundEngine@AK@@YA?AW4AKRESULT@@_K@Z");
    g_pos = (PosFn)GetProcAddress(game, "?SetPosition@SoundEngine@AK@@YA?AW4AKRESULT@@_KAEBVAkWorldTransform@@W4AkSetPositionFlags@@@Z");
    g_post = (PostFn)GetProcAddress(game, "?PostEvent@SoundEngine@AK@@YAII_KIP6AXW4AkCallbackType@@PEAUAkCallbackInfo@@@ZPEAXIPEAUAkExternalSourceInfo@@I@Z");
    g_stop = (StopFn)GetProcAddress(game, "?StopPlayingID@SoundEngine@AK@@YAXIHW4AkCurveInterpolation@@@Z"); g_all = (AllFn)GetProcAddress(game, "?StopAll@SoundEngine@AK@@YAX_K@Z");
}
static bool Has() { return g_init && g_reg && g_pos && g_post && g_stop && g_all && !g_bad; }
static uint32_t Id(const char* n) { uint32_t h = 2166136261u; for (; *n; n++) h = (h * 16777619u) ^ (uint8_t)tolower((uint8_t)*n); return h; }
static uint64_t Obj(ChMod m, int k) { return 0x4348495200000000ull | (uint64_t)m << 8 | (uint32_t)k; }
template <class F> static bool Do(F f) { __try { f(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) {} InterlockedExchange(&g_bad, 1); return false; }
template <class F> static bool Try(F f) { if (Do(f)) return true; g_say(CHIRAL_LOG_ERROR, "Sounds: the game's sound engine failed. They are off until the game restarts."); return false; }
static bool Ear(double* p) { uintptr_t s = 0; double t[3]; if (g_sys && mundo::R(g_sys, s) && s && mundo::Rd(s + 0x20, t, 24) && isfinite(t[0]) && isfinite(t[1]) && isfinite(t[2])) { memcpy(p, t, 24); return true; } return mundo::SamPos(p); }   // donde escucha el jugador (la camara)
static uint32_t Play(ChMod mod, uint32_t ev, const double* at) {   // solo el hilo del juego. 0 = no esta cargado ahora
    if (!Has() || mod >= 258 || GetCurrentThreadId() != fotograma::g_tid) return 0; double p[3] = {}; if (at) memcpy(p, at, 24); else Ear(p); uint32_t id = 0;
    int k = at ? 1 + g_turn[mod] : 0; if (at) g_turn[mod] = (uint8_t)((g_turn[mod] + 1) % (SPOTS - 1)); uint64_t o = Obj(mod, k);   // el 0, donde escucha el jugador
    struct { float front[3], top[3]; double pos[3]; } t = { { 0, 0, 1 }, { 0, 1, 0 }, { p[0], p[2], p[1] } }; static_assert(sizeof(t) == 48, "AkWorldTransform");   // Wwise: x, z, y
    if (!Try([&] { if (!g_init()) return; if (!g_known[mod][k]) g_known[mod][k] = g_reg(o) == 1; if (!g_known[mod][k]) return; g_pos(o, &t, 3); id = g_post(ev, o, 0, nullptr, nullptr, 0, nullptr, 0); })) return 0;
    if (id) { g_last[mod][g_at[mod]] = id; g_at[mod] = (g_at[mod] + 1) % KEPT; } return id;
}
static bool Stop(ChMod mod, uint32_t id, uint32_t fade) {   // 0 = todos los de ese mod
    if (!Has() || mod >= 258 || GetCurrentThreadId() != fotograma::g_tid) return false; int ms = (int)(fade > 10000 ? 10000 : fade); if (id) { for (auto& x : g_last[mod]) if (x == id) { x = 0; return Try([&] { g_stop(id, ms, 4); }); } return false; }
    if (ms) { for (auto& x : g_last[mod]) if (x) { uint32_t i = x; x = 0; if (!Try([&] { g_stop(i, ms, 4); })) return false; } return true; }   // con fundido, los 256 ultimos
    for (int k = 0; k < SPOTS; k++) if (g_known[mod][k] && !Try([&] { g_all(Obj(mod, k)); })) return false; memset(g_last[mod], 0, sizeof(g_last[mod])); return true;
}
static volatile LONG g_drop[258] = {};   // mods que se van: sus sonidos paran en el fotograma siguiente
static void CancelMod(ChMod m) { if (m < 258) InterlockedExchange(&g_drop[m], 1); }
static void Step() { if (!Has()) return; for (ChMod m = 1; m < 258; m++) if (g_drop[m] && InterlockedExchange(&g_drop[m], 0)) for (int k = 0; k < SPOTS; k++) if (g_known[m][k] && !Try([&] { g_all(Obj(m, k)); })) return; }
} // namespace sonidos
