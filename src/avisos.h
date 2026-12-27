// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// avisos.h (H4): notify(). Una ventana propia, transparente y sin foco, encima del juego. El que avisa solo copia el texto a una cola: el hilo del juego nunca espera a la ventana.
// Hasta 3 a la vez, por orden de llegada, con el nombre del mod; un aviso nuevo del mismo mod sustituye al anterior. Nada en modo foto ni sin el juego delante.
#pragma once
#include <windows.h>
#include <objidl.h>
#include <algorithm>
#include <vector>
#include <string>
namespace Gdiplus { using std::min; using std::max; }
#include <gdiplus.h>
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "gdi32.lib")

namespace avisos {

struct Item { uint32_t mod; std::wstring who, text; double secs, end; };   // end 0 = esperando sitio
struct Queue {   // sin candados: el que llama lo tiene
    std::vector<Item> v; uint32_t ver = 0; enum { SHOW = 3, MAX = 11 };
    bool Add(uint32_t mod, const std::wstring& who, const std::wstring& text, double secs, double now) {
        for (auto& i : v) if (i.mod == mod) { i.text = text; i.who = who; i.secs = secs; if (i.end) i.end = now + secs; ver++; return true; }
        if (v.size() >= MAX) return false; v.push_back({ mod, who, text, secs, 0 }); Tick(now); return true;
    }
    void Tick(double now) {   // los que ya se enseñaron salen; los que esperan ocupan su sitio
        for (size_t i = 0; i < v.size();) if (v[i].end && now >= v[i].end) { v.erase(v.begin() + i); ver++; } else i++;
        for (size_t i = 0; i < v.size() && i < SHOW; i++) if (!v[i].end) { v[i].end = now + v[i].secs; ver++; }
    }
};
static std::wstring Wide(const char* s, size_t max) {   // de UTF-8, en una linea; lo que no se entiende sale como un rombo
    size_t n = strnlen(s, 4096); if (n == 4096) n--; if (n == 4095) while (n > 4091 && ((uint8_t)s[n] & 0xC0) == 0x80) n--; int k = MultiByteToWideChar(CP_UTF8, 0, s, (int)n, nullptr, 0); std::wstring w(k > 0 ? k : 0, L' '); if (k > 0) MultiByteToWideChar(CP_UTF8, 0, s, (int)n, &w[0], k);
    for (auto& c : w) if (c < 32 || c == 127) c = L' '; if (w.size() > max) { w.resize(max - 1); if (!w.empty() && w.back() >= 0xD800 && w.back() < 0xDC00) w.pop_back(); w += L'\u2026'; } return w;
}

static SRWLOCK g_lock = SRWLOCK_INIT; static Queue g_q; static HANDLE g_ev = nullptr; static volatile LONG g_started = 0;   // 1 en marcha, -1 no se puede
static bool (*g_hide)() = nullptr; static void (*g_say)(int, const char*, ...) = nullptr; static HWND g_wnd = nullptr;
static double Now() { return (double)GetTickCount64() / 1000.0; }

static void Paint(HWND v, HWND game, const std::vector<Item>& l) {
    using namespace Gdiplus; RECT r; if (!GetClientRect(game, &r) || r.bottom < 200) return; POINT o = { 0, 0 }; ClientToScreen(game, &o); float e = (std::min)(r.bottom / 1080.f, r.right / 1920.f);
    const int rowH = 74, W = 900, H = rowH * Queue::SHOW; int w = (int)(W * e), h = (int)(H * e); HDC scr = GetDC(nullptr), dc = CreateCompatibleDC(scr); BITMAPINFO bi = {}; bi.bmiHeader.biSize = sizeof(bi.bmiHeader); bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = -h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void* px = nullptr; HBITMAP bm = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &px, nullptr, 0) : nullptr;
    if (bm) {
        HGDIOBJ old = SelectObject(dc, bm);
        { Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, (BYTE*)px); Graphics g(&bmp); g.Clear(Color(0, 0, 0, 0)); g.ScaleTransform(e, e); g.SetSmoothingMode(SmoothingModeAntiAlias); g.SetTextRenderingHint(TextRenderingHintAntiAlias);
            Font fWho(L"Segoe UI", 16, FontStyleBold, UnitPixel), fMsg(L"Segoe UI", 23, FontStyleRegular, UnitPixel); SolidBrush back(Color(205, 8, 14, 22)), line(Color(255, 96, 196, 230)), white(Color(255, 245, 248, 250));
            StringFormat f(StringFormatFlagsNoWrap); f.SetTrimming(StringTrimmingEllipsisCharacter); float y = 0;
            for (auto& i : l) { RectF m1, m2; g.MeasureString(i.who.c_str(), -1, &fWho, RectF(0, 0, 840, 30), &f, &m1); g.MeasureString(i.text.c_str(), -1, &fMsg, RectF(0, 0, 840, 40), &f, &m2); float tw = (std::min)((std::max)(m1.Width, m2.Width) + 44, (float)W);
                g.FillRectangle(&back, 0.f, y, tw, 66.f); g.FillRectangle(&line, 0.f, y, 4.f, 66.f); g.DrawString(i.who.c_str(), -1, &fWho, RectF(18, y + 7, 860, 24), &f, &line); g.DrawString(i.text.c_str(), -1, &fMsg, RectF(17, y + 27, 865, 34), &f, &white); y += rowH; } }
        POINT p = { o.x + (int)(40 * e), o.y + (int)(230 * e) }, c = { 0, 0 }; SIZE z = { w, h }; BLENDFUNCTION bf = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA }; UpdateLayeredWindow(v, scr, &p, &z, dc, &c, 0, &bf, ULW_ALPHA);   // deja sitio encima para el aviso de otro mod
        SetWindowPos(v, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW); SelectObject(dc, old); DeleteObject(bm);
    }
    if (dc) DeleteDC(dc); ReleaseDC(nullptr, scr);
}
static DWORD WINAPI Thread(LPVOID) {   // duerme mientras no hay avisos
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); Gdiplus::GdiplusStartupInput gi; ULONG_PTR tok; HMODULE me = nullptr; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&Thread, &me);
    WNDCLASSW wc = {}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = me; wc.lpszClassName = L"ChiralNotify"; RegisterClassW(&wc); HWND v = nullptr;
    if (Gdiplus::GdiplusStartup(&tok, &gi, nullptr) == Gdiplus::Ok) v = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, wc.lpszClassName, L"", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, me, nullptr);
    if (!v) { InterlockedExchange(&g_started, -1); if (g_say) g_say(1, "Notify: the window could not be created; notices will only go to the log."); return 0; } g_wnd = v;
    bool shown = false; uint32_t ver = ~0u; RECT was = {}; std::vector<Item> l; bool any = false;
    for (;;) {
        MsgWaitForMultipleObjects(1, &g_ev, FALSE, any || shown ? 50 : INFINITE, QS_ALLINPUT); MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        uint32_t nv; AcquireSRWLockExclusive(&g_lock); g_q.Tick(Now()); nv = g_q.ver; any = !g_q.v.empty(); if (nv != ver) { l.assign(g_q.v.begin(), g_q.v.begin() + (std::min)(g_q.v.size(), (size_t)Queue::SHOW)); } ReleaseSRWLockExclusive(&g_lock);
        HWND w = any ? GetForegroundWindow() : nullptr; DWORD pid = 0; if (w) GetWindowThreadProcessId(w, &pid); bool ok = w && pid == GetCurrentProcessId() && !(g_hide && g_hide());
        if (!ok) { if (shown) { ShowWindow(v, SW_HIDE); shown = false; } continue; }
        RECT r = {}; GetWindowRect(w, &r); if (shown && nv == ver && EqualRect(&r, &was)) continue; Paint(v, w, l); shown = true; ver = nv; was = r;
    }
}
static bool Post(uint32_t mod, const std::wstring& who, const std::wstring& text, double secs) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT; InitOnceExecuteOnce(&once, [](PINIT_ONCE, PVOID, PVOID*) -> BOOL { g_ev = CreateEventW(nullptr, FALSE, FALSE, nullptr); HANDLE t = g_ev ? CreateThread(nullptr, 0, Thread, nullptr, 0, nullptr) : nullptr; if (t) CloseHandle(t); InterlockedCompareExchange(&g_started, t ? 1 : -1, 0); return TRUE; }, nullptr, nullptr);
    if (g_started < 0) return false; AcquireSRWLockExclusive(&g_lock); bool ok = g_q.Add(mod, who, text, secs, Now()); ReleaseSRWLockExclusive(&g_lock); if (ok) SetEvent(g_ev); return ok;
}

} // namespace avisos
