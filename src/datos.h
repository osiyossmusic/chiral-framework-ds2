// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// datos.h (H14): lo que cada mod guarda entre sesiones (data_get y data_set). Un archivo por mod, Chiral\Data\<id>.dat. Se lee entero la primera vez; lo escribe el hilo "disco".
// Formato: "CHDATA1\n", numero de claves, y de cada una: largo del nombre, largo del valor, nombre y valor. Al final, una suma para saber si esta entero.
// Un archivo que no se entiende se guarda aparte (.bad) antes de empezar otro: no se pierde nada en silencio.
#pragma once
#include <map>
#include <string>
#include "cargador.h"

namespace datos {
enum { MAXKEY = 64, MAXVALUE = 64 * 1024, MAXKEYS = 256, MAXALL = 1024 * 1024 };
struct Store { std::wstring path; std::map<std::string, std::string> v; size_t size = 0; bool dirty = false, ok = true; double at = 0, first = 0; int fails = 0; uint32_t ver = 0; };
static SRWLOCK g_lock = SRWLOCK_INIT; static Store* g_all[258] = {}; static bool g_off = false;   // no se liberan
static bool Key(const char* k) { size_t n = 0; if (!k) return false; for (; k[n]; n++) if (n >= MAXKEY || !(isalnum((unsigned char)k[n]) || k[n] == '.' || k[n] == '-' || k[n] == '_')) return false; return n > 0; }
static uint32_t Sum(const char* p, size_t n) { uint32_t h = 2166136261u; for (size_t i = 0; i < n; i++) h = (h ^ (uint8_t)p[i]) * 16777619u; return h; }
static std::string Pack(const std::map<std::string, std::string>& v) { std::string o = "CHDATA1\n"; auto u = [&](uint32_t x) { o.append((const char*)&x, 4); }; u((uint32_t)v.size()); for (auto& x : v) { u((uint32_t)x.first.size()); u((uint32_t)x.second.size()); o += x.first; o += x.second; } u(Sum(o.data(), o.size())); return o; }
static bool Unpack(const std::string& t, std::map<std::string, std::string>& v) {
    v.clear(); uint32_t n = 0, s = 0; size_t at = 8, end = t.size() - 4; if (t.size() < 16 || t.compare(0, 8, "CHDATA1\n")) return false; memcpy(&s, &t[end], 4); if (s != Sum(t.data(), end)) return false; auto u = [&](uint32_t& x) { if (end - at < 4) return false; memcpy(&x, &t[at], 4); at += 4; return true; }; if (!u(n) || n > MAXKEYS) return false;
    for (uint32_t i = 0; i < n; i++) { uint32_t a = 0, b = 0; if (!u(a) || !u(b) || a > MAXKEY || b > MAXVALUE || end - at < (size_t)a + b) return false; std::string k = t.substr(at, a); if (!Key(k.c_str()) || k.size() != a) return false; v[k] = t.substr(at + a, b); at += (size_t)a + b; } return at == end;
}
static int ReadAll(const std::wstring& p, std::string& out) {   // 1 leido, 0 no existe, -1 no se pudo
    out.clear(); HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) { DWORD e = GetLastError(); return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? 0 : -1; }
    LARGE_INTEGER z = {}; DWORD n = 0; bool ok = GetFileSizeEx(h, &z) && z.QuadPart <= 4 << 20; if (ok) { out.resize((size_t)z.QuadPart); ok = out.empty() || (ReadFile(h, &out[0], (DWORD)out.size(), &n, nullptr) && n == out.size()); } CloseHandle(h); return ok ? 1 : -1;
}
static Store* Open(ChMod m, const std::wstring& path, void (*say)(int, const char*, ...), const char* who) {   // con el candado
    if (g_all[m]) return g_all[m]; Store* s = new Store; s->path = path; std::string t; int r = ReadAll(path, t);
    if (r < 0) { s->ok = false; say(CHIRAL_LOG_WARN, "The data of %s could not be read: it starts empty, and the file is not touched.", who); }
    else if (r && !Unpack(t, s->v)) { s->v.clear(); std::wstring b = path + L".bad"; bool kept = MoveFileExW(path.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING) != 0; s->ok = kept; say(CHIRAL_LOG_WARN, "The data of %s was damaged: it starts empty%s.", who, kept ? ", and the old file is kept as .bad" : ""); }
    for (auto& x : s->v) s->size += x.first.size() + x.second.size(); return g_all[m] = s;
}
static int Get(Store* s, const char* key, void* out, uint32_t cap) { auto it = s->v.find(key); if (it == s->v.end()) return -1; size_t n = it->second.size(); if (out && cap) memcpy(out, it->second.data(), n < cap ? n : cap); return (int)n; }
static bool Set(Store* s, const char* key, const void* data, uint32_t size, double now) {
    if (!s->ok || (data && size > MAXVALUE)) return false; std::string fresh; if (data) fresh.assign((const char*)data, size);   // antes de tocar nada: si el mod da un puntero malo, falla aqui
    auto it = s->v.find(key); size_t was = it == s->v.end() ? 0 : it->first.size() + it->second.size(); if (!data) { if (it == s->v.end()) return true; s->v.erase(it); s->size -= was; }
    else { size_t k = strlen(key); if ((it == s->v.end() && s->v.size() >= MAXKEYS) || s->size - was + k + size > MAXALL) return false; if (it != s->v.end() && it->second.size() == size && it->second == fresh) return true; s->v[key].swap(fresh); s->size += k + size - was; }
    if (!s->dirty) s->first = now; s->dirty = true; s->at = now; s->ver++; return true;
}
// Desde el hilo "disco". -1 = no se pudo (se reintenta; a la quinta se deja)
static int Flush(ChMod m, double now) {
    std::string t; std::wstring p; uint32_t ver = 0; Store* s; { AcquireSRWLockShared(&g_lock); s = g_all[m]; bool go = s && s->dirty && s->ok && (now - s->at >= 0.3 || now - s->first >= 2); if (go) { t = Pack(s->v); p = s->path; ver = s->ver; } ReleaseSRWLockShared(&g_lock); if (!go) return 0; }
    CreateDirectoryW(p.substr(0, p.rfind(L'\\')).c_str(), nullptr); bool ok = cargador::Write(p, t); AcquireSRWLockExclusive(&g_lock); if (ok) { s->fails = 0; if (s->ver == ver) s->dirty = false; else s->first = now; } else { s->at = s->first = now + 1; if (++s->fails >= 5) s->ok = false; } ReleaseSRWLockExclusive(&g_lock); return ok ? 1 : -1;
}
} // namespace datos
