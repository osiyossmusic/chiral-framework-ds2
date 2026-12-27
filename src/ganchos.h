// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// ganchos.h (H8): varios mods en la misma funcion del juego. En cada sitio hay un solo gancho (MinHook), que salta a un relevo propio, "jmp [cabeza]"; cada mod apunta al siguiente y el ultimo, al juego.
// Anadir o quitar es cambiar un puntero: el codigo del juego no se vuelve a tocar, y el gancho no se quita nunca. Por eso el mod llama siempre a traves de su variable original.
// Los sitios que otros mods comprueban byte a byte estan protegidos (Signatures\DS2-<version>.protected.txt).
#pragma once
#include "puertas.h"

namespace ganchos {
struct Node { ChHandle h; ChMod mod; int prio; void* fn; void** orig; };
struct Site { uintptr_t at; void* tramp; int slot; std::vector<Node> chain; uint8_t bytes[16]; std::string name; bool said; };
struct Guard { uint32_t rva, len; std::string who; bool apac; };
static SRWLOCK g_lock = SRWLOCK_INIT; static std::vector<Site*> g_sites; static std::vector<Guard> g_guard; static bool g_off = false, g_stop = false; static uintptr_t g_base = 0; static size_t g_size = 0;
static void (*g_say)(int, const char*, ...) = nullptr; static const char* (*g_id)(ChMod) = nullptr;
enum { SLOTS = 1024 }; static uint8_t* g_code = nullptr; static void* volatile* g_head = nullptr;

static bool Pages() {   // 1024 relevos de 16 bytes, y sus cabezas en paginas aparte: el codigo queda de solo ejecucion
    if (g_code) return true; uint8_t* p = (uint8_t*)VirtualAlloc(nullptr, SLOTS * 32, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!p) return false;
    for (int i = 0; i < SLOTS; i++) { uint8_t* c = p + i * 16; memset(c, 0xCC, 16); c[0] = 0xFF; c[1] = 0x25; int32_t r = (int32_t)((p + SLOTS * 16 + i * 8) - (c + 6)); memcpy(c + 2, &r, 4); } DWORD o; if (!VirtualProtect(p, SLOTS * 16, PAGE_EXECUTE_READ, &o)) { VirtualFree(p, 0, MEM_RELEASE); return false; }
    FlushInstructionCache(GetCurrentProcess(), p, SLOTS * 16); g_head = (void* volatile*)(p + SLOTS * 16); g_code = p; return true;
}
static bool Exec(uintptr_t a) { MEMORY_BASIC_INFORMATION m; return a > 0xFFFF && VirtualQuery((void*)a, &m, sizeof(m)) && m.State == MEM_COMMIT && (m.Protect & (PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY | PAGE_EXECUTE)) && !(m.Protect & PAGE_GUARD); }
static bool Put(void** at, void* v) { __try { InterlockedExchangePointer((void* volatile*)at, v); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
static void LoadGuard(const std::string& t) {
    size_t i = 0; while (i < t.size()) { size_t e = t.find('\n', i); if (e == std::string::npos) e = t.size(); std::string l = t.substr(i, e - i); i = e + 1; while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back(); unsigned a = 0, n = 0; int k = 0; if (sscanf_s(l.c_str(), "0x%X %u %n", &a, &n, &k) < 2 || !k) continue; Guard g = { a, n, l.substr(k), true }; if (g.who.compare(0, 14, "APACVRExtended") || g.who.size() != 14) g.apac = false; g_guard.push_back(g); }
}
static const Guard* Guarded(uintptr_t at, ChMod mod) { if (at < g_base || at >= g_base + g_size) return nullptr; uint32_t r = (uint32_t)(at - g_base); for (auto& g : g_guard) if (r < g.rva + g.len && r + 5 > g.rva && !(g.apac && !_stricmp(g_id(mod), "APACVRExtended"))) return &g; return nullptr; }
// Sigue los saltos desde una direccion. Devuelve a donde llegan (0 = no empieza con un salto).
static uintptr_t Jump(uintptr_t a) { uintptr_t r = 0; for (int i = 0; i < 6; i++) { uint8_t b[14]; uintptr_t n = 0; if (!puertas::Mem(a, b, 14)) break; int32_t d; if (b[0] == 0xE9) { memcpy(&d, b + 1, 4); n = a + 5 + d; } else if (b[0] == 0xFF && b[1] == 0x25) { memcpy(&d, b + 2, 4); if (!puertas::Mem(a + 6 + d, &n, 8)) break; } else if (b[0] == 0x48 && b[1] == 0xB8 && b[10] == 0xFF && b[11] == 0xE0) memcpy(&n, b + 2, 8); else break; r = a = n; } return r; }
static int Foreign(uintptr_t a, char* out, uint32_t cap) { if (out && cap) *out = 0; uintptr_t to = Jump(a); if (!to) return 0; wchar_t x[80], y[80]; HMODULE m = puertas::ModOf(a, x, 80), n = puertas::ModOf(to, y, 80); if (m && m == n) return 0; if (out && cap) _snprintf_s(out, cap, _TRUNCATE, "%S", n ? y : L"unknown memory"); return 1; }
static std::string Where(uintptr_t a) { char s[160]; wchar_t w[80]; HMODULE m = puertas::ModOf(a, w, 80); if (a >= g_base && a < g_base + g_size) sprintf_s(s, "game+0x%llX", (unsigned long long)(a - g_base)); else sprintf_s(s, "%S+0x%llX", w, (unsigned long long)(a - (uintptr_t)m)); return s; }
static std::string Chain(const Site* s) { std::string r; for (auto& n : s->chain) r += std::string(g_id(n.mod)) + " > "; return r + "game"; }

static ChHandle Add(ChMod mod, const ChHook* h, uintptr_t at, const char* name, int* err) {
    auto fail = [&](int e, const char* why) { *err = e; g_say(CHIRAL_LOG_WARN, "Hook refused for %s at %s: %s.", g_id(mod), name, why); return (ChHandle)0; };
    if (g_off) return fail(CHIRAL_HOOK_OFF, g_stop ? "hooks are off this time, because the game closed while one was being installed last time" : "hooks are off in Chiral.ini"); if (!at) return fail(CHIRAL_HOOK_NOT_FOUND, "it was not found in this game version"); if (!Exec(at)) return fail(CHIRAL_HOOK_ARG, "that is not code"); if (!Exec((uintptr_t)h->detour)) return fail(CHIRAL_HOOK_ARG, "its detour is not code");
    if (auto* g = Guarded(at, mod)) { std::string w = "protected by " + g->who.substr(0, 60); return fail(CHIRAL_HOOK_PROTECTED, w.c_str()); } if (fotograma::g_tid && GetCurrentThreadId() == fotograma::g_tid) g_say(CHIRAL_LOG_WARN, "Mod %s installs a hook while playing: it may stutter. Do it when loading.", g_id(mod));
    puertas::Turn t(10000); if (!t.ok) return fail(CHIRAL_HOOK_BUSY, "another mod has been installing its hooks for 10 seconds");
    ChHandle id; AcquireSRWLockExclusive(&fotograma::g_lock); id = fotograma::g_next++; ReleaseSRWLockExclusive(&fotograma::g_lock); AcquireSRWLockExclusive(&g_lock); Site* s = nullptr; for (auto* x : g_sites) if (x->at == at) s = x; const char* bad = nullptr; for (auto* x : g_sites) for (auto& q : x->chain) if (q.orig == h->original) bad = "its original variable is already used by another of its hooks"; Node n = { id, mod, h->priority, h->detour, h->original }; int e = bad ? CHIRAL_HOOK_ARG : CHIRAL_HOOK_FAILED;
    if (bad) {} else if (!s) {
        if (g_sites.size() >= SLOTS || !Pages()) bad = "there is no room for more hooks"; else if (!puertas::g_crumb("hooks")) { g_off = g_stop = true; e = CHIRAL_HOOK_OFF; bad = "hooks are off this time, because the game closed while one was being installed last time"; }
        else {
            s = new Site{}; s->at = at; s->slot = (int)g_sites.size(); s->name = name; void* relay = g_code + s->slot * 16; puertas::Pin(at); g_head[s->slot] = h->detour; static bool init = false; if (!init) { MH_STATUS q = MH_Initialize(); init = q == MH_OK || q == MH_ERROR_ALREADY_INITIALIZED; } MH_STATUS q = MH_CreateHook((void*)at, relay, &s->tramp);
            if (q == MH_OK) { if (!Put(h->original, s->tramp)) { e = CHIRAL_HOOK_ARG; bad = "its original is not a valid variable"; } else if ((q = MH_EnableHook((void*)at)) != MH_OK) bad = "Windows did not allow it"; if (bad) MH_RemoveHook((void*)at); } else bad = q == MH_ERROR_ALREADY_CREATED ? "Chiral itself uses it" : q == MH_ERROR_UNSUPPORTED_FUNCTION ? "that code cannot be hooked there" : "it could not be hooked";
            if (bad) { delete s; s = nullptr; } else { puertas::Mem(at, s->bytes, 16); s->chain.push_back(n); g_sites.push_back(s); }
        }
    } else {
        size_t i = 0; while (i < s->chain.size() && (s->chain[i].prio > n.prio || (s->chain[i].prio == n.prio && s->chain[i].mod <= n.mod))) i++; if (!Put(n.orig, i < s->chain.size() ? s->chain[i].fn : s->tramp)) { e = CHIRAL_HOOK_ARG; bad = "its original is not a valid variable"; }
        else { s->chain.insert(s->chain.begin() + i, n); if (i) Put(s->chain[i - 1].orig, n.fn); else InterlockedExchangePointer(&g_head[s->slot], n.fn); }
    }
    std::string c = bad ? "" : Chain(s); ReleaseSRWLockExclusive(&g_lock); if (bad) return fail(e, bad); *err = 1; g_say(CHIRAL_LOG_INFO, "Hook %s (%s): %s prio %d, chain: %s.", name, Where(at).c_str(), g_id(mod), h->priority, c.c_str()); return id;
}
static void Unlink(Site* s, size_t i) { void* next = i + 1 < s->chain.size() ? s->chain[i + 1].fn : s->tramp; if (i) Put(s->chain[i - 1].orig, next); else InterlockedExchangePointer(&g_head[s->slot], next); s->chain.erase(s->chain.begin() + i); }   // el original del que sale no se toca: puede haber una llamada dentro
static bool Cancel(ChMod mod, ChHandle h) { bool ok = false; AcquireSRWLockExclusive(&g_lock); for (auto* s : g_sites) for (size_t i = 0; i < s->chain.size() && !ok; i++) if (s->chain[i].h == h && s->chain[i].mod == mod) { Unlink(s, i); ok = true; } ReleaseSRWLockExclusive(&g_lock); return ok; }
static void CancelMod(ChMod mod) { AcquireSRWLockExclusive(&g_lock); for (auto* s : g_sites) for (size_t i = 0; i < s->chain.size();) if (s->chain[i].mod == mod) Unlink(s, i); else i++; ReleaseSRWLockExclusive(&g_lock); }
static void List(std::vector<std::string>& o) { AcquireSRWLockShared(&g_lock); for (auto* s : g_sites) if (!s->chain.empty()) o.push_back(s->name + ": " + Chain(s)); ReleaseSRWLockShared(&g_lock); }
static void Watch() {   // cada 5 s: si otro engancho encima, se dice quien; no se repone nada
    std::vector<Site*> l; AcquireSRWLockShared(&g_lock); l = g_sites; ReleaseSRWLockShared(&g_lock); for (auto* s : l) { uint8_t b[16]; if (s->said || !puertas::Mem(s->at, b, 16) || !memcmp(b, s->bytes, 5)) continue; s->said = true; char m[80]; bool f = Foreign(s->at, m, sizeof(m)) != 0; g_say(CHIRAL_LOG_WARN, f ? "Foreign hook at %s: jumps into %s." : "The hook at %s was removed by something else.", s->name.c_str(), m); }
}
} // namespace ganchos
