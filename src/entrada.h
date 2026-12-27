// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// entrada.h (H3): todos los mandos, el teclado y los botones del raton, solo leyendo y sin ningun gancho. Al juego no se le quita nada.
// - Core: junta las fuentes. Los botones son la suma de todos los mandos, asi el mismo mando de verdad y emulado cuenta una vez. Cada cambio es un evento
//   con su hora, en una cola. El fotograma la vacia antes de llamar a los mods (Take): una pulsacion mas corta que un fotograma no se pierde y todos ven lo mismo.
// - Lo que ya estaba pulsado al conectar un mando, al volver al juego o al empezar a vigilar una tecla no cuenta hasta soltarlo.
// - Sin el juego delante todo esta suelto (y las sueltas llegan como eventos).
// - Hilos: uno por mando de Sony, uno que los busca, uno de XInput y uno de teclado, raton y foco.
// Raw input no se registra: es uno por proceso y se lo quitaria al juego. La rueda la da puertas.h (H6), de lo que lee el juego.
#pragma once
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <initializer_list>
#include "mandos.h"
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")

namespace entrada {
using mandos::Raw;

// Codigo publico -> casilla: 0 a 127, teclas; 128 a 255, las 0xE0xx; 256 a 260, el raton. -1 = no existe.
enum { NKEYS = 261, NSRC = 12, NEV = 256 };
static int KeyIndex(uint32_t c) { if (c >= 1 && c <= 0x7F) return (int)c; if (c >= 0xE001 && c <= 0xE07F) return 128 + (int)(c & 0x7F); if (c >= CHIRAL_MOUSE_LEFT && c <= CHIRAL_MOUSE_X2) return 256 + (int)(c - CHIRAL_MOUSE_LEFT); return -1; }
static uint32_t KeyCode(int i) { return i < 128 ? (uint32_t)i : i < 256 ? 0xE000u + (uint32_t)(i - 128) : CHIRAL_MOUSE_LEFT + (uint32_t)(i - 256); }

struct Core {   // sin candados ni hilos: el que llama tiene el candado
    struct Src { Raw r; uint32_t wait, dev; bool on; } src[NSRC] = {};   // 0 a 7, Sony; 8 a 11, XInput
    uint32_t held = 0, device = CHIRAL_DEV_NONE, padDev = CHIRAL_DEV_NONE; bool focus = false, blur = false; double sonyT = -10;
    ChInputEvent ring[NEV] = {}; int first = 0, count = 0; bool lost = false;
    uint8_t watch[NKEYS] = {}, down[NKEYS] = {}, waitk[NKEYS] = {}, kst[NKEYS] = {}; bool all = false; ChInput snap = {};

