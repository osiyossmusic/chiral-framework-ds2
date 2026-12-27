// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// puertas.h (H6): por donde el juego lee cada mando, el teclado y el raton, y como se pone Chiral en medio. Solo si un mod pide ocultar, bloquear o la rueda.
//   Sony: gancho en scePadReadState de libScePad (no en el puntero del juego, que usa otro mod). Con una partida ya vista: al empezar, el juego descarga la DLL y la vuelve a cargar.
//   Xbox: Windows.Gaming.Input, y XInput de reserva (su puntero, solo si es el de Windows o el de Sam's Dooms, y devuelto a los 5 s de no usarse).
//   Teclado y raton: las casillas de GetRawInputData y GetKeyState en la tabla de importaciones, buscadas por nombre.
// Chiral lee los mandos por otro camino (entrada.h), asi que el si ve lo que oculta. Si un filtro falla, esa puerta deja pasar todo hasta reiniciar.
#pragma once
#include <psapi.h>
#include "ocultar.h"
#include "../third_party/minhook/include/MinHook.h"
#pragma comment(lib, "psapi.lib")

namespace puertas {
enum { P_SONY, P_XINPUT, P_WGI, P_KEYS, NP }; static const char* const kName[NP] = { "sony", "xinput", "wgi", "keys" };
struct Door { volatile LONG on, bad, seen; const char* why; bool said; }; static Door g_d[NP] = {};   // on: 0 espera, 1 puesta, -1 apagada. seen: ultima lectura del juego
static void (*g_say)(int, const char*, ...) = nullptr; static bool (*g_connected)(const char*) = nullptr; static bool (*g_crumb)(const char*) = nullptr; static uintptr_t (*g_sig)(const char*) = nullptr; static uintptr_t g_base = 0; static volatile LONG g_played = 0;
static bool g_off = false;

static bool Mem(uintptr_t p, void* out, size_t n) { __try { memcpy(out, (void*)p, n); return p > 0xFFFF; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
static void Seen(int p) { InterlockedExchange(&g_d[p].seen, (LONG)ocultar::Tick()); }
template <class F> static void Try(int p, F f) { if (g_d[p].bad) return; __try { f(); } __except (EXCEPTION_EXECUTE_HANDLER) { InterlockedExchange(&g_d[p].bad, 1); } }
static uint32_t Cover() { uint32_t r = 0; DWORD now = ocultar::Tick(); for (int i = 0; i < NP; i++) if (g_d[i].on == 1 && !g_d[i].bad && g_d[i].seen && (int)(now - (DWORD)g_d[i].seen) < 1000) r |= 1u << i; return r; }
static HMODULE ModOf(uintptr_t p, wchar_t* name, size_t n) { HMODULE m = nullptr; if (n) *name = 0; if (p < 0x10000 || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)p, &m)) return nullptr; wchar_t w[MAX_PATH] = L""; GetModuleFileNameW(m, w, MAX_PATH); const wchar_t* s = wcsrchr(w, L'\\'); wcsncpy_s(name, n, s ? s + 1 : w, _TRUNCATE); return m; }
static bool Loaded(const wchar_t* pre) { static HMODULE h[2048]; DWORD n = 0; if (!K32EnumProcessModules(GetCurrentProcess(), h, sizeof(h), &n)) return false; n = (std::min)(n, (DWORD)sizeof(h)) / sizeof(HMODULE); for (DWORD i = 0; i < n; i++) { wchar_t w[MAX_PATH] = L""; GetModuleFileNameW(h[i], w, MAX_PATH); const wchar_t* s = wcsrchr(w, L'\\'); if (s && !_wcsnicmp(s + 1, pre, wcslen(pre))) return true; } return false; }
static bool OldApac() { return Loaded(L"APACVRExtended") && !g_connected("APACVRExtended"); }
static bool Pin(uintptr_t f) { HMODULE m; return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)f, &m) != 0; }
static void Set(int p, int on, const char* why) { if (g_d[p].on == on && g_d[p].why == why) return; g_d[p].why = why; InterlockedExchange(&g_d[p].on, on); }
struct Turn { HANDLE h; bool ok; Turn(DWORD ms) { wchar_t n[80]; swprintf_s(n, L"Local\\DS2SamTomorrow-%lu", GetCurrentProcessId()); h = CreateMutexW(nullptr, FALSE, n); DWORD r = h ? WaitForSingleObject(h, ms) : WAIT_FAILED; ok = r == WAIT_OBJECT_0 || r == WAIT_ABANDONED; } ~Turn() { if (ok) ReleaseMutex(h); if (h) CloseHandle(h); } };   // el turno que usan varios mods para enganchar
static bool Hook(void* at, void* to, void** orig) { static bool init = false; if (!init) { MH_STATUS s = MH_Initialize(); if (s != MH_OK && s != MH_ERROR_ALREADY_INITIALIZED) return false; init = true; } if (MH_CreateHook(at, to, orig) != MH_OK) return false; if (MH_EnableHook(at) == MH_OK) return true; MH_RemoveHook(at); return false; }
static bool Swap(uintptr_t* p, uintptr_t to, uintptr_t was) { DWORD o, x; if (!VirtualProtect(p, 8, PAGE_READWRITE, &o)) return false; bool ok = InterlockedCompareExchange64((volatile LONG64*)p, (LONG64)to, (LONG64)was) == (LONG64)was; VirtualProtect(p, 8, o, &x); return ok; }

