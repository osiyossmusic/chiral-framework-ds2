// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// ajustes.h (H5): textos .ini que comparten el jugador y los mods: los ajustes de cada mod y Binds.ini. Todo se lee y se cambia en memoria;
// escribir lo hace Flush, desde el hilo "disco" (chiral.cpp). Solo se toca la linea que cambia: comentarios, orden y saltos quedan igual.
// Un archivo que no se puede leer (bloqueado, UTF-16, enorme) no se escribe nunca.
#pragma once
#include <map>
#include "cargador.h"

namespace ajustes {

struct Loc { bool found = false; size_t a = 0, b = 0, line = 0, end = 0, at = std::string::npos; };   // [a,b): el valor; [line,end): su linea; at: donde va una linea nueva
static Loc Find(const std::string& t, const std::string& sec, const std::string& key, const char* comment) {
    Loc r; size_t p = t.compare(0, 3, "\xEF\xBB\xBF") ? 0 : 3; bool in = sec.empty(); if (in) r.at = p;
    while (p < t.size()) {
        size_t nl = t.find('\n', p), end = nl == std::string::npos ? t.size() : nl + 1, line = p; std::string l = atajos::Trim(t.substr(p, end - p)); p = end; if (l.empty()) continue;
        if (l[0] == '[') { size_t b = l.find(']'); bool was = in; in = !sec.empty() && b != std::string::npos && !_stricmp(atajos::Trim(l.substr(1, b - 1)).c_str(), sec.c_str()); if (in) r.at = end; if (was && sec.empty()) break; continue; }
        if (!in) continue; r.at = end; if (l[0] == ';' || l[0] == '#') continue;
        size_t eq = t.find('=', line); if (eq == std::string::npos || eq >= end || _stricmp(atajos::Trim(t.substr(line, eq - line)).c_str(), key.c_str())) continue;
        size_t a = eq + 1, b = t.find_first_of(comment, a); if (b == std::string::npos || b > end) b = end; while (a < b && isspace((unsigned char)t[a])) a++; while (b > a && isspace((unsigned char)t[b - 1])) b--;
        if (a == b) a = b = eq + 1; r.found = true; r.a = a; r.b = b; r.line = line; r.end = end; return r;
    }
    return r;
}
static void Put(std::string& t, const std::string& sec, const std::string& key, const std::string* val, const char* comment, const char* head) {   // val nulo: quitar la linea
    Loc l = Find(t, sec, key, comment); if (!val) { if (l.found) t.erase(l.line, l.end - l.line); return; }
    if (l.found) { t.replace(l.a, l.b - l.a, l.a == l.b && l.a && t[l.a - 1] == '=' ? " " + *val : *val); return; }
    if (t.empty()) { t = head; l = Find(t, sec, key, comment); }
    std::string s = key + " = " + *val + "\r\n"; size_t at = l.at; if (at == std::string::npos) { at = t.size(); s = (at && t[at - 1] != '\n' ? "\r\n\r\n[" : "\r\n[") + sec + "]\r\n" + s; } else if (at && t[at - 1] != '\n' && at != 3) s = "\r\n" + s;
    t.insert(at, s);
}

struct Stamp { FILETIME t = {}; uint64_t size = ~0ull; bool operator==(const Stamp& o) const { return size == o.size && t.dwLowDateTime == o.t.dwLowDateTime && t.dwHighDateTime == o.t.dwHighDateTime; } };
static Stamp StampOf(const std::wstring& p) { Stamp s; WIN32_FILE_ATTRIBUTE_DATA d; if (GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) { s.t = d.ftLastWriteTime; s.size = (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow; } return s; }
struct Edit { std::string sec, key, val; bool del; };
struct Store { std::wstring path; std::string text; bool ok = true; const char* head = ""; const char* comment = ";"; std::vector<Edit> dirty; double at = 0, first = 0; Stamp stamp; int fails = 0; };   // ok: se puede escribir
static SRWLOCK g_lock = SRWLOCK_INIT;   // de todos los Store; nunca con un archivo abierto
struct Lock { Lock() { AcquireSRWLockExclusive(&g_lock); } ~Lock() { ReleaseSRWLockExclusive(&g_lock); } };

static Store* Open(const std::wstring& path, const char* head, const char* comment) { Store* s = new Store; s->path = path; s->head = head; s->comment = comment; s->stamp = StampOf(path); s->ok = cargador::Read(path, s->text) >= 0; return s; }
static bool Get(Store* s, const std::string& sec, const std::string& key, std::string& v) { Lock k; Loc l = Find(s->text, sec, key, s->comment); if (l.found) v = s->text.substr(l.a, l.b - l.a); return l.found; }
static bool Set(Store* s, const std::string& sec, const std::string& key, const std::string* v) {
    Lock k; if (v && s->text.size() > 256 * 1024) return false; Put(s->text, sec, key, v, s->comment, s->head); if (!s->ok) return true; if (s->dirty.empty()) s->first = entrada::Now();   // el mas viejo sin guardar
    for (size_t i = 0; i < s->dirty.size(); i++) if (!_stricmp(s->dirty[i].sec.c_str(), sec.c_str()) && !_stricmp(s->dirty[i].key.c_str(), key.c_str())) { s->dirty.erase(s->dirty.begin() + i); break; }
    s->dirty.push_back({ sec, key, v ? *v : "", !v }); s->at = entrada::Now(); return true;
}
static void Apply(Store* s, std::string& t, const std::vector<Edit>& e) { for (auto& x : e) Put(t, x.sec, x.key, x.del ? nullptr : &x.val, s->comment, s->head); }
// Desde el hilo "disco". 1 escrito, 0 nada que hacer, -1 no se pudo (se reintenta; a la quinta se deja). Si el jugador lo cambio mientras tanto, se parte de lo suyo.
static int Flush(Store* s, double quiet) {
    std::vector<Edit> e; std::string t; { Lock k; if (s->dirty.empty() || !s->ok || (entrada::Now() - s->at < quiet && entrada::Now() - s->first < 5)) return 0; e.swap(s->dirty); t = s->text; }
    bool ok = true; if (!(StampOf(s->path) == s->stamp)) { ok = cargador::Read(s->path, t) >= 0; if (ok) Apply(s, t, e); } ok = ok && cargador::Write(s->path, t);
    Lock k; if (ok) { s->fails = 0; s->stamp = StampOf(s->path); Apply(s, t, s->dirty); s->text = t; return 1; }
    e.insert(e.end(), s->dirty.begin(), s->dirty.end()); s->dirty = e; s->at = s->first = entrada::Now(); if (++s->fails >= 5) { s->ok = false; s->dirty.clear(); } return -1;
}
static bool Changed(Store* s) {   // con DevMode: el jugador lo guardo con el juego abierto
    { Lock k; if (!s->dirty.empty() || !s->ok) return false; } Stamp n = StampOf(s->path); if (n == s->stamp || n.size == ~0ull) return false; std::string t; if (cargador::Read(s->path, t) != 1) return false; Lock k; if (!s->dirty.empty()) return false; s->text = t; s->stamp = n; return true;
}

// Lo que piden los mods: "nombre" o "Seccion.nombre"
static bool Key(const char* k, std::string& sec, std::string& key) {
    if (!k) return false; sec.clear(); key.clear(); for (; *k; k++) { if (*k == '.') { if (!sec.empty() || key.empty()) return false; sec = key; key.clear(); } else { if (!(isalnum((unsigned char)*k) || *k == '-' || *k == '_') || key.size() >= 48) return false; key += *k; } } return !key.empty();
}
static bool Utf8Ok(const std::string& s) { return s.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.c_str(), (int)s.size(), nullptr, 0) > 0; }
static bool Value(const char* v, std::string& out) { size_t n = strnlen(v, 1025); if (n > 1024) return false; for (size_t i = 0; i < n; i++) if ((unsigned char)v[i] < 32 && v[i] != '\t') return false; else if (v[i] == ';') return false; out = atajos::Trim(std::string(v, n)); return Utf8Ok(out); }
static bool Number(const std::string& s, double& d) {
    if (!_stricmp(s.c_str(), "on") || !_stricmp(s.c_str(), "yes") || !_stricmp(s.c_str(), "true")) { d = 1; return true; } if (!_stricmp(s.c_str(), "off") || !_stricmp(s.c_str(), "no") || !_stricmp(s.c_str(), "false")) { d = 0; return true; }
    if (s.empty()) return false; char* e; double x = strtod(s.c_str(), &e); if (*e || x != x || x - x != 0) return false; d = x; return true;
}
static std::string NumText(double d) { char t[40]; if (d == (double)(long long)d && d < 1e15 && d > -1e15) sprintf_s(t, "%lld", (long long)d); else { sprintf_s(t, "%.10g", d); if (strtod(t, nullptr) != d) sprintf_s(t, "%.17g", d); } return t; }

} // namespace ajustes
