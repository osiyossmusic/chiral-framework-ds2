// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// Chiral Framework, H1: lee las firmas (Signatures\DS2-<version>.ini, Signatures\user\*.ini y Mods\<mod>\signatures.ini) y las busca en la imagen del juego.
// Sin nada del juego fijo aqui: trabaja sobre cualquier imagen PE ya cargada en memoria (el juego, o DS2.exe cargado como imagen en las pruebas).
// Orden por firma: cache -> pista (rva=, site=) -> busqueda completa en .text (en hilos, como mucho kScanMs). Una firma sin resultado unico se apaga sola.
// Tolerancia: otro mod puede haber puesto un salto (E9 + 4 bytes) dentro de la firma; en la pista y en la cache se acepta uno, y se anota.
// Plan: docs/PLAN-FASE1.md, seccion 4. Prueba: pruebas/probar_chiral_firmas.bat.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <algorithm>

namespace firmas {

enum Kind { K_CODE, K_RIP, K_CLASS };
enum How { H_NONE, H_CACHE, H_HINT, H_SCAN };
static DWORD kScanMs = 3000;   // las de los mods tienen algo mas: mientras se buscan no espera nadie mas que ellos

struct Sig {
    std::string name, from;               // from: archivo del que sale (el oficial o uno de user\)
    int kind = K_CODE;
    std::vector<int> pat;                 // -1 = ?? (cualquier byte)
    std::string rtti; uint32_t sub = 0;   // K_CLASS
    int at = 0; int32_t extra = 0;        // K_RIP: disp32 en site+at; destino = site+at+4+disp+extra
    uint32_t hint = 0, site = 0;          // pistas: rva del resultado y, en K_RIP, de la instruccion
    uint32_t def = 0;                     // huella de la definicion (sin pistas): la cache solo vale si no cambio
    // resultado
    uint32_t rva = 0, siteFound = 0; int how = H_NONE, count = 0; bool patched = false; std::string why;
};

struct Sec { char n[9]; uint32_t va, vs, ch; };
struct Image {
    const uint8_t* b = nullptr; uint32_t size = 0, stamp = 0; std::vector<Sec> secs; Sec text{};
    bool Open(const void* base) {
        b = (const uint8_t*)base; if (!b) return false;
        __try {
            auto dos = (const IMAGE_DOS_HEADER*)b; if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
            auto nt = (const IMAGE_NT_HEADERS64*)(b + dos->e_lfanew); if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;
            size = nt->OptionalHeader.SizeOfImage; stamp = nt->FileHeader.TimeDateStamp;
            auto s = IMAGE_FIRST_SECTION(nt); secs.clear();
            for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) { Sec x{}; memcpy(x.n, s[i].Name, 8); x.va = s[i].VirtualAddress; x.vs = s[i].Misc.VirtualSize; x.ch = s[i].Characteristics; secs.push_back(x); if (!strcmp(x.n, ".text")) text = x; }
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
        return text.vs != 0;
    }
    bool InText(uint32_t r, size_t n) const { return r >= text.va && (uint64_t)r + n <= (uint64_t)text.va + text.vs; }
    static bool Data(const Sec& s) { return (s.ch & IMAGE_SCN_MEM_READ) && !(s.ch & IMAGE_SCN_MEM_EXECUTE) && !(s.ch & IMAGE_SCN_MEM_DISCARDABLE); }
    bool In(uint32_t r, size_t n) const { for (auto& s : secs) if (r >= s.va && (uint64_t)r + n <= (uint64_t)s.va + s.vs) return true; return false; }
};

// ---- lectura del .ini --------------------------------------------------------------------------------------------
static std::string Trim(std::string s) { size_t a = s.find_first_not_of(" \t\r\n"), z = s.find_last_not_of(" \t\r\n"); return a == std::string::npos ? "" : s.substr(a, z - a + 1); }
static bool ParsePat(const std::string& t, std::vector<int>& out) {
    out.clear(); size_t i = 0;
    while (i < t.size()) {
        if (t[i] == ' ' || t[i] == '\t') { i++; continue; }
        if (i + 1 >= t.size()) return false;
        if (t[i] == '?' && t[i + 1] == '?') { out.push_back(-1); i += 2; continue; }
        auto hx = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
        int h = hx(t[i]), l = hx(t[i + 1]); if (h < 0 || l < 0) return false; out.push_back(h * 16 + l); i += 2;
    }
    int fixed = 0; for (int b : out) fixed += b >= 0; return fixed >= 6;
}
// Una linea "Nombre = tipo ; patron o RTTI ; clave=valor ; ...". Devuelve false y deja el motivo en err si no vale.
static bool ParseLine(const std::string& line, Sig& s, std::string& err) {
    std::vector<std::string> f; size_t p = 0;
    for (size_t q; (q = line.find(';', p)) != std::string::npos; p = q + 1) f.push_back(Trim(line.substr(p, q - p)));
    f.push_back(Trim(line.substr(p)));
    size_t eq = f[0].find('='); if (eq == std::string::npos || f.size() < 2) { err = "expected 'Name = kind ; pattern ; ...'"; return false; }
    s = Sig(); s.name = Trim(f[0].substr(0, eq)); std::string k = Trim(f[0].substr(eq + 1));
    if (s.name.empty()) { err = "empty name"; return false; }
    if (k == "code") s.kind = K_CODE; else if (k == "rip") s.kind = K_RIP; else if (k == "class") s.kind = K_CLASS; else { err = "unknown kind '" + k + "'"; return false; }
    if (s.kind == K_CLASS) { s.rtti = f[1]; if (s.rtti.size() < 5 || s.rtti.compare(0, 2, ".?") != 0) { err = "bad RTTI name"; return false; } }
    else if (!ParsePat(f[1], s.pat)) { err = "bad pattern (hex bytes and ??, at least 6 fixed)"; return false; }
    for (size_t i = 2; i < f.size(); i++) {
        if (f[i].empty()) continue; size_t e = f[i].find('='); if (e == std::string::npos) { err = "bad field '" + f[i] + "'"; return false; }
        std::string key = Trim(f[i].substr(0, e)), v = Trim(f[i].substr(e + 1)); long long n = strtoll(v.c_str(), nullptr, 0);
        if (key == "rva") s.hint = (uint32_t)n; else if (key == "site") s.site = (uint32_t)n; else if (key == "at") s.at = (int)n; else if (key == "extra") s.extra = (int32_t)n; else if (key == "sub") s.sub = (uint32_t)n;
        else { err = "unknown field '" + key + "'"; return false; }
    }
    { uint32_t h = 2166136261u; auto mix = [&](uint32_t x) { h = (h ^ x) * 16777619u; }; mix(s.kind); for (int b : s.pat) mix((uint32_t)b); for (char ch : s.rtti) mix((uint8_t)ch); mix(s.sub); mix((uint32_t)s.at); mix((uint32_t)s.extra); s.def = h; }
    if (s.kind == K_RIP && (s.at < 0 || (size_t)s.at + 4 > s.pat.size())) { err = "'at' outside the pattern"; return false; }
    return true;
}
typedef void (*Say)(int level, const char* text);   // 0 = error, 1 = aviso, 2 = informacion, 3 = detalle
static void Sayf(Say say, int lv, const char* fmt, ...) { if (!say) return; char t[600]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof(t), fmt, a); va_end(a); say(lv, t); }
// Lee un .ini y pone (o reemplaza, por nombre) sus firmas en v. Las lineas mal escritas se dicen y se saltan.
static int LoadFile(const wchar_t* path, const char* label, std::vector<Sig>& v, Say say) {
    FILE* fp = nullptr; if (_wfopen_s(&fp, path, L"rb") || !fp) return -1;
    std::string all; char buf[4096]; size_t n; while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) all.append(buf, n); fclose(fp);
    if (all.size() >= 3 && (uint8_t)all[0] == 0xEF && (uint8_t)all[1] == 0xBB && (uint8_t)all[2] == 0xBF) all.erase(0, 3);
    int got = 0, ln = 0; size_t p = 0;
    while (p <= all.size()) {
        size_t q = all.find('\n', p); if (q == std::string::npos) q = all.size();
        std::string l = Trim(all.substr(p, q - p)); p = q + 1; ln++;
        if (l.empty() || l[0] == '#') continue;
        Sig s; std::string err;
        if (!ParseLine(l, s, err)) { Sayf(say, 1, "%s line %d ignored: %s", label, ln, err.c_str()); continue; }
        s.from = label; got++;
        auto it = std::find_if(v.begin(), v.end(), [&](const Sig& o) { return o.name == s.name; });
        if (it != v.end()) { Sayf(say, 2, "%s replaces signature %s (from %s)", label, s.name.c_str(), it->from.c_str()); *it = s; } else v.push_back(s);
        if (p > all.size()) break;
    }
    return got;
}