typedef int(__fastcall* PadFn)(int, uint8_t*); static PadFn o_Pad = nullptr;
static int __fastcall h_Pad(int h, uint8_t* d) { int r = o_Pad(h, d); if (r == 0 && d) { static ocultar::Gate g[8] = {}; Seen(P_SONY); Try(P_SONY, [&] { ocultar::Sony(g[h & 7], d, GetTickCount()); }); } return r; }
typedef DWORD(WINAPI* XiFn)(DWORD, mandos::XiState*); static XiFn volatile o_Xi = nullptr;
static DWORD WINAPI h_Xi(DWORD i, mandos::XiState* s) { DWORD r = o_Xi(i, s); if (r == ERROR_SUCCESS && s && i < 4) { static ocultar::XiGate g[4] = {}; Seen(P_XINPUT); Try(P_XINPUT, [&] { ocultar::Xbox(g[i], s, GetTickCount()); }); } return r; }
typedef UINT(WINAPI* RawFn)(HRAWINPUT, UINT, LPVOID, PUINT, UINT); typedef SHORT(WINAPI* KeyFn)(int); static RawFn o_Raw = nullptr; static KeyFn o_Key = nullptr;
static void Wheel(int w) { entrada::Lock l; if (entrada::g_core.focus) entrada::g_core.Push(CHIRAL_IN_WHEEL, (uint32_t)w, w > 0, CHIRAL_DEV_MOUSE, entrada::Now()); }
static UINT WINAPI h_Raw(HRAWINPUT i, UINT c, LPVOID d, PUINT n, UINT s) { UINT r = o_Raw(i, c, d, n, s); if (d && c == RID_INPUT && r != (UINT)-1 && r >= sizeof(RAWINPUTHEADER) + sizeof(RAWKEYBOARD)) { int w = 0; Seen(P_KEYS); Try(P_KEYS, [&] { w = ocultar::RawIn((RAWINPUT*)d, GetTickCount()); }); if (w) Wheel(w); } return r; }
static SHORT WINAPI h_Key(int k) { SHORT r = o_Key(k); return g_d[P_KEYS].bad ? r : ocultar::KeyOut(k, r, GetTickCount()); }

