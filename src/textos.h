// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// textos.h (H14): textos que se quedan en pantalla (text_set): en un punto, en una esquina, sobre un sitio del mundo o sobre un personaje.
// - Cada texto es una ventanita propia, transparente y sin foco, como los avisos: se pinta una vez y despues solo se mueve. El hilo del juego solo apunta donde va cada uno; nunca espera a las ventanas.
// - Nada en modo foto, cinematicas y cargas, ni sin el juego delante. Si el juego deja de dar fotogramas medio segundo, se esconden.
#pragma once
#include "avisos.h"
#include "camara.h"
#include "actor.h"

namespace textos {
enum { MAXID = 16, MAXALL = 64, MAXWORLD = 8, MAXTEXT = 200, MAXLINES = 4 };
struct T { ChMod mod; uint32_t id, ver; std::wstring text; ChText w; double end; uint64_t n; float x, y; bool on; };   // x, y, on: lo pone el hilo del juego
static SRWLOCK g_lock = SRWLOCK_INIT; static std::vector<T> g_all; static uint64_t g_next = 1; static uint32_t g_vers = 0; static HANDLE g_ev = nullptr; static volatile LONG g_started = 0, g_tick = 0; static bool g_off = false; static HWND g_test = nullptr;   // g_test: solo en las pruebas

static bool World(const ChText& w) { return w.anchor == CHIRAL_TEXT_WORLD || w.anchor == CHIRAL_TEXT_ACTOR; }
static std::wstring Lines(const char* s) {   // hasta 4 lineas y 200 letras
    std::wstring r; int lines = 1; size_t n = strnlen(s, 4000), a = 0; while (a <= n && lines <= MAXLINES) { const char* e = (const char*)memchr(s + a, '\n', n - a); size_t b = e ? (size_t)(e - s) : n; std::string l(s + a, b - a); if (lines > 1) r += L'\n'; if (!l.empty()) r += avisos::Wide(l.c_str(), MAXTEXT); if (!e) break; a = b + 1; lines++; }
    if (r.size() > MAXTEXT) { r.resize(MAXTEXT - 1); if (r.back() >= 0xD800 && r.back() < 0xDC00) r.pop_back(); r += L'\u2026'; } return r;
}
static const char* Bad(const ChText& w) {
    if (w.size < sizeof(ChText)) return "its size is not set"; if (w.anchor > CHIRAL_TEXT_ACTOR || w.corner > CHIRAL_CORNER_BOTTOM_RIGHT) return "its anchor or corner is not valid"; for (float f : { w.x, w.y, w.scale, w.height, w.max_distance, w.seconds }) if (!isfinite(f)) return "a number is not valid";
    if (w.scale != 0 && !(w.scale >= 0.75f && w.scale <= 2)) return "scale goes from 0.75 to 2"; if (w.max_distance < 0 || w.max_distance > 300) return "max_distance goes up to 300"; if (w.seconds < 0) return "seconds cannot be negative"; if (w.anchor == CHIRAL_TEXT_WORLD && !rayo::Good(w.pos)) return "its place is not valid"; if (w.anchor == CHIRAL_TEXT_ACTOR && !w.actor) return "it has no character"; return nullptr;
}
static DWORD WINAPI Thread(LPVOID);
static int Set(ChMod m, uint32_t id, const char* text, const ChText* where, const char** why) {
    *why = nullptr; if (!text) { AcquireSRWLockExclusive(&g_lock); bool any = false; for (size_t i = 0; i < g_all.size();) if (g_all[i].mod == m && (!id || g_all[i].id == id)) { g_all.erase(g_all.begin() + i); any = true; } else i++; ReleaseSRWLockExclusive(&g_lock); if (any && g_ev) SetEvent(g_ev); return 1; }
    if (id < 1 || id > MAXID) { *why = "its number goes from 1 to 16"; return 0; } std::wstring t = Lines(text); ChText w = {}; if (where) { memcpy(&w, where, where->size < sizeof(w) ? where->size : sizeof(w)); *why = Bad(w); if (*why) return 0; w.size = sizeof(w); }
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT; InitOnceExecuteOnce(&once, [](PINIT_ONCE, PVOID, PVOID*) -> BOOL { g_ev = CreateEventW(nullptr, FALSE, FALSE, nullptr); HANDLE h = g_ev ? CreateThread(nullptr, 0, Thread, nullptr, 0, nullptr) : nullptr; if (h) CloseHandle(h); InterlockedCompareExchange(&g_started, h ? 1 : -1, 0); return TRUE; }, nullptr, nullptr); if (g_started < 0) { *why = "its window could not be created"; return 0; }
    double now = avisos::Now(); struct L { L() { AcquireSRWLockExclusive(&g_lock); } ~L() { ReleaseSRWLockExclusive(&g_lock); } } l; T* o = nullptr; int world = 0; for (auto& x : g_all) { if (x.mod == m && x.id == id) o = &x; else world += World(x.w); }
    if (!o && !where) { *why = "a new text needs to know where it goes"; return 0; } if (!o && g_all.size() >= MAXALL) { *why = "there are too many already"; return 0; } if (where && World(w) && world >= MAXWORLD) { *why = "there are already 8 in the world"; return 0; }
    if (!o) { g_all.push_back({}); o = &g_all.back(); o->mod = m; o->id = id; o->n = g_next++; } if (!where) w = o->w;
    if (o->text != t || o->w.color != w.color || o->w.scale != w.scale || !o->ver) o->ver = ++g_vers; if (where && (o->w.anchor != w.anchor || o->w.actor != w.actor || memcmp(o->w.pos, w.pos, 24))) { if (World(o->w) != World(w) || o->w.anchor != w.anchor) o->on = false; }
    o->text = t; o->w = w; if (where || w.seconds > 0) o->end = w.seconds > 0 ? now + w.seconds : 0; SetEvent(g_ev); return 1;
}
static void CancelMod(ChMod m) { const char* w; Set(m, 0, nullptr, nullptr, &w); }
// En el hilo del juego: donde cae cada uno
static void Step() {
    AcquireSRWLockShared(&g_lock); bool any = !g_all.empty(); ReleaseSRWLockShared(&g_lock); if (!any) return; uint64_t fl = sam::g_flags(); const uint64_t hide = CHIRAL_ST_PHOTO_MODE | CHIRAL_ST_CUTSCENE | CHIRAL_ST_LOADING; ChCamera c = { sizeof(c) }; int cam = 0; AcquireSRWLockExclusive(&g_lock);
    for (auto& t : g_all) {
        bool on = !(fl & hide) && (t.w.when == CHIRAL_WHEN_ALWAYS || (fl & (t.w.when ? t.w.when : CHIRAL_ST_PLAYING | CHIRAL_ST_MODAL))); t.x = t.w.x; t.y = t.w.y;
        if (on && World(t.w)) { double p[3]; if (!cam) cam = camara::Read(c) ? 1 : -1; bool ok = cam == 1; if (t.w.anchor == CHIRAL_TEXT_WORLD) { memcpy(p, t.w.pos, 24); p[2] += t.w.height; } else { ok = ok && actor::Head(t.mod, t.w.actor, p); p[2] += t.w.height > 0 ? t.w.height : 1.85; } float xy[2]; on = ok && sam::Far(p, c.pos) <= (t.w.max_distance > 0 ? t.w.max_distance : 50) && camara::Project(c, p, xy) == 1; if (on) { t.x = xy[0]; t.y = xy[1]; } }
        t.on = on;
    } ReleaseSRWLockExclusive(&g_lock); InterlockedExchange(&g_tick, (LONG)(GetTickCount() | 1)); if (g_ev) SetEvent(g_ev);
}
// ---- las ventanas ----
struct Win { uint64_t n = 0; HWND h = nullptr; uint32_t ver = 0; float e = 0; int w = 0, ht = 0, x = 0, y = 0; bool shown = false, used = false; };
static bool Paint(Win& v, const T& t, float e) {   // e: tamano de la pantalla respecto a 1080
    using namespace Gdiplus; float s = e * (t.w.scale > 0 ? t.w.scale : 1); HDC scr = GetDC(nullptr), dc = CreateCompatibleDC(scr); bool ok = false; StringFormat f; const float top = 1920 * 0.9f * e; f.SetAlignment(StringAlignmentCenter); Font font(L"Segoe UI", 23 * s, FontStyleBold, UnitPixel); RectF m; { Bitmap b(8, 8, PixelFormat32bppPARGB); Graphics g(&b); g.MeasureString(t.text.c_str(), -1, &font, RectF(0, 0, top, 2000), &f, &m); }
    int w = (int)(m.Width + 16 * s) + 1, h = (int)(m.Height + 8 * s) + 1; if (w > 4000) w = 4000; BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; void* px = nullptr; HBITMAP bm = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &px, nullptr, 0) : nullptr;
    if (bm) {
        HGDIOBJ old = SelectObject(dc, bm); { Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)px); Graphics g(&bmp); g.Clear(Color(0, 0, 0, 0)); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAlias); SolidBrush back(Color(120, 8, 14, 22)), dark(Color(200, 0, 0, 0)); uint32_t c = t.w.color ? t.w.color : 0xF5F8FA; SolidBrush ink(Color(255, (BYTE)(c >> 16), (BYTE)(c >> 8), (BYTE)c));
            g.FillRectangle(&back, 0, 0, w, h); RectF r(0, 4 * s, (float)w, (float)h); RectF q = r; q.Offset(1.5f * s, 1.5f * s); g.DrawString(t.text.c_str(), -1, &font, q, &f, &dark); g.DrawString(t.text.c_str(), -1, &font, r, &f, &ink); }
        POINT c0 = { 0, 0 }; SIZE z = { w, h }; BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA }; ok = UpdateLayeredWindow(v.h, scr, nullptr, &z, dc, &c0, 0, &bf, ULW_ALPHA) != 0; SelectObject(dc, old); DeleteObject(bm); v.w = w; v.ht = h; v.e = e; v.ver = t.ver;
    } if (dc) DeleteDC(dc); ReleaseDC(nullptr, scr); return ok;
}
static DWORD WINAPI Thread(LPVOID) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); Gdiplus::GdiplusStartupInput gi; ULONG_PTR tok; if (Gdiplus::GdiplusStartup(&tok, &gi, nullptr) != Gdiplus::Ok) { InterlockedExchange(&g_started, -1); return 0; }
    HMODULE me = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&Thread, &me); WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = me; wc.lpszClassName = L"ChiralText"; RegisterClassW(&wc); static Win win[MAXALL]; std::vector<T> l; bool shown = false;
    for (;;) {
        MsgWaitForMultipleObjects(1, &g_ev, FALSE, shown || !l.empty() ? 100 : INFINITE, QS_ALLINPUT); MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); double now = avisos::Now();
        AcquireSRWLockExclusive(&g_lock); for (size_t i = 0; i < g_all.size();) if (g_all[i].end > 0 && now >= g_all[i].end) g_all.erase(g_all.begin() + i); else i++; l = g_all; ReleaseSRWLockExclusive(&g_lock);
        HWND w = nullptr; DWORD pid = 0; RECT r = {}; POINT o = {}; bool ok = false; if (!l.empty()) { w = g_test ? g_test : GetForegroundWindow(); if (w) GetWindowThreadProcessId(w, &pid); ok = w && pid == GetCurrentProcessId() && g_tick && (LONG)(GetTickCount() - (DWORD)g_tick) < 500 && GetClientRect(w, &r) && r.bottom >= 200; if (ok) ClientToScreen(w, &o); } float e = ok ? (std::min)(r.bottom / 1080.f, r.right / 1920.f) : 1; float corner[4] = { 470, 40, 40, 40 }; for (auto& v : win) v.used = false; bool any = false;   // arriba a la izquierda, debajo de los avisos
        for (auto& t : l) {
            Win* v = nullptr; for (auto& x : win) if (x.n == t.n) v = &x; if (!v) for (auto& x : win) if (!x.n) { v = &x; v->n = t.n; v->ver = 0; break; } if (!v) for (auto& x : win) { bool alive = false; for (auto& y : l) alive |= y.n == x.n; if (!alive) { v = &x; v->n = t.n; v->ver = 0; break; } } if (!v) continue;
            v->used = true; bool on = ok && t.on && !t.text.empty(); if (!on) { if (v->shown) { ShowWindow(v->h, SW_HIDE); v->shown = false; } continue; }
            if (!v->h) { v->h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, wc.lpszClassName, L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, me, nullptr); if (!v->h) continue; } if ((v->ver != t.ver || v->e != e) && !Paint(*v, t, e)) continue;
            int x, y; if (t.w.anchor == CHIRAL_TEXT_CORNER) { int c = t.w.corner & 3; float& at = corner[c]; x = c & 1 ? r.right - (int)(40 * e) - v->w : (int)(40 * e); y = c & 2 ? r.bottom - (int)(at * e) - v->ht : (int)(at * e); at += v->ht / e + 6; } else { x = (int)(t.x * r.right) - v->w / 2; y = (int)(t.y * r.bottom) - (World(t.w) ? v->ht : v->ht / 2); } x += o.x; y += o.y;
            if (!v->shown || x != v->x || y != v->y) { SetWindowPos(v->h, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE | (v->shown ? SWP_NOZORDER : SWP_SHOWWINDOW)); v->x = x; v->y = y; v->shown = true; } any = true;
        }
        for (auto& v : win) if (!v.used && v.n) { if (v.shown) ShowWindow(v.h, SW_HIDE); v.shown = false; v.n = 0; } shown = any;
    }
}
} // namespace textos