    void Push(uint32_t kind, uint32_t code, bool dn, uint32_t dev, double t) {
        if (count == NEV) { first = (first + 1) % NEV; count--; lost = true; }   // llena: se pierde el mas viejo; lo pulsado ahora sigue bien
        ChInputEvent& e = ring[(first + count++) % NEV]; e = {}; e.size = sizeof(e); e.kind = kind; e.code = code; e.down = dn; e.device = dev; e.time = t;
    }
    void Buttons(uint32_t dev, double t) {
        uint32_t now = 0; if (focus) for (auto& s : src) if (s.on) now |= s.r.b & ~s.wait;
        uint32_t ch = now ^ held; held = now; for (int i = 0; ch; i++, ch >>= 1) if (ch & 1) Push(CHIRAL_IN_BUTTON, 1u << i, (now >> i & 1) != 0, dev, t);
    }
    // El ultimo usado. Con un mando de Sony y su copia emulada a la vez, gana el de Sony.
    void Used(uint32_t dev, double t) { if (!focus) return; bool sony = dev == CHIRAL_DEV_DUALSENSE || dev == CHIRAL_DEV_DUALSHOCK4; if (sony) sonyT = t; if (dev == CHIRAL_DEV_XBOX && t - sonyT < 0.1) return; device = dev; }
    static bool Moved(const Raw& r) { return r.lx * r.lx + r.ly * r.ly > 0.1f || r.rx * r.rx + r.ry * r.ry > 0.1f || r.l2 > 0.2f || r.r2 > 0.2f; }
    void Pad(int i, uint32_t dev, const Raw& r, double t) {
        Src& s = src[i]; if (!s.on) { s.on = true; s.dev = dev; s.wait = ~0u; } uint32_t was = s.r.b & ~s.wait;
        s.wait &= r.b; s.r = r; if (r.b & ~s.wait & ~was) padDev = dev; if ((r.b & ~s.wait & ~was) || Moved(r)) Used(dev, t); Buttons(dev, t);
    }
    void Gone(int i, double t) { Src& s = src[i]; if (!s.on) return; uint32_t d = s.dev; s = {}; Buttons(d, t); }
    void Focus(bool f, double t) {
        if (f == focus) return; focus = f; if (!f) blur = true;   // blur: para los atajos, aunque vuelva antes del fotograma siguiente
        if (f) { for (auto& s : src) s.wait = s.r.b; memset(waitk, 1, sizeof(waitk)); }
        else for (int k = 0; k < NKEYS; k++) if (down[k]) { down[k] = 0; Push(CHIRAL_IN_KEY, KeyCode(k), false, k < 256 ? CHIRAL_DEV_KEYBOARD : CHIRAL_DEV_MOUSE, t); }
        Buttons(padDev, t);   // al perder el foco, la suelta es del mando que pulso, no del teclado (Alt+Tab)
    }
    void Key(int k, bool dn, double t) {   // solo las vigiladas
        if (!focus || !watch[k]) return; if (waitk[k]) { if (!dn) waitk[k] = 0; return; } if (dn == (down[k] != 0)) return;
        down[k] = dn; Push(CHIRAL_IN_KEY, KeyCode(k), dn, k < 256 ? CHIRAL_DEV_KEYBOARD : CHIRAL_DEV_MOUSE, t);
    }
    void Watch(int k) { if (!watch[k]) { watch[k] = 1; waitk[k] = 1; } }
    void WatchAll() { if (!all) { all = true; for (int k = 0; k < NKEYS; k++) Watch(k); } }
    void Now(ChInput& o) const {   // lo de este momento, sin flancos
        o = {}; o.size = sizeof(o); o.device = device; o.buttons = held; float ml = 0, mr = 0;
        for (auto& s : src) if (s.on) { o.pads++; if (!focus) continue; const Raw& r = s.r;   // cada stick, entero, del mando que mas lo mueve
            float a = r.lx * r.lx + r.ly * r.ly, b = r.rx * r.rx + r.ry * r.ry; if (a > ml) { ml = a; o.lx = r.lx; o.ly = r.ly; } if (b > mr) { mr = b; o.rx = r.rx; o.ry = r.ry; }
            if (r.l2 > o.l2) o.l2 = r.l2; if (r.r2 > o.r2) o.r2 = r.r2; }
    }
    int Take(uint64_t frame, double t0, bool firstTime, ChInputEvent* out) {   // la foto de este fotograma y sus eventos, con la hora de ChFrame.time
        if (firstTime) count = 0; int n = count;
        Now(snap); snap.frame = frame; memset(kst, 0, sizeof(kst));
        for (int i = 0; i < n; i++) { ChInputEvent e = ring[(first + i) % NEV]; e.time -= t0; if (e.time < 0) e.time = 0; out[i] = e;
            if (e.kind == CHIRAL_IN_BUTTON) (e.down ? snap.pressed : snap.released) |= e.code; else if (e.kind == CHIRAL_IN_KEY) kst[KeyIndex(e.code)] |= e.down ? CHIRAL_KEY_PRESSED : CHIRAL_KEY_RELEASED; }
        for (int k = 0; k < NKEYS; k++) if (down[k]) kst[k] |= CHIRAL_KEY_DOWN;
        first = count = 0; return n;
    }
};

// ---- con candado, para los hilos y la API ----------------------------------------------------------------------------------
static SRWLOCK g_lock = SRWLOCK_INIT; static Core g_core; static volatile LONG g_on = 0, g_lostSaid = 0; static bool g_hasSnap = false;
static void (*g_say)(int, const char*, ...) = nullptr;
struct Lock { Lock() { AcquireSRWLockExclusive(&g_lock); } ~Lock() { ReleaseSRWLockExclusive(&g_lock); } };
static double Now() { static LARGE_INTEGER q = {}; LARGE_INTEGER t; if (!q.QuadPart) QueryPerformanceFrequency(&q); QueryPerformanceCounter(&t); return (double)t.QuadPart / (double)q.QuadPart; }

static int Step(uint64_t frame, double t0, ChInputEvent* out) {   // en el hilo del juego, antes de los mods. out: sitio para NEV
    int n; bool lost; { Lock l; n = g_core.Take(frame, t0, !g_hasSnap, out); g_hasSnap = true; lost = g_core.lost; }
    if (lost && !InterlockedExchange(&g_lostSaid, 1) && g_say) g_say(CHIRAL_LOG_WARN, "Input: too many events between two frames; the oldest were dropped."); return n;
}
static int State(ChInput* out, bool live) {
    if (!out || out->size < 16) return 0; uint32_t n = out->size; memset((uint8_t*)out + 4, 0, (n > 4096 ? 4096 : n) - 4); if (!g_on) return 0;
    ChInput s; { Lock l; if (live) g_core.Now(s); else if (g_hasSnap) { s = g_core.snap; if (!g_core.focus) { s.buttons = s.pressed = 0; s.lx = s.ly = s.rx = s.ry = s.l2 = s.r2 = 0; } } else return 0; }   // sin el juego delante puede no haber fotogramas: nada se queda pulsado
    if (n > sizeof(s)) n = sizeof(s); s.size = n; memcpy(out, &s, n); return 1;
}
static int KeyState(uint32_t code, bool live) { int k = KeyIndex(code); if (k < 0 || !g_on) return 0; Lock l; if (!g_core.watch[k]) { g_core.Watch(k); return 0; } return live ? (g_core.down[k] ? CHIRAL_KEY_DOWN : 0) : g_core.focus ? g_core.kst[k] : g_core.kst[k] & CHIRAL_KEY_RELEASED; }
static void WatchKey(uint32_t code) { int k = KeyIndex(code); if (k < 0) return; Lock l; g_core.Watch(k); }
static void WatchKeys() { Lock l; g_core.WatchAll(); }

// ---- mandos ----------------------------------------------------------------------------------------------------------------
static char g_path[8][260] = {}; static volatile LONG g_busy[8] = {}, g_logs = 0;
struct PadArg { HANDLE h; int i; bool ds4; };
static DWORD WINAPI SonyReader(LPVOID v) {   // espera sus informes hasta que se desconecta
    PadArg a = *(PadArg*)v; delete (PadArg*)v; static uint8_t bufs[8][1024]; uint8_t* b = bufs[a.i]; DWORD n = 0; const uint32_t dev = a.ds4 ? CHIRAL_DEV_DUALSHOCK4 : CHIRAL_DEV_DUALSENSE;   // por Bluetooth, los del DualShock 4 ocupan 547 bytes
    const char* nm = mandos::kDev[dev]; bool say = InterlockedIncrement(&g_logs) <= 40, any = false; Raw was = {};
    while (ReadFile(a.h, b, 1024, &n, nullptr)) { Raw r = {}; if (!mandos::Sony(b, n, a.ds4, was.b, r)) continue; if (any && !memcmp(&r, &was, sizeof(r))) continue; was = r; { Lock l; g_core.Pad(a.i, dev, r, Now()); }
        if (!any) { any = true; if (say) g_say(CHIRAL_LOG_INFO, "Input: %s connected (report %02X, %lu bytes).", nm, b[0], n); } }
    DWORD err = GetLastError(); { Lock l; g_core.Gone(a.i, Now()); } CloseHandle(a.h); if (say) g_say(CHIRAL_LOG_INFO, "Input: %s disconnected (%lu).", nm, err); Sleep(1000); InterlockedExchange(&g_busy[a.i], 0); return 0;
}
static void SonyFind() {   // abre los mandos de Sony que aun no se leen; los demas aparatos ni se abren
    GUID hid; HidD_GetHidGuid(&hid); HDEVINFO set = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE); if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA ifd = { sizeof(ifd), {}, 0, 0 };
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &hid, i, &ifd); i++) {
        DWORD need = 0; SetupDiGetDeviceInterfaceDetailW(set, &ifd, nullptr, 0, &need, nullptr); if (!need) continue; auto* det = (SP_DEVICE_INTERFACE_DETAIL_DATA_W*)malloc(need + 8); if (!det) continue; det->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (SetupDiGetDeviceInterfaceDetailW(set, &ifd, det, need, nullptr, nullptr)) {
            char p[260]; int k = 0; for (; k < 259 && det->DevicePath[k]; k++) p[k] = (char)tolower((int)(det->DevicePath[k] & 0x7F)); p[k] = 0;
            int slot = -1; bool have = !strstr(p, "054c"); for (int s = 0; s < 8 && !have; s++) { if (g_busy[s]) have = !strcmp(g_path[s], p); else if (slot < 0) slot = s; }
            HANDLE h = have || slot < 0 ? INVALID_HANDLE_VALUE : CreateFileW(det->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                HIDD_ATTRIBUTES a = {}; a.Size = sizeof(a); bool at = HidD_GetAttributes(h, &a) && a.VendorID == 0x054C, ds5 = at && (a.ProductID == 0x0CE6 || a.ProductID == 0x0DF2), ds4 = at && (a.ProductID == 0x05C4 || a.ProductID == 0x09CC || a.ProductID == 0x0BA0);
                PHIDP_PREPARSED_DATA pp = nullptr; HIDP_CAPS c = {}; if ((ds4 || ds5) && HidD_GetPreparsedData(h, &pp)) { if (HidP_GetCaps(pp, &c) != HIDP_STATUS_SUCCESS) c.UsagePage = 0; HidD_FreePreparsedData(pp); if (c.UsagePage && (c.UsagePage != 1 || c.InputReportByteLength > 1024)) ds4 = ds5 = false; }   // solo la parte de mando del aparato
                HANDLE t = nullptr; if (ds4 || ds5) { strcpy_s(g_path[slot], p); g_busy[slot] = 1; auto* arg = new PadArg{ h, slot, ds4 }; t = CreateThread(nullptr, 0, SonyReader, arg, 0, nullptr); if (!t) { delete arg; g_busy[slot] = 0; } }
                if (t) CloseHandle(t); else CloseHandle(h);
            }
        }
        free(det);
    }
    SetupDiDestroyDeviceInfoList(set);
}
static DWORD WINAPI SonyThread(LPVOID) { for (;;) { SonyFind(); Sleep(5000); } }
typedef DWORD(WINAPI* XiGetFn)(DWORD, void*);
static DWORD WINAPI XboxThread(LPVOID) {   // XInput no avisa: se pregunta cada 8 ms por los conectados y, por los demas, uno cada segundo (preguntar por uno que no esta es lento)
    HMODULE m = LoadLibraryExW(L"xinput1_4.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!m) m = LoadLibraryExW(L"xinput9_1_0.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    XiGetFn get = m ? (XiGetFn)GetProcAddress(m, "XInputGetState") : nullptr, ex = m ? (XiGetFn)GetProcAddress(m, (LPCSTR)100) : nullptr;   // ex: el mismo con el boton Guia, sin documentar; solo se usa para ese boton
    if (!get) { g_say(CHIRAL_LOG_WARN, "Input: this Windows has no XInput; Xbox pads will not be read."); return 0; }
    bool on[4] = {}; Raw was[4] = {}; int turn = 0; DWORD last = GetTickCount() - 1000;
    for (;;) {
        DWORD now = GetTickCount(); bool any = false; int ask = -1; if (now - last >= 1000) { last = now; ask = turn++ & 3; }
        for (int i = 0; i < 4; i++) {
            if (!on[i] && i != ask) continue; uint8_t x[64] = {}, y[64] = {}; bool ok = get(i, x) == ERROR_SUCCESS, fresh = ok != on[i];
            if (fresh) { on[i] = ok; was[i] = {}; if (InterlockedIncrement(&g_logs) <= 40) g_say(CHIRAL_LOG_INFO, "Input: Xbox pad %d %s.", i, ok ? "connected (real or emulated)" : "disconnected"); if (!ok) { Lock l; g_core.Gone(8 + i, Now()); } }
            if (!ok) continue; any = true; mandos::XiState s; memcpy(&s, x, sizeof(s)); if (ex && ex(i, y) == ERROR_SUCCESS) { mandos::XiState g; memcpy(&g, y, sizeof(g)); s.p.b |= g.p.b & 0x400; }
            Raw r = {}; mandos::Xbox(s.p, was[i].b, r); if (!fresh && !memcmp(&r, &was[i], sizeof(r))) continue; was[i] = r; Lock l; g_core.Pad(8 + i, CHIRAL_DEV_XBOX, r, Now());
        }
        Sleep(any ? 8 : 250);
    }
}

// ---- teclado, raton y foco ---------------------------------------------------------------------------------------------------
// La tecla se nombra por su sitio (codigo de teclado); Windows pregunta por VK, y el paso de uno a otro depende del idioma del teclado.
static uint8_t Vk(int i, HKL hk) {
    if (i == 0 || i == 128 || i == 0x54 || i == 0x7C || i == 128 + 0x2A || i == 128 + 0x36) return 0;   // no son teclas, o son otro nombre de Impr Pant, Tabulador y Mayus: contarian dos veces
    static const uint8_t mouse[5] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2 }; if (i >= 256) return mouse[i - 256];
    static const uint8_t num[13] = { VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9, 0, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, 0, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD0, VK_DECIMAL };
    if (i >= 0x47 && i <= 0x53 && num[i - 0x47]) return num[i - 0x47];   // el teclado numerico, solo con BloqNum: sin el, Windows lo confunde con las flechas
    UINT v = MapVirtualKeyExW(i < 128 ? (UINT)i : 0xE000u + (UINT)(i - 128), MAPVK_VSC_TO_VK_EX, hk); return v < 256 && (v == 0 || v > 6) ? (uint8_t)v : 0;
}
#ifndef ENTRADA_FOCO   // las pruebas y el visor ponen el suyo
static bool GameFocused(DWORD* tid) { static HWND was = nullptr; static DWORD pid = 0, t = 0; HWND w = GetForegroundWindow(); if (w != was || !w) { was = w; pid = 0; t = w ? GetWindowThreadProcessId(w, &pid) : 0; } *tid = t; return w && pid == GetCurrentProcessId(); }
#define ENTRADA_FOCO GameFocused
#endif
static DWORD WINAPI KeysThread(LPVOID) {
    static uint8_t vk[NKEYS]; static bool seen[NKEYS]; HKL hk = nullptr; DWORD mapT = 0; bool mapped = false; int turn = 0; bool focus = false;
    for (;;) {
        DWORD tid = 0; bool f = ENTRADA_FOCO(&tid); if (f != focus) { focus = f; Lock l; g_core.Focus(f, Now()); }
        if (!f) { Sleep(50); continue; }
        if (!mapped || GetTickCount() - mapT >= 1000) { mapT = GetTickCount(); HKL h = GetKeyboardLayout(tid); if (!mapped || h != hk) { if (mapped) { Lock l; double t = Now(); g_core.Focus(false, t); g_core.Focus(true, t); } hk = h;   // otro idioma: se suelta todo, que una tecla puede cambiar de sitio
                mapped = true; for (int i = 0; i < NKEYS; i++) vk[i] = Vk(i, h); } }
        bool whole = ++turn % 6 == 0, dn[NKEYS], ask[NKEYS]; uint8_t w[NKEYS]; { Lock l; memcpy(w, g_core.watch, sizeof(w)); }
        for (int i = 0; i < NKEYS; i++) { ask[i] = vk[i] && (w[i] || whole || i >= 256); dn[i] = ask[i] && (GetAsyncKeyState(vk[i]) & 0x8000) != 0; }   // las que nadie pidio, cada 50 ms: solo para saber si se usa el teclado
        { double t = Now(); Lock l; for (int i = 0; i < NKEYS; i++) if (ask[i]) { if (dn[i] && !seen[i]) g_core.Used(i < 256 ? CHIRAL_DEV_KEYBOARD : CHIRAL_DEV_MOUSE, t); seen[i] = dn[i]; if (w[i]) g_core.Key(i, dn[i], t); } }
        Sleep(8);
    }
}
static bool Start() {
    int n = 0; for (LPTHREAD_START_ROUTINE f : { SonyThread, XboxThread, KeysThread }) if (HANDLE t = CreateThread(nullptr, 0, f, nullptr, 0, nullptr)) { CloseHandle(t); n++; }
    InterlockedExchange(&g_on, n ? 1 : 0); return n == 3;
}

} // namespace entrada