// La casilla de una funcion en la tabla de importaciones del juego. 0 = no la importa por nombre.
static uintptr_t* Import(uintptr_t b, const char* dll, const char* fn) {
    uintptr_t* r = nullptr; __try {
        auto* nt = (IMAGE_NT_HEADERS64*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew); auto& d = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT]; if (!d.VirtualAddress) return nullptr;
        for (auto* i = (IMAGE_IMPORT_DESCRIPTOR*)(b + d.VirtualAddress); i->Name && !r; i++) if (!_stricmp((char*)(b + i->Name), dll) && i->OriginalFirstThunk) { auto* n = (IMAGE_THUNK_DATA64*)(b + i->OriginalFirstThunk); auto* a = (uintptr_t*)(b + i->FirstThunk); for (; n->u1.AddressOfData; n++, a++) if (!(n->u1.Ordinal & IMAGE_ORDINAL_FLAG64) && !strcmp(((IMAGE_IMPORT_BY_NAME*)(b + n->u1.AddressOfData))->Name, fn)) { r = a; break; } }
    } __except (EXCEPTION_EXECUTE_HANDLER) { r = nullptr; } return r;
}
} // namespace puertas
extern "C" void ChiralWgiStub(); extern "C" { uintptr_t g_chiralWgiBack = 0; }
extern "C" void ChiralWgi(ocultar::WgiRead* s, uint32_t i) { if (i > 7) return; static ocultar::WgiGate g[8] = {}; puertas::Seen(puertas::P_WGI); puertas::Try(puertas::P_WGI, [&] { ocultar::Wgi(g[i], s, GetTickCount()); }); }
namespace puertas {
static void Sony() {
    if (g_d[P_SONY].on) return; if (!g_sig("Input.Pad.Caller")) return Set(P_SONY, -1, "its signature is missing"); if (!g_played) return Set(P_SONY, 0, "until Sam can move");
    HMODULE l = GetModuleHandleW(L"libScePad.dll"); uintptr_t f = l ? (uintptr_t)GetProcAddress(l, "scePadReadState") : 0; if (!f) return Set(P_SONY, 0, "the game has not loaded libScePad"); if (!Pin(f)) return;
    if (!g_crumb("sony")) return Set(P_SONY, -1, "the game closed while it was being installed last time"); Turn t(10000); if (!t.ok) return; bool ok = Hook((void*)f, (void*)h_Pad, (void**)&o_Pad); Set(P_SONY, ok ? 1 : -1, ok ? "" : "it could not be hooked");
}
static void Wgi() {
    if (g_d[P_WGI].on) return; if (OldApac()) return Set(P_WGI, -1, "left to APAC VR Extended, older than v15"); uintptr_t at = g_sig("Input.Wgi.Filter"), back = g_sig("Input.Wgi.After"); if (!at || !back || !g_sig("Input.Wgi.Report") || at + 11 != back) return Set(P_WGI, -1, "its signatures are missing");
    static const uint8_t k[] = { 0xC6,0x43,0x79,0x01,0x83,0xA3,0x80,0x00,0x00,0x00,0xF5 }; uint8_t v[sizeof(k)]; if (!g_played) return Set(P_WGI, 0, "until Sam can move"); if (!g_crumb("wgi")) return Set(P_WGI, -1, "the game closed while it was being installed last time");
    Turn t(10000); if (!t.ok) return; if (!Mem(at, v, sizeof(v)) || memcmp(v, k, sizeof(k))) return Set(P_WGI, -1, "another mod already uses that place"); g_chiralWgiBack = back; static void* o = nullptr; bool ok = Hook((void*)at, (void*)ChiralWgiStub, &o); Set(P_WGI, ok ? 1 : -1, ok ? "" : "it could not be hooked");
}
static void XInput() {
    uintptr_t p = g_sig("Input.XInput.GetStatePtr"), f = 0; if (!p || !g_sig("Input.XInput.Caller")) return Set(P_XINPUT, -1, "its signature is missing"); if (g_d[P_XINPUT].on < 0 || !Mem(p, &f, 8)) return; bool mine = f == (uintptr_t)h_Xi, use = ocultar::g_lastUse && GetTickCount() - (DWORD)ocultar::g_lastUse < 6000;
    if (mine) { if (!use && InterlockedCompareExchange64((volatile LONG64*)p, (LONG64)o_Xi, (LONG64)f) == (LONG64)f) Set(P_XINPUT, 0, "not in use"); return; } if (g_d[P_XINPUT].on == 1) Set(P_XINPUT, 0, "the game or another mod replaced it"); if (!use || !g_played) return Set(P_XINPUT, 0, "not in use"); if (f < 0x10000) return Set(P_XINPUT, 0, "the game does not use it");
    wchar_t w[80]; if (!ModOf(f, w, 80)) return; bool win = !_wcsnicmp(w, L"xinput", 6), sam = !_wcsnicmp(w, L"SamsDooms", 9); if (!win && !sam) return Set(P_XINPUT, 0, "another mod uses it");   // a uno desconocido no se le envuelve: cada uno podria llamar al otro sin fin
    if (win && Loaded(L"SamsDooms")) { static DWORD t0 = GetTickCount(); if (GetTickCount() - t0 < 30000) return Set(P_XINPUT, 0, "Sam's Dooms goes first"); }   // el solo envuelve la de Windows
    if (!Pin(f)) return; o_Xi = (XiFn)f; MemoryBarrier(); if (InterlockedCompareExchange64((volatile LONG64*)p, (LONG64)h_Xi, (LONG64)f) == (LONG64)f) Set(P_XINPUT, 1, "");
}
static void Keys() {
    if (g_d[P_KEYS].on) return; static uintptr_t* a = Import(g_base, "USER32.dll", "GetRawInputData"); static uintptr_t* b = Import(g_base, "USER32.dll", "GetKeyState"); static DWORD t0 = GetTickCount(); if (!a) return Set(P_KEYS, -1, "the game does not import GetRawInputData"); uintptr_t f = 0, g = 0; wchar_t w[80];
    if (!Mem((uintptr_t)a, &f, 8) || !ModOf(f, w, 80)) return Set(P_KEYS, -1, "its address is not valid"); if (OldApac() && _wcsnicmp(w, L"APAC", 4) && GetTickCount() - t0 < 60000) return Set(P_KEYS, 0, "APAC VR Extended goes first");   // el solo la toma al arrancar, y si es la de Windows
    if (!g_crumb("keys")) return Set(P_KEYS, -1, "the game closed while it was being installed last time"); Turn t(10000); if (!t.ok || !Pin(f)) return; o_Raw = (RawFn)f; MemoryBarrier(); bool ok = Swap(a, (uintptr_t)h_Raw, f); if (ok && b && Mem((uintptr_t)b, &g, 8) && ModOf(g, w, 80) && Pin(g)) { o_Key = (KeyFn)g; MemoryBarrier(); Swap(b, (uintptr_t)h_Key, g); } Set(P_KEYS, ok ? 1 : -1, ok ? "" : "it could not be changed");
}
static void Status() {   // una linea cada vez que cambia
    static char was[700] = ""; char s[700] = "Input hide:"; for (int i = 0; i < NP; i++) { char t[170]; auto& d = g_d[i]; sprintf_s(t, " %s=%s%s%.110s%s", kName[i], d.bad ? "off" : d.on > 0 ? "on" : d.on < 0 ? "off" : "wait", d.on > 0 && !d.bad ? "" : "(", d.bad ? "its filter failed" : d.on > 0 ? "" : d.why ? d.why : "", d.on > 0 && !d.bad ? "" : ")"); strcat_s(s, t); }
    static int n = 0; if (strcmp(s, was) && n++ < 60) { strcpy_s(was, s); g_say(CHIRAL_LOG_INFO, "%s.", s); } static const char* const full[NP] = { "Sony pads", "Xbox pads (XInput)", "Xbox pads (Windows.Gaming.Input)", "the keyboard and the mouse" }; for (int i = 0; i < NP; i++) if (g_d[i].seen && !g_d[i].said) { g_d[i].said = true; g_say(CHIRAL_LOG_INFO, "Input hide: the game reads %s through Chiral.", full[i]); }
}
static DWORD WINAPI Exit(LPVOID) {   // la salida del jugador, en un hilo que nunca espera a nadie
    double t0 = 0; for (;;) {
        Sleep(50); if (!ocultar::g_want || g_off) continue; bool focus, esc; { entrada::Lock l; auto& c = entrada::g_core; focus = c.focus; if (ocultar::g_what) c.Watch(1); esc = focus && ocultar::g_what && ((c.held & (CHIRAL_BTN_OPTIONS | CHIRAL_BTN_CREATE)) == (CHIRAL_BTN_OPTIONS | CHIRAL_BTN_CREATE) || c.down[1]); }
        if (!focus) { for (auto& v : ocultar::g_vk) InterlockedExchange(&v, 0); InterlockedExchange(&ocultar::g_lost, 1); } ocultar::Expire(focus);
        if (!esc) t0 = 0; else if (!t0) t0 = entrada::Now(); else if (entrada::Now() - t0 >= 3) { t0 = 0; { ocultar::Lock l; for (auto& b : ocultar::g_blocks) if (b.mod < 258) ocultar::g_refuse[b.mod] = ocultar::Tick(); } ocultar::Drop(0, "player", false); }   // el jugador se suelta el solo, aunque el mod este roto
    }
}
static DWORD WINAPI Thread(LPVOID) {
    if (HANDLE t = CreateThread(nullptr, 0, Exit, nullptr, 0, nullptr)) CloseHandle(t); bool was = false; for (int n = 0;; n++) {
        Sleep(50); if (!ocultar::g_want || g_off) continue;
        if (n % 10 && was) continue; was = true; Keys(); Sony(); Wgi(); XInput(); Status();
    }
}
} // namespace puertas
