// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// informe.h (H13): Chiral\Report.txt, un resumen corto para pegar cuando alguien pide ayuda: versiones, piezas, mods, ganchos y los ultimos avisos. Lo escribe el hilo "disco" cuando cambia.
// No lleva rutas, ni nombres de usuario, ni nada de la cuenta o de la partida. Se incluye dentro de chiral.cpp, despues de lua_mod.h.
#pragma once
namespace informe {
static std::string g_was; static std::vector<std::string> g_failed; static SRWLOCK g_lock = SRWLOCK_INIT;
static void Failed(const char* folder) { AcquireSRWLockExclusive(&g_lock); g_failed.push_back(folder); ReleaseSRWLockExclusive(&g_lock); }
static void Add(std::string& o, const char* fmt, ...) { char t[600]; va_list a; va_start(a, fmt); _vsnprintf_s(t, _TRUNCATE, fmt, a); va_end(a); o += t; o += "\r\n"; }
static void Files(std::string& o) {   // los .asi y las DLL de la carpeta del juego que ya estan dentro: solo el nombre del archivo
    static HMODULE m[2048]; DWORD need = 0; wchar_t dir[1024]; wcscpy_s(dir, g_dir); wchar_t* s = wcsrchr(dir, L'\\'); if (!s || !K32EnumProcessModules(GetCurrentProcess(), m, sizeof(m), &need)) return; s[1] = 0; size_t n = wcslen(dir); std::vector<std::string> v;
    static const wchar_t* const proxy[] = { L"dinput8.dll", L"version.dll", L"winmm.dll", L"wininet.dll", L"winhttp.dll", L"dsound.dll", L"d3d12.dll", L"dxgi.dll", L"xinput1_4.dll", L"bink2w64.dll" };
    for (DWORD i = 0; i < need / sizeof(m[0]) && i < 2048; i++) { wchar_t p[1024]; DWORD k = GetModuleFileNameW(m[i], p, _countof(p)); if (!k || k >= _countof(p) || _wcsnicmp(p, dir, n)) continue; const wchar_t* b = wcsrchr(p, L'\\') + 1; size_t q = wcslen(b); bool is = q > 4 && !_wcsicmp(b + q - 4, L".asi"); for (auto* x : proxy) is |= !_wcsicmp(b, x); if (is) v.push_back(cargador::Utf8(b)); }
    std::sort(v.begin(), v.end()); std::string l; for (auto& x : v) l += (l.empty() ? "" : ", ") + x; Add(o, "ASI files and loader: %s", l.empty() ? "none seen" : l.c_str());
}
static std::string Text() {
    std::string o; Add(o, "Chiral Framework report. Copy all of it when you ask for help. Chiral puts no personal data in it."); Add(o, "");
    Add(o, "Chiral %s%s%s", g_chiralVer, CHIRAL_BUILD, g_dev ? ", DevMode on" : ""); Add(o, "DS2.exe %s", g_gameVer);
    { typedef LONG(WINAPI* VerFn)(OSVERSIONINFOW*); OSVERSIONINFOW w = { sizeof(w) }; VerFn f = (VerFn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"); if (f && !f(&w)) Add(o, "Windows %lu.%lu.%lu", w.dwMajorVersion, w.dwMinorVersion, w.dwBuildNumber); } Files(o);
    static const char* const f[] = { "frame", "states", "ship", "screen", "sam", "action", "input", "symbols", "mods", "mod_signatures", "binds", "notify", "config", "lua", "hide", "events", "teleport", "hooks", "online", "structures", "messages", "sounds", "entities", "health", "weather", "orders", "cargo", "saves", "actors", "walk", "hits", "attacks", "enemies", "marks", "bones", "load", "camera", "rays", "texts", "data" };
    std::string on, off, wait; for (auto* n : f) { int r = ApiFeature(n); std::string& d = r == 1 ? on : r ? off : wait; d += d.empty() ? "" : ", "; d += n; }
    Add(o, ""); Add(o, "Working: %s", on.c_str()); if (!wait.empty()) Add(o, "Not yet: %s", wait.c_str()); Add(o, "Off: %s", off.empty() ? "none" : off.c_str());
    { int miss = 0; std::string l; for (auto& s : g_sigs) if (s.how == firmas::H_NONE) { miss++; if (l.size() < 400) l += " " + s.name; } Add(o, "Signatures: %d of %d%s%s", (int)g_sigs.size() - miss, (int)g_sigs.size(), miss ? "; missing:" : "", l.c_str()); }
    Add(o, ""); Add(o, "Mods:"); std::vector<ModRec> v; AcquireSRWLockShared(&g_modsLock); for (auto* m : g_mods) v.push_back(*m); ReleaseSRWLockShared(&g_modsLock);
    std::vector<guion::Mod*> lua; AcquireSRWLockShared(&guion::g_lock); lua = guion::g_all; ReleaseSRWLockShared(&guion::g_lock);
    for (size_t i = 0; i < v.size(); i++) { LONG h = fotograma::Hold((ChMod)i + 1); const char* st = h < 0 ? "DID NOT LOAD" : h ? "loading" : "ok"; for (auto* m : lua) if (m->id == i + 1 && m->state < 0) st = "its Lua STOPPED"; Add(o, "  %s %s: %s", v[i].id, v[i].version[0] ? v[i].version : "(no version)", st); } if (v.empty()) Add(o, "  none");
    { AcquireSRWLockShared(&g_lock); auto bad = g_failed; ReleaseSRWLockShared(&g_lock); for (auto& b : bad) Add(o, "  folder %s: NOT LOADED", b.c_str()); }
    { std::vector<std::string> h; ganchos::List(h); Add(o, ""); Add(o, "Hooks: %d", (int)h.size()); for (auto& x : h) Add(o, "  %s", x.c_str()); }
    Add(o, ""); Add(o, "Last warnings and errors:"); EnterCriticalSection(&g_logCs); int n = g_lastN < (int)_countof(g_lastLog) ? g_lastN : (int)_countof(g_lastLog); for (int i = g_lastN - n; i < g_lastN; i++) { o += "  "; o += g_lastLog[i % _countof(g_lastLog)]; o += "\r\n"; } LeaveCriticalSection(&g_logCs); if (!n) Add(o, "  none"); return o;
}
static void Write() { std::string t = Text(); if (t == g_was) return; if (cargador::Write(std::wstring(g_dir) + L"\\Report.txt", t)) g_was = t; }
} // namespace informe