// ---- busqueda ----------------------------------------------------------------------------------------------------
// tol: admite un salto E9 de otro mod (5 bytes) donde no coincide. Exige 8 bytes fijos iguales como minimo.
static bool Match(const uint8_t* p, const std::vector<int>& pat, bool tol, bool* patched) {
    size_t n = pat.size(), i = 0; int pt = 0, good = 0;
    while (i < n) {
        int b = pat[i];
        if (b < 0 || p[i] == b) { good += b >= 0; i++; continue; }
        if (tol && !pt && p[i] == 0xE9 && i + 1 < n) { pt = 1; i = i + 5 < n ? i + 5 : n; continue; }
        return false;
    }
    if (patched) *patched = pt != 0; return good >= 8 || (!pt && good >= 6);
}
static bool SafeMatch(const Image& im, uint32_t r, const std::vector<int>& pat, bool tol, bool* patched) {
    if (!im.InText(r, pat.size())) return false;
    __try { return Match(im.b + r, pat, tol, patched); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static bool RipTarget(const Image& im, const Sig& s, uint32_t site, uint32_t& out) {
    __try { int32_t d = *(const int32_t*)(im.b + site + s.at); int64_t t = (int64_t)site + s.at + 4 + d + s.extra; if (t <= 0 || t >= im.size || !im.In((uint32_t)t, 1)) return false; out = (uint32_t)t; return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// Comprueba un resultado ya conocido (de la cache o de la pista). Para K_RIP, r es el sitio de la instruccion.
static bool Check(const Image& im, Sig& s, uint32_t r) {
    bool pt = false;
    if (s.kind == K_CODE) { if (!SafeMatch(im, r, s.pat, true, &pt)) return false; s.rva = r; s.patched = pt; return true; }
    if (s.kind == K_RIP) { uint32_t t; if (!SafeMatch(im, r, s.pat, false, nullptr) || !RipTarget(im, s, r, t)) return false; s.siteFound = r; s.rva = t; return true; }
    // K_CLASS: r es la tabla de funciones; la casilla de antes apunta al localizador, que apunta al nombre
    __try {
        if (r < 8 || !im.In(r - 8, 8)) return false;
        uint64_t col = *(const uint64_t*)(im.b + r - 8) - (uint64_t)im.b; if (col >= im.size || !im.In((uint32_t)col, 24)) return false;
        const uint32_t* c = (const uint32_t*)(im.b + col); if (c[0] != 1 || c[1] != s.sub || c[5] != (uint32_t)col) return false;
        uint32_t td = c[3]; if (!im.In(td + 16, (uint32_t)s.rtti.size() + 1)) return false;
        if (memcmp(im.b + td + 16, s.rtti.c_str(), s.rtti.size() + 1)) return false;
        s.rva = r; return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// Busca un patron en .text sin tolerancia; para en 2 resultados. Sin objetos de C++ dentro del __try (C2712).
// Devuelve el numero de resultados (0-2), -1 si se paso de tiempo y -2 si la memoria no se pudo leer.
static int ScanRaw(const uint8_t* img, const Sec& text, const int* pat, size_t n, size_t best, uint32_t* hits, DWORD t0) {
    const uint8_t* lo = img + text.va; const uint8_t* hi = lo + text.vs; int nh = 0; uint64_t steps = 0;
    __try {
        for (const uint8_t* p = lo + best; p + (n - best) <= hi && nh < 2; p++) {
            p = (const uint8_t*)memchr(p, pat[best], hi - p); if (!p || p + (n - best) > hi) break;
            const uint8_t* q = p - best; size_t i = 0; while (i < n && (pat[i] < 0 || q[i] == pat[i])) i++; if (i == n) hits[nh++] = (uint32_t)(q - img);
            if ((++steps & 0xFFFF) == 0 && GetTickCount() - t0 > kScanMs) return -1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return -2; }
    return nh;
}
// Cuantas veces sale cada byte en el codigo (una muestra): se busca por el menos comun del patron.
static void Common(const Image& im, uint32_t* h) { memset(h, 0, 256 * sizeof(*h)); __try { const uint8_t* p = im.b + im.text.va; for (uint32_t i = 0; i < im.text.vs; i += 37) h[p[i]]++; } __except (EXCEPTION_EXECUTE_HANDLER) {} }
static void ScanOne(const Image& im, Sig& s, DWORD t0, const uint32_t* common) {
    const std::vector<int>& pat = s.pat; size_t n = pat.size(), best = 0; uint32_t low = ~0u; for (size_t i = 0; i < n; i++) if (pat[i] >= 0 && common[pat[i]] < low) { low = common[pat[i]]; best = i; }
    uint32_t hits[2]; int nh = ScanRaw(im.b, im.text, pat.data(), n, best, hits, t0);
    if (nh == -1) { s.why = "search took too long"; return; }
    if (nh == -2) { s.why = "unreadable code"; return; }
    s.count = nh;
    if (nh == 1) { uint32_t r = hits[0]; if (s.kind == K_RIP) { uint32_t t; if (RipTarget(im, s, r, t)) { s.siteFound = r; s.rva = t; s.how = H_SCAN; } else s.why = "address points outside the game"; } else { s.rva = r; s.how = H_SCAN; } }
    else s.why = nh == 0 ? "not found" : "found more than once";
}
// Tabla de una clase por su nombre RTTI: nombre (type_info + 0x10) -> localizador (firma 1, desplazamiento sub, se apunta a si mismo) -> tabla (casilla -1).
// Todas las clases a la vez, en tres pasadas: buscar una por una recorria toda la memoria tres veces por clase.
struct Found { Sig* s; uint32_t at; };
template <class F> static bool Names(const uint8_t* img, const Sec& sec, F& f) {
    __try { const uint8_t* lo = img + sec.va; const uint8_t* z = lo + sec.vs; for (const uint8_t* p = lo + 1; p + 5 <= z; p++) { p = (const uint8_t*)memchr(p, '.', z - p); if (!p || p + 5 > z) break; if (!p[-1] && p[1] == '?') f((const char*)p, (size_t)(z - p), (uint32_t)(p - img)); } } __except (EXCEPTION_EXECUTE_HANDLER) {} return true;
}
template <class F> static bool Cols(const uint8_t* img, const Sec& sec, DWORD t0, F& f) {
    __try { for (uint32_t o = sec.va; (uint64_t)o + 24 <= (uint64_t)sec.va + sec.vs; o += 4) { const uint32_t* c = (const uint32_t*)(img + o); if (c[0] == 1 && c[5] == o) f(c, o); if ((o & 0xFFFFF) == 0 && GetTickCount() - t0 > kScanMs) return false; } } __except (EXCEPTION_EXECUTE_HANDLER) {} return true;
}
template <class F> static bool Tables(const uint8_t* img, uint32_t size, const Sec& sec, DWORD t0, F& f) {
    __try { for (uint32_t q = sec.va; (uint64_t)q + 8 <= (uint64_t)sec.va + sec.vs; q += 8) { uint64_t v = *(const uint64_t*)(img + q) - (uint64_t)img; if (v < size) f((uint32_t)v, q + 8); if ((q & 0xFFFFF) == 0 && GetTickCount() - t0 > kScanMs) return false; } } __except (EXCEPTION_EXECUTE_HANDLER) {} return true;
}
static void ScanClasses(const Image& im, const std::vector<Sig*>& v, DWORD t0) {
    std::vector<Found> tds, cols; for (auto* s : v) s->count = 0; auto less = [](const Found& a, const Found& b) { return a.at < b.at; }; bool ok = true;
    auto name = [&](const char* p, size_t left, uint32_t at) { for (auto* s : v) if (s->rtti.size() < left && !memcmp(p, s->rtti.c_str(), s->rtti.size() + 1)) tds.push_back({ s, at - 16 }); };
    auto col = [&](const uint32_t* c, uint32_t o) { for (auto& x : tds) if (x.at == c[3] && x.s->sub == c[1]) cols.push_back({ x.s, o }); };
    auto table = [&](uint32_t to, uint32_t at) { for (auto i = std::lower_bound(cols.begin(), cols.end(), Found{ nullptr, to }, less); i != cols.end() && i->at == to; ++i) if (i->s->count < 2) { i->s->count++; i->s->rva = at; } };
    for (auto& sec : im.secs) if (Image::Data(sec)) Names(im.b, sec, name); for (auto& sec : im.secs) if (ok && Image::Data(sec)) ok = Cols(im.b, sec, t0, col); std::sort(cols.begin(), cols.end(), less); for (auto& sec : im.secs) if (ok && Image::Data(sec)) ok = Tables(im.b, im.size, sec, t0, table);
    for (auto* s : v) if (!ok) { s->rva = 0; s->count = 0; s->why = "search took too long"; } else if (s->count == 1) s->how = H_SCAN; else { s->rva = 0; s->why = s->count ? "class table found more than once" : "class not found"; }
}

// ---- cache: Cache\addresses.txt, una clave del ejecutable y una linea por firma ----------------------------------
struct Key { uint64_t fileSize = 0; uint32_t stamp = 0, imageSize = 0; std::string version; };
static std::string KeyText(const Key& k) { char t[200]; sprintf_s(t, "key size=%llu stamp=%08X image=%08X version=%s", (unsigned long long)k.fileSize, k.stamp, k.imageSize, k.version.c_str()); return t; }
static void LoadCache(const wchar_t* path, const Key& k, std::vector<Sig>& v, const Image& im) {
    FILE* fp = nullptr; if (_wfopen_s(&fp, path, L"rb") || !fp) return;
    char l[512]; bool ok = false;
    if (fgets(l, sizeof(l), fp)) { std::string a = Trim(l); ok = a == KeyText(k); }
    while (ok && fgets(l, sizeof(l), fp)) {
        char name[200]; unsigned r = 0, d = 0; if (sscanf_s(l, "%199s %x %x", name, (unsigned)sizeof(name), &r, &d) != 3) continue;
        for (auto& s : v) if (s.how == H_NONE && s.name == name && s.def == d && Check(im, s, r)) s.how = H_CACHE;
    }
    fclose(fp);
}
static bool SaveCache(const wchar_t* path, const Key& k, const std::vector<Sig>& v) {
    FILE* fp = nullptr; if (_wfopen_s(&fp, path, L"wb") || !fp) return false;
    fprintf(fp, "%s\n", KeyText(k).c_str());
    for (auto& s : v) if (s.how != H_NONE) fprintf(fp, "%s %X %08X\n", s.name.c_str(), s.kind == K_RIP ? s.siteFound : s.rva, s.def);
    fclose(fp); return true;
}

// Resuelve todas: cache (si cachePath), pista (si hints; no, con firmas de otra version del juego) y busqueda. Devuelve cuantas quedan sin resolver.
static int Resolve(const Image& im, std::vector<Sig>& v, const wchar_t* cachePath, const Key& k, DWORD* scanMs, bool hints = true) {
    if (cachePath) LoadCache(cachePath, k, v, im);
    for (auto& s : v) if (s.how == H_NONE) {
        uint32_t r = s.kind == K_RIP ? s.site : s.hint;
        if (hints && r && Check(im, s, r)) s.how = H_HINT;
        else { s.rva = s.siteFound = 0; s.patched = false; }
    }
    std::vector<Sig*> todo, cls; for (auto& s : v) if (s.how == H_NONE) (s.kind == K_CLASS ? cls : todo).push_back(&s); static uint32_t common[256]; if (!todo.empty()) Common(im, common);
    DWORD t0 = GetTickCount(); std::atomic<size_t> next(0); std::vector<std::thread> th;
    if (!cls.empty()) th.emplace_back([&] { ScanClasses(im, cls, t0); }); for (int w = 0; w < 4 && w < (int)todo.size(); w++) th.emplace_back([&] { for (size_t i; (i = next++) < todo.size();) { Sig& s = *todo[i]; ScanOne(im, s, t0, common); } });
    for (auto& t : th) t.join();
    if (scanMs) *scanMs = todo.empty() && cls.empty() ? 0 : GetTickCount() - t0;
    int miss = 0; for (auto& s : v) miss += s.how == H_NONE;
    return miss;
}

}  // namespace firmas
