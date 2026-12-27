// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// cargador.h (H4): los mods de Chiral\Mods\<carpeta>. Aqui, leer mod.ini y Mods.txt y guardar archivos; cargar las DLL lo hace chiral.cpp.
// Mods.txt: "Carpeta = on" u "off", en orden de carga. Chiral solo agrega al final las carpetas nuevas: lo que escribio el jugador no cambia.
#pragma once
#include "atajos.h"

namespace cargador {

struct Ini { std::string id, name, version, author, chiral, game; };
static std::string Low(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
static std::string Utf8(const std::wstring& w) { int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, ' '); if (n) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr); return s; }
static std::wstring Wide(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0); std::wstring w(n, L' '); if (n) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n); return w; }

// 1 leido, 0 no existe, -1 no se pudo, o no es texto de 8 bits (entonces nunca se escribe encima)
static int Read(const std::wstring& p, std::string& out) {
    out.clear(); HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) { DWORD e = GetLastError(); return e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? 0 : -1; }
    LARGE_INTEGER z = {}; DWORD n = 0; bool ok = GetFileSizeEx(h, &z) && z.QuadPart <= 1 << 20; if (ok) { out.resize((size_t)z.QuadPart); ok = out.empty() || (ReadFile(h, &out[0], (DWORD)out.size(), &n, nullptr) && n == out.size()); } CloseHandle(h); if (ok && out.find('\0') != std::string::npos) ok = false;   // UTF-16 u otra cosa: no se entiende, asi que tampoco se toca
    return ok ? 1 : -1;
}
static bool Write(const std::wstring& p, const std::string& t) {   // primero en otro archivo: a medias nunca queda
    std::wstring q = p + L".new"; HANDLE h = CreateFileW(q.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = 0; bool ok = WriteFile(h, t.data(), (DWORD)t.size(), &n, nullptr) && n == t.size() && FlushFileBuffers(h); CloseHandle(h); if (ok && MoveFileExW(q.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) return true; DeleteFileW(q.c_str()); return false;
}
static std::vector<std::string> Lines(const std::string& t) { std::vector<std::string> r = atajos::Split(t.compare(0, 3, "\xEF\xBB\xBF") ? t : t.substr(3), '\n'); return r; }
static Ini ParseIni(const std::string& t) {
    Ini i; for (auto& l : Lines(t)) { if (l.empty() || l[0] == ';' || l[0] == '#' || l[0] == '[') continue; size_t e = l.find('='); if (e == std::string::npos) continue; std::string k = Low(atajos::Trim(l.substr(0, e))), v = l.substr(e + 1); v = atajos::Trim(v.substr(0, v.find(';')));
        struct { const char* k; std::string* v; } f[] = { {"id", &i.id}, {"name", &i.name}, {"version", &i.version}, {"author", &i.author}, {"requires_chiral", &i.chiral}, {"requires_game", &i.game} }; for (auto& x : f) if (k == x.k) *x.v = v; }
    return i;
}
struct Entry { std::wstring dir; bool on; };
static const char kModsHead[] = "; Mods in Chiral\\Mods, in the order they load. Folder = on or off. New ones are added at the end.\r\n";
// dirs: las carpetas que hay. text: lo que dice Mods.txt; se le agregan las que falten.
static std::vector<Entry> Order(std::string& text, const std::vector<std::wstring>& dirs) {
    std::vector<Entry> r; auto listed = [&](const std::wstring& d) { for (auto& e : r) if (!_wcsicmp(e.dir.c_str(), d.c_str())) return true; return false; };
    for (auto& l : Lines(text)) { if (l.empty() || l[0] == ';' || l[0] == '#') continue; size_t e = l.rfind('='); if (e == std::string::npos) continue; std::wstring d = Wide(atajos::Trim(l.substr(0, e))); std::string v = l.substr(e + 1); v = Low(atajos::Trim(v.substr(0, v.find(';'))));
        for (auto& x : dirs) if (!_wcsicmp(x.c_str(), d.c_str()) && !listed(x)) r.push_back({ x, !(v == "off" || v == "0" || v == "no" || v == "false") }); }
    for (auto& x : dirs) if (!listed(x)) { r.push_back({ x, true }); if (text.empty()) text = kModsHead; if (text.back() != '\n') text += "\r\n"; text += Utf8(x) + " = on\r\n"; }
    return r;
}

} // namespace cargador
