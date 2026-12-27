// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// Chiral Framework: base de mods para Death Stranding 2 (PC). Plan: docs/PLAN-FASE1.md.
// b9 (H6 a H8): ocultar y bloquear lo que recibe el juego (ocultar.h, puertas.h), avisos y traslados de Sam (sam.h) y ganchos compartidos (ganchos.h).
// b6 (H5): mods en Lua (lua_mod.h, Lua 5.4.8 en lua/) y ajustes de cada mod (ajustes.h). El hilo "disco" hace todas las escrituras.
// b5 (H4): los mods de Chiral\Mods (cargador.h), run y timer (fotograma.h), atajos con Binds.ini (atajos.h) y avisos en pantalla (avisos.h).
// b4 (H3): todos los mandos, el teclado y los botones del raton, solo leyendo (mandos.h y entrada.h).
// b3 (H2): el fotograma del juego (cambia un puntero, no codigo: fotograma.h), los estados y Sam (solo leyendo: mundo.h) y symbol("Espacio/Nombre").
// b2: lo de la b1 mas el registro compartido entre mods, sus versiones y requisitos (publish/lookup, declare/require),
// y con DevMode = on una copia de la tabla ExportedSymbols del motor en Chiral\Dump.
// H1 (b1): ajustes (Chiral\Chiral.ini), registro en ingles (Chiral\Chiral.log), firmas y cache. Solo lee la memoria del juego.
// Carpeta: <juego>\Chiral\ con Chiral.ini, Chiral.log, Chiral-previous.log, Signatures\DS2-<version>.ini, Signatures\user\*.ini y Cache\.
#include <windows.h>
#include <wchar.h>
#include <stdarg.h>
#include <stdio.h>
#include <share.h>
#include "chiral.h"
#include "firmas.h"
#include "simbolos.h"
#include "mundo.h"
#ifdef PRUEBA_BASE   // solo en pruebas: el foco lo dice la prueba
static volatile LONG g_pruebaFoco = 0; static bool PruebaFoco(DWORD* t) { *t = 0; return g_pruebaFoco != 0; }
#define ENTRADA_FOCO PruebaFoco
#endif
#include "fotograma.h"
#include "ajustes.h"
#include "puertas.h"
#include "sam.h"
#include "enlinea.h"
#include "entidades.h"
#include "partida.h"
#include "golpes.h"
#include "actor.h"
#include "camara.h"
#include "textos.h"
#include "datos.h"
#include "ganchos.h"
#include "ataques.h"
#include "cuerpo.h"
#include "mensajes.h"
#include "sonidos.h"
#pragma comment(lib, "chiral_libs.lib")
#include "avisos.h"
#include <map>
#pragma comment(lib, "version.lib")

#define CHIRAL_BUILD ""   // en una version de prueba, su nombre entre parentesis; en la publica, nada

// Textos y rutas sin abortar si no caben (swprintf_s cerraria el juego): false = no cupo; el que llama se salta ese archivo.
static bool WFmt(wchar_t* d, size_t n, const wchar_t* fmt, ...) { va_list a; va_start(a, fmt); int r = _vsnwprintf_s(d, n, _TRUNCATE, fmt, a); va_end(a); return r >= 0; }
static void AFmt(char* d, size_t n, const char* fmt, ...) { va_list a; va_start(a, fmt); _vsnprintf_s(d, n, _TRUNCATE, fmt, a); va_end(a); }
#define WF(b, ...) WFmt(b, _countof(b), __VA_ARGS__)
#define AF(b, ...) AFmt(b, _countof(b), __VA_ARGS__)

// ---- registro ------------------------------------------------------------------------------------------------------
enum { LV_ERROR, LV_WARN, LV_INFO, LV_DEBUG };
static CRITICAL_SECTION g_logCs; static FILE* g_log = nullptr; static int g_logLevel = LV_INFO;
static char g_lastLog[40][300]; static int g_lastN = 0;   // los ultimos avisos y errores, para Report.txt
static void LogRaw(int lv, const char* who, const char* text) {
    if ((lv > g_logLevel && lv > LV_WARN) || !g_log) return;
    static const char* const kLv[] = { "ERROR", "WARN ", "INFO ", "DEBUG" }; SYSTEMTIME t; GetLocalTime(&t);
    char l[2300]; _snprintf_s(l, sizeof(l), _TRUNCATE, "%02d:%02d:%02d.%03d %s [%s] %s", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, kLv[lv], who, text);   // fuera del candado: si el texto de un mod no se puede leer, el fallo no lo deja cogido
    struct Held { Held() { EnterCriticalSection(&g_logCs); } ~Held() { LeaveCriticalSection(&g_logCs); } } held;
    if (lv <= LV_WARN) strncpy_s(g_lastLog[g_lastN++ % _countof(g_lastLog)], l, _TRUNCATE);
    static size_t size = 0; static bool told = false; const size_t top = lv <= LV_WARN ? 64u << 20 : 60u << 20;   // un mod que escribe sin parar no llena el disco; los ultimos 4 MB, para avisos y errores
    if (lv > g_logLevel) return; if (size >= top) { if (told) return; told = true; strcpy_s(l, "Chiral.log is almost full (60 MB): from here on, only warnings and errors."); } size += strlen(l) + 1; fputs(l, g_log); fputc('\n', g_log); fflush(g_log);
}
static void Log(int lv, const char* fmt, ...) { char t[1024]; va_list a; va_start(a, fmt); vsnprintf(t, sizeof(t), fmt, a); va_end(a); LogRaw(lv, "Chiral", t); }
static void SigSay(int lv, const char* text) { LogRaw(lv, "Chiral", text); }

// ---- ajustes: Chiral.ini ---------------------------------------------------------------------------------------------
struct Settings { bool enabled = true, dev = false, lua = true, hide = true, events = true, tele = true, hooks = true, sounds = true, hits = true, attacks = true, actors = true, enemies = true, weather = true, cargo = true, rays = true, camera = true, texts = true, data = true; int level = LV_INFO, actorsTop = 8; };
static const char kIniDefault[] =
    "; Chiral Framework settings. Delete this file to get the defaults back.\r\n"
    "[General]\r\n"
    "Enabled = on      ; off = Chiral and every mod that needs it do nothing\r\n"
    "LogLevel = info   ; error, warn, info or debug (Chiral\\Chiral.log)\r\n"
    "DevMode = off     ; on = extra details for mod authors, and Lua mods reload when their files are saved\r\n"
    "Lua = on          ; off = mods written in Lua do not run\r\n"
    "; If something goes wrong, turn these off one by one. Mods that need them will say so.\r\n"
    "InputHide = on    ; mods can hide buttons from the game, or hold its input while their menu is open\r\n"
    "Teleport = on     ; mods can move Sam\r\n"
    "Events = on       ; mods are told when the game changes state\r\n"
    "Hooks = on        ; mods can hook the code of the game through Chiral\r\n"
    "Sounds = on       ; mods can play sounds of the game\r\n"
    "Hits = on         ; mods are told when somebody is hit\r\n"
    "Attacks = on      ; mods are told of each shot, explosion and blow, and when one reaches a character of theirs\r\n"
    "Actors = on       ; mods can put characters in the world. They are never saved\r\n"
    "Enemies = on      ; mods can see how alert an enemy is and where it aims\r\n"
    "Weather = on      ; mods can see the weather\r\n"
    "Cargo = on        ; mods can see the cargo\r\n"
    "Rays = on         ; mods can look for the ground and for walls\r\n"
    "Camera = on       ; mods can see where the camera looks\r\n"
    "Texts = on        ; mods can keep texts on the screen\r\n"
    "Data = on         ; mods can keep their own data in Chiral\\Data\r\n"
    "MaxActors = 8     ; how many characters at once, among all mods (1 to 8). Fewer if the game slows down\r\n";
static void ReadSettings(const wchar_t* path, Settings& s) {
    FILE* fp = nullptr;
    if (_wfopen_s(&fp, path, L"rb") || !fp) { if (!_wfopen_s(&fp, path, L"wb") && fp) { fwrite(kIniDefault, 1, sizeof(kIniDefault) - 1, fp); fclose(fp); } return; }
    char l[256]; bool first = true;
    while (fgets(l, sizeof(l), fp)) {
        if (first && (uint8_t)l[0] == 0xEF && (uint8_t)l[1] == 0xBB && (uint8_t)l[2] == 0xBF) memmove(l, l + 3, strlen(l + 3) + 1); first = false;
        if (char* c = strpbrk(l, ";#")) *c = 0; char* e = strchr(l, '='); if (!e) continue; *e++ = 0;
        std::string k = firmas::Trim(l), v = firmas::Trim(e); for (auto& ch : v) ch = (char)tolower((unsigned char)ch);
        bool on = v == "on" || v == "1" || v == "yes" || v == "true", off = v == "off" || v == "0" || v == "no" || v == "false";
        if (!_stricmp(k.c_str(), "Enabled") && (on || off)) s.enabled = on;
        else if (!_stricmp(k.c_str(), "DevMode") && (on || off)) s.dev = on;
        else if (!_stricmp(k.c_str(), "Lua") && (on || off)) s.lua = on;
        else if (!_stricmp(k.c_str(), "InputHide") && (on || off)) s.hide = on;
        else if (!_stricmp(k.c_str(), "Teleport") && (on || off)) s.tele = on;
        else if (!_stricmp(k.c_str(), "Events") && (on || off)) s.events = on;
        else if (!_stricmp(k.c_str(), "Hooks") && (on || off)) s.hooks = on;
        else if (!_stricmp(k.c_str(), "Sounds") && (on || off)) s.sounds = on;
        else if (!_stricmp(k.c_str(), "Hits") && (on || off)) s.hits = on;
        else if (!_stricmp(k.c_str(), "Attacks") && (on || off)) s.attacks = on;
        else if (!_stricmp(k.c_str(), "Actors") && (on || off)) s.actors = on;
        else if (!_stricmp(k.c_str(), "Enemies") && (on || off)) s.enemies = on;
        else if (!_stricmp(k.c_str(), "Weather") && (on || off)) s.weather = on;
        else if (!_stricmp(k.c_str(), "Cargo") && (on || off)) s.cargo = on;
        else if (!_stricmp(k.c_str(), "Rays") && (on || off)) s.rays = on;
        else if (!_stricmp(k.c_str(), "Camera") && (on || off)) s.camera = on;
        else if (!_stricmp(k.c_str(), "Texts") && (on || off)) s.texts = on;
        else if (!_stricmp(k.c_str(), "Data") && (on || off)) s.data = on;
        else if (!_stricmp(k.c_str(), "MaxActors")) { int x = atoi(v.c_str()); if (x >= 1 && x <= 8) s.actorsTop = x; }
        else if (!_stricmp(k.c_str(), "LogLevel")) { if (v == "error") s.level = LV_ERROR; else if (v == "warn") s.level = LV_WARN; else if (v == "info") s.level = LV_INFO; else if (v == "debug") s.level = LV_DEBUG; }
    }
    fclose(fp);
}

// ---- estado ----------------------------------------------------------------------------------------------------------
static std::vector<firmas::Sig> g_sigs; static volatile LONG g_ready = 0;   // 0 arrancando, 1 lista, -1 apagada para siempre
 static uintptr_t g_base = 0; static char g_gameVer[32] = "?";
static wchar_t g_dir[1024];   // <juego>\Chiral
static bool g_dev = false;

static std::string GameVersion(const wchar_t* exe) {
    DWORD h = 0, n = GetFileVersionInfoSizeW(exe, &h); if (!n) return "?";
    std::vector<uint8_t> b(n); VS_FIXEDFILEINFO* f = nullptr; UINT fl = 0;
    if (!GetFileVersionInfoW(exe, 0, n, b.data()) || !VerQueryValueW(b.data(), L"\\", (void**)&f, &fl) || !f) return "?";
    char t[32]; sprintf_s(t, "%u.%u.%u.%u", HIWORD(f->dwFileVersionMS), LOWORD(f->dwFileVersionMS), HIWORD(f->dwFileVersionLS), LOWORD(f->dwFileVersionLS)); return t;
}

// ---- API ---------------------------------------------------------------------------------------------------------------
static uint32_t BaseVersion() { return (CHIRAL_VERSION_MAJOR << 16) | (CHIRAL_VERSION_MINOR << 8) | CHIRAL_VERSION_PATCH; }
static int IsReady() { return (int)g_ready; }
static uintptr_t GameBase() { return g_ready == 1 ? g_base : 0; }
static const char* GameVer() { return g_ready == 1 ? g_gameVer : "?"; }
static std::vector<firmas::Sig> g_modSigs; static volatile LONG g_modSigsReady = 0;   // las de los mods, "<mod>:<nombre>"; con g_modSigsReady en 1 ya no cambian
static bool SameSig(const std::string& a, const char* b) { size_t c = a.find(':'); return c == std::string::npos ? a == b : !_strnicmp(a.c_str(), b, c + 1) && !strcmp(a.c_str() + c + 1, b + c + 1); }   // el id del mod, sin mirar mayusculas
static uintptr_t SigResolve(const char* name) {
    if (g_ready != 1 || !name) return 0;
    for (auto& s : g_sigs) if (s.how != firmas::H_NONE && SameSig(s.name, name)) return g_base + s.rva;
    if (g_modSigsReady == 1) for (auto& s : g_modSigs) if (s.how != firmas::H_NONE && SameSig(s.name, name)) return g_base + s.rva;
    return 0;
}

// ---- mods conectados y lo que comparten (b2) --------------------------------------------------------------------------
// Cada mod que se conecta recibe un numero (1, 2...). Su nombre sale en el registro; su version y lo que publica, en tablas.
// Nada se borra: un mod no se descarga mientras el juego esta abierto. Los textos se copian (el mod puede liberar los suyos).
// Cada registro vive en memoria propia y nunca se mueve ni se libera: mod_version puede devolver su texto sin copiarlo.
struct ModRec { char id[49]; char version[32]; char name[65]; volatile LONG said; };   // name: el de mod.ini, para los avisos
static SRWLOCK g_modsLock = SRWLOCK_INIT; static std::vector<ModRec*> g_mods; static std::map<std::string, void*> g_shared;
static bool ValidId(const char* id) {   // letras, numeros, punto, guion y guion bajo; 1 a 48
    size_t n = 0; for (; id[n]; n++) { char c = id[n]; if (n >= 48 || !(isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_')) return false; } return n > 0;
}
struct ModsRead { ModsRead() { AcquireSRWLockShared(&g_modsLock); } ~ModsRead() { ReleaseSRWLockShared(&g_modsLock); } };   // para leer con ella un texto que da un mod: si no es valido, se suelta igual
static bool ModName(ChMod m, std::string& out) { ModsRead k; bool ok = m >= 1 && m <= g_mods.size(); out = ok ? g_mods[m - 1]->id : "mod"; return ok; }
static std::string ModName(ChMod m) { std::string r; ModName(m, r); return r; }
static const char* ModId(ChMod m) { AcquireSRWLockShared(&g_modsLock); const char* s = m >= 1 && m <= g_mods.size() ? g_mods[m - 1]->id : "?"; ReleaseSRWLockShared(&g_modsLock); return s; }   // su texto no se mueve nunca
// "<mod>/<nombre>": la parte del mod no distingue mayusculas (como los ids); el nombre si. Se guarda en minusculas solo el mod.
static std::string SharedKey(const std::string& mod, const char* name) { std::string k = mod; for (auto& c : k) c = (char)tolower((unsigned char)c); return k + "/" + name; }
static bool Chatty(ChMod m, bool bad) {   // hasta 200 lineas por segundo y mod; los errores y avisos, aparte
    static struct { volatile LONG sec, n; } all[2][258] = {}; auto& c = all[bad]; if (m >= 258) return false; LONG s = (LONG)(GetTickCount64() / 1000); if (InterlockedExchange(&c[m].sec, s) != s) { LONG n = InterlockedExchange(&c[m].n, 0); if (n > 200) Log(LV_WARN, "Mod %s wrote too much: %ld lines were left out.", ModName(m).c_str(), n - 200); } return InterlockedIncrement(&c[m].n) > 200;
}
static void ApiLogText(ChMod self, int level, const char* text) { if ((level > g_logLevel && level > LV_WARN) || Chatty(self, level <= LV_WARN)) return; std::string who = ModName(self); LogRaw(level < LV_ERROR ? LV_ERROR : level > LV_DEBUG ? LV_DEBUG : level, who.c_str(), text ? text : ""); }

// Compara versiones "1.10.89.0" o "1.2.0-beta": numeros separados por puntos; lo que va tras un guion no cuenta. -1, 0 o 1.
static int VerCmp(const char* a, const char* b) {
    for (int i = 0; i < 4; i++) {
        unsigned long x = 0, y = 0;
        if (a && *a && *a != '-') x = strtoul(a, (char**)&a, 10); if (b && *b && *b != '-') y = strtoul(b, (char**)&b, 10);
        if (x != y) return x < y ? -1 : 1;
        if (a && *a == '.') a++; if (b && *b == '.') b++;
    }
    return 0;
}
static bool ValidVer(const char* v) { if (!v || !isdigit((unsigned char)*v)) return false; size_t n = 0; for (; v[n]; n++) if (n >= 31 || !(isalnum((unsigned char)v[n]) || v[n] == '.' || v[n] == '+' || v[n] == '-')) return false; return true; }
#define STR2(x) #x
#define STR(x) STR2(x)
static const char g_chiralVer[] = STR(CHIRAL_VERSION_MAJOR) "." STR(CHIRAL_VERSION_MINOR) "." STR(CHIRAL_VERSION_PATCH);
static int ApiDeclare(ChMod self, const char* version) {
    if (!ValidVer(version)) return 0;
    // Solo la primera vez: asi el texto que ya devolvio mod_version no cambia nunca.
    AcquireSRWLockExclusive(&g_modsLock); bool ok = self >= 1 && self <= g_mods.size() && !g_mods[self - 1]->version[0]; std::string id;
    if (ok) { strcpy_s(g_mods[self - 1]->version, version); id = g_mods[self - 1]->id; } ReleaseSRWLockExclusive(&g_modsLock);
    if (ok) Log(LV_INFO, "Mod %s is version %s.", id.c_str(), version);
    return ok;
}
static const char* ApiModVersion(const char* id);
static int ApiRequire(ChMod self, const char* what, const char* min) {
    std::string who = ModName(self); if (!what || !ValidVer(min)) { Log(LV_WARN, "Mod %s asked for a version that is not valid: use numbers and dots, such as \"1.2.0\".", who.c_str()); return 0; }
    if (!_stricmp(what, "DS2") && g_ready != 1) { Log(LV_DEBUG, "Mod %s asked for the game version before Chiral was ready: answer 0 (ask when is_ready() == 1).", who.c_str()); return 0; }
    const char* have = !_stricmp(what, "Chiral") ? g_chiralVer : !_stricmp(what, "DS2") ? g_gameVer : nullptr;
    if (!have) {   // otro mod, por su id
        have = ApiModVersion(what); if (!have || !*have) { Log(LV_WARN, have ? "Mod %s needs the mod %.48s, which has not said its version." : "Mod %s needs the mod %.48s, which is not installed or has not loaded yet.", who.c_str(), what); return 0; }
        { ChMod o = 0; AcquireSRWLockShared(&g_modsLock); for (size_t i = 0; i < g_mods.size(); i++) if (!_stricmp(g_mods[i]->id, what)) o = (ChMod)(i + 1); ReleaseSRWLockShared(&g_modsLock); if (fotograma::Hold(o) != 0) { Log(LV_WARN, "Mod %s needs the mod %.48s, which has not finished loading or could not load.", who.c_str(), what); return 0; } }
        if (VerCmp(have, min) < 0) { Log(LV_WARN, "Mod %s needs the mod %.48s at version %s or newer, but it is %s. Update it.", who.c_str(), what, min, have); return 0; }
    }
    if (VerCmp(have, min) >= 0) { Log(LV_DEBUG, "Mod %s needs %s %s or newer: found %s, fine.", who.c_str(), what, min, have); return 1; }
    if (!_stricmp(what, "Chiral")) Log(LV_WARN, "Mod %s needs Chiral Framework %s or newer, but this is %s. Update Chiral Framework.", who.c_str(), min, have);
    else Log(LV_WARN, "Mod %s needs the game at version %s or newer, but it is %s. Update the game, or use an older version of that mod.", who.c_str(), min, have);
    return 0;
}
static const char* ApiModVersion(const char* id) {
    if (!id) return nullptr; const char* r = nullptr;
    { ModsRead k; for (auto* m : g_mods) if (!_stricmp(m->id, id)) { r = m->version[0] ? m->version : ""; break; } }
    return r;   // "" si ese mod aun no dijo su version
}
static int ApiPublish(ChMod self, const char* name, void* value) {
    if (!name || !*name || !value || strnlen(name, 97) > 96 || strchr(name, '/')) return 0;
    std::string who; if (!ModName(self, who)) return 0;
    std::string key = SharedKey(who, name); bool added;
    AcquireSRWLockExclusive(&g_modsLock); added = g_shared.emplace(key, value).second; ReleaseSRWLockExclusive(&g_modsLock);
    Log(added ? LV_DEBUG : LV_WARN, added ? "Mod %s shares %s." : "Mod %s tried to share %s twice: the first one stays.", who.c_str(), key.c_str());
    return added;
}
static void* ApiLookup(const char* full) {
    if (!full) return nullptr; void* r = nullptr;
    const char* sl = strchr(full, '/'); if (!sl) return nullptr;
    std::string key = SharedKey(std::string(full, sl - full), sl + 1);
    AcquireSRWLockShared(&g_modsLock); auto it = g_shared.find(key); if (it != g_shared.end()) r = it->second; ReleaseSRWLockShared(&g_modsLock);
    return r;
}

// ---- H2: fotograma, estados, Sam y simbolos ------------------------------------------------------------------------------
static simbolos::Index g_sym; static volatile LONG g_symState = 0;   // 0 aun no, 1 lista (g_sym ya no cambia), -1 no hay
static volatile LONG g_modsState = 0;   // 1 cuando los de Chiral\Mods ya se cargaron
static volatile LONG g_luaState = 0;   // -1 apagada; 0 aun quedan mods por arrancar
static int LuaState(); static bool g_events = true, g_tele = true;
static bool g_off[11] = {};   // piezas de Chiral que fallaron: sam, online, entities, hits, saves, actors, sounds, messages, texts, orders, attacks
static bool PieceOff(const char* n) { static const struct { const char* n; int k; } p[] = { {"teleport", 0}, {"structures", 1}, {"entities", 2}, {"health", 2}, {"hits", 3}, {"attacks", 10}, {"saves", 4}, {"actors", 5}, {"walk", 5}, {"orders", 9}, {"texts", 8}, {"sounds", 6}, {"messages", 7} }; if (n) for (auto& x : p) if (g_off[x.k] && !strcmp(n, x.n)) return true; return false; }
static int ApiFeature(const char* n) {
    if (n && !strcmp(n, "config")) return 1; if (PieceOff(n)) return -1;
    if (!n || g_ready < 0) return -1; if (!g_ready) return 0;
    if (!strcmp(n, "frame")) return fotograma::g_state; if (!strcmp(n, "states")) return mundo::HasStates() ? 1 : -1; if (!strcmp(n, "ship")) return mundo::HasShip() ? 1 : -1;
    if (!strcmp(n, "screen")) return mundo::HasScreen() ? 1 : -1; if (!strcmp(n, "sam")) return mundo::HasSam() ? 1 : -1; if (!strcmp(n, "action")) return mundo::HasAction() ? 1 : -1;
    if (!strcmp(n, "input")) return entrada::g_on ? 1 : -1;
    if (!strcmp(n, "mods")) return g_modsState; if (!strcmp(n, "mod_signatures")) return g_modSigsReady; if (!strcmp(n, "binds")) return fotograma::g_state; if (!strcmp(n, "notify")) return avisos::g_started < 0 ? -1 : 1; if (!strcmp(n, "lua")) return LuaState(); if (!strcmp(n, "hide")) return puertas::g_off || fotograma::g_state < 0 ? -1 : g_ready == 1; if (!strcmp(n, "events")) return !g_events || fotograma::g_state < 0 ? -1 : g_ready == 1;
    if (!strcmp(n, "online")) return enlinea::HasOnline() ? 1 : g_ready ? -1 : 0; if (!strcmp(n, "structures")) return enlinea::g_bad || fotograma::g_state < 0 || (g_ready == 1 && !enlinea::HasList()) ? -1 : g_ready == 1;
    if (!strcmp(n, "teleport")) return !g_tele || fotograma::g_state < 0 || sam::g_bad || (g_ready == 1 && !sam::g_set) ? -1 : g_ready == 1; if (!strcmp(n, "hooks")) return ganchos::g_off ? -1 : g_ready == 1;
    if (!strcmp(n, "messages")) return fotograma::g_state < 0 ? -1 : g_ready == 1; if (!strcmp(n, "sounds")) return fotograma::g_state < 0 || !sonidos::Has() ? -1 : 1;
    { bool ev = g_events && fotograma::g_state >= 0; if (!strcmp(n, "entities")) return fotograma::g_state < 0 || !entidades::Has() ? -1 : 1; if (!strcmp(n, "health")) return fotograma::g_state < 0 || !entidades::HasHealth() ? -1 : 1; if (!strcmp(n, "actors")) return fotograma::g_state < 0 || !actor::Has() ? -1 : 1; if (!strcmp(n, "hits")) return ev && golpes::HasHits() ? 1 : -1; if (!strcmp(n, "attacks")) return ev && ataques::Has() ? 1 : -1; if (!strcmp(n, "bones")) return fotograma::g_state >= 0 && cuerpo::Has() ? 1 : -1; if (!strcmp(n, "marks")) return fotograma::g_state >= 0 && cuerpo::HasMarks() ? 1 : -1; if (!strcmp(n, "enemies")) return fotograma::g_state < 0 || !golpes::HasEnemies() ? -1 : 1; if (!strcmp(n, "weather")) return partida::HasWeather() ? 1 : -1;
      if (!strcmp(n, "orders")) return fotograma::g_state >= 0 && partida::HasOrders() ? 1 : -1; if (!strcmp(n, "cargo")) return fotograma::g_state >= 0 && partida::HasCargo() ? 1 : -1; if (!strcmp(n, "saves")) return ev && partida::HasSaves() ? 1 : -1; }
    if (!strcmp(n, "walk")) return fotograma::g_state < 0 || !actor::Has() || !actor::HasWalk() ? -1 : 1; if (!strcmp(n, "rays")) return fotograma::g_state < 0 || !rayo::Has() ? -1 : 1; if (!strcmp(n, "camera")) return camara::Has() ? 1 : -1; if (!strcmp(n, "load")) return partida::g_load && mundo::HasSam() ? 1 : -1;
    if (!strcmp(n, "texts")) return textos::g_off || textos::g_started < 0 || fotograma::g_state < 0 ? -1 : 1; if (!strcmp(n, "data")) return datos::g_off ? -1 : 1;
    return !strcmp(n, "symbols") ? g_symState : -1;
}
// Lo que corre en el fotograma: con la base apagada, sin fotograma o con el mod rechazado, no.
static bool CanFrame(ChMod self, std::string& who) { return g_ready >= 0 && (g_ready == 0 || fotograma::g_state == 1) && ModName(self, who) && fotograma::Hold(self) >= 0; }
static ChHandle ApiOnFrame(ChMod self, ChFrameFn fn, void* user, int prio) {
    std::string who; if (!fn || !CanFrame(self, who)) return 0;
    ChHandle h = fotograma::Add(self, fn, user, prio); Log(LV_DEBUG, "Mod %s runs on every frame.", who.c_str()); return h;
}
static void OffTold(const char* who, const char* what) { static volatile LONG n = 0; if (InterlockedIncrement(&n) <= 40) Log(LV_WARN, "Mod %s: InputHide is off in Chiral.ini, so %s.", who, what); }
static ChHandle ApiOnInput(ChMod self, ChInputFn fn, void* user, uint32_t kinds) {
    std::string who; if (!fn || !(kinds & (CHIRAL_IN_BUTTON | CHIRAL_IN_KEY | CHIRAL_IN_WHEEL)) || !CanFrame(self, who)) return 0;
    if (kinds & CHIRAL_IN_KEY) entrada::WatchKeys(); if (kinds & CHIRAL_IN_WHEEL) { InterlockedExchange(&ocultar::g_want, 1); if (puertas::g_off) OffTold(who.c_str(), "it gets no mouse wheel"); }
    ChHandle h = fotograma::Add(self, nullptr, user, 0, fn, kinds); Log(LV_DEBUG, "Mod %s listens to the input.", who.c_str()); return h;
}
static int ApiInput(ChInput* out) { return entrada::State(out, fotograma::g_state != 1); }
static int ApiKey(uint32_t code) { return entrada::KeyState(code, fotograma::g_state != 1); }
static int ApiFocused() { entrada::Lock l; return entrada::g_core.focus; }
static int ApiCancel(ChMod self, ChHandle h) { return h && (fotograma::Cancel(self, h) || ocultar::Cancel(self, h) || sam::Cancel(self, h) || actor::Cancel(self, h) || mensajes::Cancel(self, h) || ganchos::Cancel(self, h)); }
static uint64_t WithModal() { uint64_t f = mundo::Flags(); return ocultar::What(GetTickCount()) ? (f | CHIRAL_ST_MODAL) & ~(uint64_t)CHIRAL_ST_PLAYING : f; }
static uint64_t ApiFlags() { return g_ready == 1 ? WithModal() : 0; }
static ChHandle NewHandle() { AcquireSRWLockExclusive(&fotograma::g_lock); ChHandle h = fotograma::g_next++; ReleaseSRWLockExclusive(&fotograma::g_lock); return h; }
static ChHandle ApiHide(ChMod self, const ChHide* h) {
    std::string who; if (!h || !CanFrame(self, who)) return 0; const char* bad = nullptr; bool any = h->size >= sizeof(ChHide) && h->pad; if (h->size < sizeof(ChHide)) bad = "its size is not set"; else { for (uint32_t k : h->keys) if (k) { any = true; if (entrada::KeyIndex(k) < 0) bad = "a key is not valid"; } if (h->flags || h->reserved || ((h->pad | h->with) & ~((1u << 19) - 1)) || (h->pad & h->with) || h->wait_ms > 250 || !any) bad = "its buttons, keys, flags or wait_ms are not valid"; }
    if (!bad && puertas::g_off) bad = "InputHide is off in Chiral.ini"; ChHandle id = bad ? 0 : NewHandle(); if (!bad) { ocultar::Lock l; int n = 0; for (auto& r : ocultar::g_rules) n += r.mod == self; if (n >= 32) bad = "it already has 32"; else { ocultar::Rule r = { id, self, *h }; ocultar::g_rules.push_back(r); } }
    if (bad) { static volatile LONG n = 0; if (InterlockedIncrement(&n) <= 200) Log(LV_WARN, "Mod %s: hiding buttons was refused, because %s.", who.c_str(), bad); return 0; } InterlockedExchange(&ocultar::g_want, 1); return id;
}
static ChHandle ApiBlock(ChMod self, uint32_t what, uint32_t keep) {
    std::string who; if (!what || (what & ~7u) || !CanFrame(self, who) || puertas::g_off) return 0; if (!keep) keep = 3000; keep = keep < 500 ? 500 : keep > 10000 ? 10000 : keep; ChHandle id = NewHandle(); InterlockedExchange(&ocultar::g_want, 1);
    { ocultar::Lock l; if (self < 258 && ocultar::Refused(self)) return 0; int n = 0; for (auto& b : ocultar::g_blocks) n += b.mod == self; if (n >= 8) return 0; ocultar::g_blocks.push_back({ id, self, what, keep, ocultar::Tick() }); ocultar::Sum(); } Log(LV_DEBUG, "Block by %s: the game gets no input.", who.c_str()); return id;
}
static int ApiKeep(ChMod self, ChHandle h) { ocultar::Lock l; for (auto& b : ocultar::g_blocks) if (b.h == h && b.mod == self) { b.last = ocultar::Tick(); ocultar::Sum(); return 1; } return 0; }
static uint32_t ApiCover() { return puertas::Cover(); }
static void BlockTold(ChMod m, const char* why) { static volatile LONG n = 0; if (InterlockedIncrement(&n) <= 300) Log(!strcmp(why, "cancel") ? LV_DEBUG : LV_INFO, "Block of %s released: %s.", ModName(m).c_str(), why); }
static ChHandle ApiOnEvent(ChMod self, uint32_t kinds, uint64_t mask, ChEventFn fn, void* user) { std::string who; if (!fn || !kinds || (kinds & ~4095u) || !g_events || !CanFrame(self, who)) return 0; return sam::Add(self, kinds, mask, fn, user); }
static int ApiTeleport(ChMod self, const double* pos, const double* yaw, uint32_t flags) {
    std::string who; if (!CanFrame(self, who) || !g_tele || g_ready != 1) return CHIRAL_TP_OFF; int r = sam::Move(self, pos, yaw, flags); static volatile LONG n = 0; if (r != CHIRAL_TP_OK && InterlockedIncrement(&n) <= 100) Log(LV_INFO, "Teleport refused for %s: %s.", who.c_str(), sam::kTp[-r]); return r;
}
static int ApiRaw(int which, uint64_t* out) { if (!out) return 0; *out = 0; return g_ready == 1 && mundo::Raw(which, out); }
static uintptr_t ApiSam() { return g_ready == 1 ? mundo::Sam() : 0; }
static int ApiSamPos(double* out) { return out && g_ready == 1 && mundo::SamPos(out); }
static int ApiSamAction() { return g_ready == 1 ? mundo::Action() : -1; }
static uintptr_t ApiSymbol(const char* name) {
    if (!name || g_symState != 1) return 0;
    auto it = g_sym.find(name);
    if (it == g_sym.end()) { static volatile LONG n = 0; if (InterlockedIncrement(&n) <= 50) Log(LV_WARN, "Symbol %.120s does not exist in this game version.", name); return 0; }
    if (it->second.empty) { if (!InterlockedExchange(&it->second.said, 1)) Log(LV_WARN, "Symbol %s exists, but it is empty in this game version: calling it does nothing.", name); return 0; }
    return it->second.addr;
}

// ---- H4: run, timer, atajos y avisos ----------------------------------------------------------------------------------------
static ChHandle AddTask(ChMod self, ChRunFn fn, void* user, bool timer, double due, double every) {
    std::string who; if (!fn || !CanFrame(self, who)) return 0; ChHandle h = fotograma::AddTask(self, fn, user, timer, due, every);
    static volatile LONG said = 0; if (!h && !InterlockedExchange(&said, 1)) Log(LV_WARN, "Mod %s asked for too many things at once (run or timer): refused.", who.c_str()); return h;
}
static ChHandle ApiRun(ChMod self, ChRunFn fn, void* user) { return AddTask(self, fn, user, false, 0, 0); }
static ChHandle ApiTimer(ChMod self, ChRunFn fn, void* user, uint32_t delay, uint32_t repeat) { return AddTask(self, fn, user, true, fotograma::Now() + delay / 1000.0, repeat / 1000.0); }

static SRWLOCK g_iniLock = SRWLOCK_INIT; static bool g_iniOk = false; static ajustes::Store* g_binds = nullptr; static std::vector<atajos::Bind*> g_wait;   // los pedidos antes de saber cual es la carpeta del juego
static void Resolve(atajos::Bind* b) {   // con g_iniLock: su linea de Binds.ini manda; si falta, se agrega
    std::string who = ModName(b->mod), v; atajos::Combo c;
    if (ajustes::Get(g_binds, who, b->id, v)) { if (atajos::Parse(v, c)) b->c = c; else Log(LV_WARN, "Chiral\\Binds.ini, [%s] %s: \"%.100s\" is not understood. Its own is used: %s", who.c_str(), b->id, v.c_str(), atajos::Text(b->c).c_str()); }
    else { v = atajos::Text(b->c); ajustes::Set(g_binds, who, b->id, &v); }
    Log(LV_INFO, "Mod %s: shortcut \"%s\" = %s", who.c_str(), b->id, atajos::Text(b->c).c_str());
    std::vector<atajos::Bind*> all; AcquireSRWLockShared(&fotograma::g_lock); all = fotograma::g_binds; ReleaseSRWLockShared(&fotograma::g_lock);
    for (auto* o : all) { if (o == b || !o->ready || o->c.off || b->c.off || !(o->when & b->when)) continue; std::string w2 = ModName(o->mod);
        for (int a = 0; a < 2; a++) {
            if (atajos::Same(b->c, o->c, a) && b->c.taps == o->c.taps && !b->c.hold == !o->c.hold && b->c.release == o->c.release) { Log(LV_WARN, "Shortcuts \"%s\" of %s and \"%s\" of %s use the same buttons: both will act. Change one in Chiral\\Binds.ini.", b->id, who.c_str(), o->id, w2.c_str()); break; }
            const atajos::Bind* s = atajos::Inside(b->c, o->c, a) ? b : atajos::Inside(o->c, b->c, a) ? o : nullptr; if (s && s->c.taps == 1 && !s->c.hold && !s->c.release) { Log(LV_INFO, "Shortcut \"%s\" of %s may act just before \"%s\" of %s: its buttons are part of the other's.", s->id, s == b ? who.c_str() : w2.c_str(), s == b ? o->id : b->id, s == b ? w2.c_str() : who.c_str()); break; } } }
    for (uint32_t k : b->c.keys) if (k) entrada::WatchKey(k); InterlockedExchange(&b->ready, 1);
}
static void BindsReady() { std::wstring p = std::wstring(g_dir) + L"\\Binds.ini"; g_binds = ajustes::Open(p, atajos::kIniHead, ";#"); if (!g_binds->ok) Log(LV_WARN, "Chiral\\Binds.ini could not be read (is it saved as UTF-8?): every mod uses its own buttons, and the file is not touched.");
    AcquireSRWLockExclusive(&g_iniLock); g_iniOk = true; for (auto* b : g_wait) if (b->on) Resolve(b); g_wait.clear(); ReleaseSRWLockExclusive(&g_iniLock); }
static ChHandle ApiBind(ChMod self, const ChBind* in, ChBindFn fn, void* user) {
    std::string who; if (!in || !fn || !CanFrame(self, who)) return 0; const char* bad = nullptr;
    if (in->size < sizeof(ChBind)) bad = "its size is not set"; else if (!in->id || !ValidId(in->id)) bad = "its id is not valid"; else if ((in->flags & ~(CHIRAL_BIND_ON_RELEASE | CHIRAL_BIND_HIDE_KEYS)) || (in->hide & ~in->pad)) bad = "it asks for something this Chiral does not know";
    atajos::Combo c; if (!bad) { c.pad = in->pad; memcpy(c.keys, in->keys, sizeof(c.keys)); c.taps = in->taps ? in->taps : 1; c.hold = in->hold_ms; c.release = (in->flags & CHIRAL_BIND_ON_RELEASE) != 0; if (!atajos::Valid(c)) bad = "its buttons, keys, taps or hold_ms are not valid"; }
    if (bad) { Log(LV_WARN, "Mod %s: a shortcut was refused, because %s.", who.c_str(), bad); return 0; }
    auto* b = new atajos::Bind{}; b->mod = self; strcpy_s(b->id, in->id); b->c = c; b->when = in->when ? in->when : CHIRAL_ST_PLAYING; b->fn = fn; b->user = user; b->on = 1; b->hide = in->hide; b->hideKeys = (in->flags & CHIRAL_BIND_HIDE_KEYS) != 0; const bool hides = in->hide || b->hideKeys; if (hides && puertas::g_off) OffTold(who.c_str(), "the game also gets the buttons of its shortcuts"); if (hides) InterlockedExchange(&ocultar::g_want, 1);
    ChHandle h = fotograma::AddBind(b); if (!h) { delete b; Log(LV_WARN, "Mod %s: it already has a shortcut called \"%s\".", who.c_str(), in->id); return 0; }
    AcquireSRWLockExclusive(&g_iniLock); if (g_iniOk) Resolve(b); else g_wait.push_back(b); ReleaseSRWLockExclusive(&g_iniLock); return h;
}
static uintptr_t ApiSymbol(const char* name);
static ChHandle ApiHook(ChMod self, const ChHook* h, int* error) {
    int e = CHIRAL_HOOK_ARG; int* err = error ? error : &e; *err = e; std::string who; if (!h || h->size < sizeof(ChHook) || h->flags || h->reserved || !h->detour || !h->original || (!h->target && !h->address) || !ModName(self, who) || fotograma::Hold(self) < 0) return 0; if (g_ready != 1) { *err = CHIRAL_HOOK_OFF; return 0; }
    if (h->target && strchr(h->target, '/') && g_symState == 0) { *err = CHIRAL_HOOK_BUSY; Log(LV_WARN, "Hook refused for %s at %.96s: the names of the game are not ready yet. Wait until feature(\"symbols\") is 1, or use a signature.", who.c_str(), h->target); return 0; }
    char nm[128]; if (h->target) strncpy_s(nm, h->target, _TRUNCATE); else strcpy_s(nm, ganchos::Where(h->address).c_str()); uintptr_t at = !h->target ? h->address : strchr(h->target, '/') ? ApiSymbol(h->target) : SigResolve(h->target); return ganchos::Add(self, h, at, nm, err);
}
static int ApiUnhook(ChMod self, ChHandle h) { return h && ganchos::Cancel(self, h); }
static int ApiOnline() { return enlinea::Online(); }
static int ApiStructures(ChMod self, const double* pos, double radius, uint32_t origins, ChStructure* out, uint32_t cap) { std::string who; if (!CanFrame(self, who) || !pos || (cap && !out) || (origins & ~7u) || !(radius >= 0) || !isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2])) return -1; return enlinea::Near(pos, radius, origins, out, cap); }
static ChMod FindMod(const char* id) { ChMod r = 0; ModsRead k; for (size_t i = 0; i < g_mods.size(); i++) if (!_stricmp(g_mods[i]->id, id)) r = (ChMod)(i + 1); return r; }
static int ApiSend(ChMod self, const char* to, const char* topic, uint32_t type, const void* data, uint32_t size) {
    std::string who; if (!CanFrame(self, who)) return 0; if (!mensajes::Topic(topic) || type > CHIRAL_MSG_NUMBERS || size > mensajes::MAXDATA || (size && !data) || (type == CHIRAL_MSG_NUMBERS && size % 8)) return 0; ChMod t = to ? FindMod(to) : 0; if (to && (!t || fotograma::Hold(t) < 0)) return 0; return mensajes::Send(self, t, topic, type, data, size);
}
static ChHandle ApiOnMessage(ChMod self, const char* topic, ChMessageFn fn, void* user) { std::string who; if (!fn || (topic && !mensajes::Topic(topic)) || !CanFrame(self, who)) return 0; ChHandle h = NewHandle(); mensajes::Listen(h, self, topic, fn, user); return h; }
static uint32_t ApiSound(ChMod self, const char* name, const double* pos) {
    std::string who; if (!name || !*name || strnlen(name, 129) > 128 || !CanFrame(self, who) || (pos && !(isfinite(pos[0]) && isfinite(pos[1]) && isfinite(pos[2])))) return 0; char* e = nullptr; unsigned long v = *name == '#' ? strtoul(name + 1, &e, 10) : 0; if (e && *e) return 0;
    uint32_t id = sonidos::Play(self, e ? (uint32_t)v : sonidos::Id(name), pos); static volatile LONG n = 0; if (!id && sonidos::Has() && InterlockedIncrement(&n) <= 50) Log(LV_DEBUG, "Sound %.100s of %s did not play: it is not loaded now, there is no such sound, or it was not asked in the game's thread.", name, who.c_str()); return id;
}
static int ApiSoundStop(ChMod self, uint32_t id, uint32_t fade) { return sonidos::Stop(self, id, fade); }
static bool Place(const double* p, double r) { return p && r >= 0 && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]); }
static int ApiEntities(ChMod self, const double* pos, double radius, uint64_t lo, uint64_t hi, ChEntity* out, uint32_t cap) { std::string who; return CanFrame(self, who) && Place(pos, radius) && (!cap || out) ? entidades::Near(pos, radius, lo, hi, out, cap) : -1; }
static int ApiEnemy(ChMod self, uint64_t id, ChEnemy* out) { std::string who; return out && CanFrame(self, who) ? golpes::Enemy(id, out) : -1; }
static int ApiEntity(ChMod self, uint64_t id, ChEntity* out) { std::string who; return out && CanFrame(self, who) ? entidades::Info(id, out) : -1; }
static int ApiWorld(ChMod self, ChWorld* out) { std::string who; if (!CanFrame(self, who) || !out || out->size < sizeof(ChWorld)) return -1; return partida::Here() ? partida::World(*out) : -1; }
static int ApiOrders(ChMod self, uint32_t state, ChOrder* out, uint32_t cap) { std::string who; return (!cap || out) && CanFrame(self, who) ? partida::Orders(state, out, cap) : -1; }
static int ApiCargo(ChMod self, const double* pos, double radius, ChCargo* out, uint32_t cap) { std::string who; return CanFrame(self, who) && (!pos || Place(pos, radius)) && (!cap || out) ? partida::Cargo(pos, radius, out, cap) : -1; }
static ChHandle ApiActor(ChMod self, const ChActor* a, int* err) { std::string who; if (!CanFrame(self, who)) { if (err) *err = CHIRAL_ACTOR_ERR_OFF; return 0; } return actor::New(self, a, err); }
static int ApiActorState(ChMod self, ChHandle h, ChActorState* o) { return actor::State(self, h, o); } static int ApiActorPlace(ChMod self, ChHandle h, const double* p, const double* y) { return actor::Place(self, h, p, y); }
static int ApiActorPlay(ChMod self, ChHandle h, int i, int loop) { return actor::Play(self, h, i, loop); } static int ApiActorShow(ChMod self, ChHandle h, int v) { return actor::Show(self, h, v); }
static int ApiActorWalk(ChMod self, ChHandle h, const double* p, const double* y, float top, uint32_t flags) { return actor::WalkTo(self, h, p, y, top, flags); }
static uint64_t g_frameNow = 0;   // el fotograma en curso; solo el hilo del juego
static int ApiCamera(ChCamera* o) { return g_ready == 1 && camara::Get(o); }
static int ApiScreen(const double* p, float* xy) { return g_ready == 1 ? camara::Screen(p, xy) : -1; }
static int ApiRay(ChMod self, const double* a, const double* b, uint32_t flags, ChRayHit* o) { std::string who; return CanFrame(self, who) ? rayo::Ask(self, g_frameNow, a, b, flags, o) : -1; }
static int ApiGround(ChMod self, const double* p, double up, double down, double* z) { std::string who; return CanFrame(self, who) ? rayo::AskGround(self, g_frameNow, p, up, down, z) : -1; }
static int ApiBones(ChMod self, uint64_t id, ChBone* out, uint32_t cap) { std::string who; return CanFrame(self, who) && (!cap || out) ? cuerpo::Of(id, out, cap) : -1; }
static int ApiActorBones(ChMod self, ChHandle h, ChBone* out, uint32_t cap) { std::string who; return CanFrame(self, who) && (!cap || out) ? cuerpo::OfActor(self, h, out, cap) : -1; }
static int ApiMark(ChMod self, uint64_t id) { std::string who; return CanFrame(self, who) ? cuerpo::Mark(id, g_frameNow) : -1; }
static int ApiSamInfo(ChMod self, ChSam* o) { std::string who; return CanFrame(self, who) && g_ready == 1 && partida::Load(o); }
static int ApiText(ChMod self, uint32_t id, const char* text, const ChText* where) {
    std::string who; if (!CanFrame(self, who) || textos::g_off || g_off[8]) return 0; const char* why = nullptr; int r = textos::Set(self, id, text, where, &why); static volatile LONG n = 0; if (why && InterlockedIncrement(&n) <= 100) Log(LV_WARN, "Mod %s: a text was refused, because %s.", who.c_str(), why); return r;
}
static bool GameDir(std::wstring& d) { wchar_t exe[1024]; DWORD n = GetModuleFileNameW(nullptr, exe, _countof(exe)); wchar_t* sl = n && n < _countof(exe) ? wcsrchr(exe, L'\\') : nullptr; if (!sl) return false; d.assign(exe, sl - exe); return true; }
static datos::Store* Data(ChMod self, std::string& who) {   // con su candado
    std::wstring d; if (g_ready < 0 || datos::g_off || self >= _countof(datos::g_all) || !ModName(self, who) || fotograma::Hold(self) < 0) return nullptr; if (auto* s = datos::g_all[self]) return s; if (!GameDir(d)) return nullptr; for (auto& c : who) c = (char)tolower((unsigned char)c); return datos::Open(self, d + L"\\Chiral\\Data\\" + cargador::Wide(who) + L".dat", Log, who.c_str());
}
struct DataLock { DataLock() { AcquireSRWLockExclusive(&datos::g_lock); } ~DataLock() { ReleaseSRWLockExclusive(&datos::g_lock); } };
static int ApiDataGet(ChMod self, const char* key, void* out, uint32_t cap) { std::string who; if (!datos::Key(key)) return -1; DataLock l; auto* s = Data(self, who); return s ? datos::Get(s, key, out, cap) : -1; }
static int ApiDataSet(ChMod self, const char* key, const void* data, uint32_t size) { std::string who; if (!datos::Key(key)) return 0; DataLock l; auto* s = Data(self, who); return s && datos::Set(s, key, data, size, fotograma::Now()); }
static int ApiForeign(uintptr_t a, char* m, uint32_t n) { return ganchos::Foreign(a, m, n); }
static bool PhotoMode() { return g_ready == 1 && (mundo::Flags() & CHIRAL_ST_PHOTO_MODE); }
static int ApiNotify(ChMod self, const char* text, float secs) {
    std::string who; if (!text || !*text || g_ready < 0 || !ModName(self, who) || fotograma::Hold(self) < 0) return 0; { AcquireSRWLockShared(&g_modsLock); if (g_mods[self - 1]->name[0]) who = g_mods[self - 1]->name; ReleaseSRWLockShared(&g_modsLock); }
    static volatile LONG n = 0; if (InterlockedIncrement(&n) <= 3000) Log(LV_DEBUG, "Notice of %s: %.300s", who.c_str(), text);
    return avisos::Post(self, avisos::Wide(who.c_str(), 64), avisos::Wide(text, 200), !(secs > 0) ? 3 : secs < 1 ? 1 : secs > 10 ? 10 : secs);
}

// ---- H5: ajustes de cada mod -------------------------------------------------------------------------------------------------
static ajustes::Store* g_cfg[258] = {};   // no se liberan
static ajustes::Store* OpenCfg(ChMod id, const std::wstring& path) {
    std::string* head = new std::string("; Settings of " + ModName(id) + ". Change a value and restart the game. Delete this file to get the defaults back.\r\n"); auto* s = ajustes::Open(path, head->c_str(), ";");
    if (auto* o = (ajustes::Store*)InterlockedCompareExchangePointer((void* volatile*)&g_cfg[id], s, nullptr)) { delete s; delete head; return o; }
    if (!s->ok) Log(LV_WARN, "The settings of %s could not be read (is the file saved as UTF-8?): it uses its own, and the file is not touched.", ModName(id).c_str()); return s;
}
static ajustes::Store* Cfg(ChMod self) {   // un .asi suelto lo pide sin pasar por el cargador, y quiza antes de que Chiral este lista
    std::string who; if (g_ready < 0 || self >= _countof(g_cfg) || !ModName(self, who)) return nullptr; if (auto* s = g_cfg[self]) return s;
    wchar_t exe[1024], d[1100]; DWORD n = GetModuleFileNameW(nullptr, exe, _countof(exe)); wchar_t* sl = n && n < _countof(exe) ? wcsrchr(exe, L'\\') : nullptr; if (!sl || !WF(d, L"%.*s\\Chiral", (int)(sl - exe), exe)) return nullptr;
    CreateDirectoryW(d, nullptr); std::wstring c = std::wstring(d) + L"\\Config"; CreateDirectoryW(c.c_str(), nullptr); return OpenCfg(self, c + L"\\" + cargador::Wide(who) + L".ini");
}
static int ApiConfigGet(ChMod self, const char* key, const char* def, char* out, uint32_t cap) {
    if (out && cap) *out = 0; std::string s, k, v, d; if (!def || !ajustes::Key(key, s, k) || !ajustes::Value(def, d)) return -1; auto* c = Cfg(self); if (!c) return -1;
    if (!ajustes::Get(c, s, k, v)) { ajustes::Set(c, s, k, &d); v = d; } else if (v.size() > 1024 || !ajustes::Utf8Ok(v)) v = d;
    if (out && cap) { size_t n = v.size(); if (n >= cap) { n = cap - 1; while (n && ((uint8_t)v[n] & 0xC0) == 0x80) n--; } memcpy(out, v.data(), n); out[n] = 0; } return (int)v.size();
}
static double ApiConfigNum(ChMod self, const char* key, double def) { char t[1100]; double d; return ApiConfigGet(self, key, ajustes::NumText(def).c_str(), t, sizeof(t)) >= 0 && ajustes::Number(t, d) ? d : def; }
static int ApiConfigSet(ChMod self, const char* key, const char* value) { std::string s, k, v; if (!ajustes::Key(key, s, k) || (value && !ajustes::Value(value, v))) return 0; auto* c = Cfg(self); return c && ajustes::Set(c, s, k, value ? &v : nullptr); }
static int ApiConfigSetNum(ChMod self, const char* key, double value) { return value - value == 0 ? ApiConfigSet(self, key, ajustes::NumText(value).c_str()) : 0; }

#include "lua_mod.h"
#include "informe.h"
static int ApiModsList(ChModInfo* out, uint32_t max) {
    std::vector<guion::Mod*> lua; AcquireSRWLockShared(&guion::g_lock); lua = guion::g_all; ReleaseSRWLockShared(&guion::g_lock); ModsRead k; for (size_t i = 0; out && i < g_mods.size() && i < max; i++) {
        ChModInfo m = {}; strcpy_s(m.id, g_mods[i]->id); strcpy_s(m.version, g_mods[i]->version); strncpy_s(m.name, g_mods[i]->name, _TRUNCATE); LONG h = fotograma::Hold((ChMod)i + 1); m.state = h < 0 ? CHIRAL_MOD_STOPPED : h ? CHIRAL_MOD_LOADING : CHIRAL_MOD_RUNNING; for (auto* x : lua) if (x->id == i + 1) { m.lua = 1; if (x->state < 0) m.state = CHIRAL_MOD_STOPPED; else if (!x->state && m.state == CHIRAL_MOD_RUNNING) m.state = CHIRAL_MOD_LOADING; } out[i] = m; } return (int)g_mods.size();
}
int guion::ApiModsListLua(lua_State* L) { static ChModInfo v[256]; int n = ApiModsList(v, 256); return PushList(L, v, n, 256, [](lua_State* L, const ChModInfo& m) { lua_createtable(L, 0, 5); Str(L, "id", m.id); if (m.version[0]) Str(L, "version", m.version); Str(L, "name", m.name[0] ? m.name : m.id); Str(L, "state", m.state < 0 ? "stopped" : m.state ? "running" : "loading"); Bool(L, "lua", m.lua != 0); }); }
static int LuaState() { return g_luaState < 0 || fotograma::g_state == -1 ? -1 : g_modsState == 1 && !guion::g_pending ? 1 : 0; }

// Diagnostico en cada fotograma, solo con DevMode: cambios de estado, de Sam y pausas largas entre fotogramas.
static volatile LONG g_seen = 0;
static void EachStick();
// Un fallo dentro de una pieza de Chiral apaga esa pieza, no el juego.
template <class F> static bool Tried(F go) { __try { go(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { if (GetExceptionCode() == EXCEPTION_STACK_OVERFLOW) _resetstkoflw(); } return false; }
template <class F> static void Piece(int k, const char* name, F go) { if (g_off[k] || Tried(go)) return; g_off[k] = true; Log(LV_ERROR, "Chiral itself failed in \"%s\". That part is off until the game restarts. Please report it with this file.", name); }
static void EachFrame(const ChFrame* f, void* arg) {
    static const char* const kStep[] = { "sam", "online", "entities", "hits", "attacks", "saves", "actors", "messages", "texts" }; static double sum = 0, top = 0, t60 = 0; static int nf = 0, who = 0; double t0 = g_dev ? fotograma::Now() : 0, tn = t0; int k = 0;
    g_frameNow = f->number; { static uint64_t was = 0; static int n = 0; uint64_t lo = 0; if (g_events && mundo::Raw(CHIRAL_RAW_STATES_LOW, &lo)) { lo &= 1ull << 22 | 1ull << 48; if (lo != was && n++ < 40) Log(LV_INFO, "Game states 22 and 48: %d %d.", (int)(lo >> 22 & 1), (int)(lo >> 48 & 1)); was = lo; } }   // escenas dentro del juego: por saber cuando se encienden
    auto lap = [&] { if (g_dev) { double x = fotograma::Now(); if (x - tn > top) { top = x - tn; who = k; } tn = x; k++; } };   // cuanto tarda lo de Chiral en cada fotograma, con los avisos que reciben los mods
    if (g_events || g_tele) Piece(0, "sam", [&] { sam::Step(f); }); lap(); if (g_events) Piece(1, "online", [&] { enlinea::Step(f); }); lap(); if (g_events) Piece(2, "entities", [&] { entidades::Step(f); }); lap(); if (g_events) Piece(3, "hits", [&] { golpes::Step(f); if (g_dev) golpes::Diag(); }); lap(); if (g_events) Piece(10, "attacks", [&] { ataques::Step(f); }); lap();
    if (g_events) Piece(4, "saves", [&] { partida::Step(f); }); if (g_events) Piece(9, "orders", [&] { partida::OrdersStep(f); }); lap(); Piece(5, "actors", [&] { actor::Step(f); }); lap(); Piece(6, "sounds", [&] { sonidos::Step(); }); Piece(7, "messages", [&] { mensajes::Step(f->number); }); lap(); Piece(8, "texts", [&] { textos::Step(); }); lap();
    if (g_dev) { sum += tn - t0; nf++; if (!t60) t60 = tn; if (tn - t60 >= 60) { Log(LV_INFO, "Chiral's own time in the last %.0f s: %.3f ms per frame, %.0f frames per second. The longest step: %.2f ms (%s).", tn - t60, sum * 1000 / nf, nf / (tn - t60), top * 1000, kStep[who]); sum = top = 0; nf = 0; t60 = tn; if (golpes::g_state == 1) Log(LV_INFO, "Hits so far: %ld from the game, %ld in another thread, %ld on something unknown, %ld touches and wear, %ld only aiming, %ld noted, %ld of them the same blow again.", golpes::g_n[0], golpes::g_n[1], golpes::g_n[2], golpes::g_n[4], golpes::g_n[6], golpes::g_n[3], golpes::g_n[5]); if (ataques::g_state == 1) Log(LV_INFO, "Attacks so far: %ld shots, %ld blasts, %ld and %ld samples of blows, %ld not known; %ld told, %ld reached a character.", ataques::g_n[0], ataques::g_n[1], ataques::g_n[2], ataques::g_n[3], ataques::g_n[4], ataques::g_n[5], ataques::g_n[6]); } }
    if (!g_seen) { InterlockedExchange(&g_seen, 1); Log(LV_INFO, "Frame: running in the game's thread (%lu).", GetCurrentThreadId()); }
    if (!g_dev) return;
    {   // Tirones: los fotogramas largos mientras se juega, y cuanto de cada uno fue de Chiral y de los mods que lo usan. Lo que un mod hace por su cuenta, fuera de Chiral, no se ve aqui.
        static bool was = false; static int n = 0, n50 = 0, n100 = 0; static double t = 0, played = 0, in = 0, worst = 0, worstIn = 0, topIn = 0; bool play = (mundo::Flags() & CHIRAL_ST_PLAYING) != 0;
        if (play && was) { double d = f->delta, x = fotograma::g_inside; n++; played += d; in += x; if (d > 0.05) n50++; if (d > 0.1) n100++; if (d > worst) { worst = d; worstIn = x; } if (x > topIn) topIn = x; }
        was = play; if (!t) t = f->time;
        if (f->time - t >= 60) { if (n) Log(LV_INFO, "Frames in the last %.0f s of play: %d; %d over 50 ms, %d over 100 ms. The longest: %.0f ms, %.1f of them in Chiral and what mods do through it (hooks not counted). Those take %.2f ms per frame, %.1f at most.", played, n, n50, n100, worst * 1000, worstIn * 1000, in * 1000 / n, topIn * 1000); n = n50 = n100 = 0; played = in = worst = worstIn = topIn = 0; t = f->time; }
    }
    EachStick();
    static uint64_t was = ~0ull; static uintptr_t sam = ~(uintptr_t)0; static int n = 0, act = -2, mode = -1; static double t10 = 0; static uint64_t n10 = 0;
    if (n > 10000) return;
    uint64_t fl = mundo::Flags(), lo = 0, hi = 0, scr = 0; uintptr_t s = mundo::Sam(); int a = mundo::Action(); uint8_t m = 0; if (mundo::R((uintptr_t)arg, m) && m != mode) { n++; Log(LV_DEBUG, "Frame: update mode %d -> %d.", mode, m); mode = m; }
    if (f->delta > 1.0) { char t[300]; mundo::FlagText(was == ~0ull ? 0 : was, t, sizeof(t)); n++; Log(LV_DEBUG, "Frame: %.1f s without frames; before: %s.", f->delta, t); }
    if (fl != was) { char t[300]; was = fl; mundo::FlagText(fl, t, sizeof(t)); mundo::Raw(CHIRAL_RAW_STATES_LOW, &lo); mundo::Raw(CHIRAL_RAW_STATES_HIGH, &hi); mundo::Raw(CHIRAL_RAW_SCREEN, &scr); n++;
        Log(LV_DEBUG, "State: %s (raw %llX %llX, screen %llX).", t, (unsigned long long)lo, (unsigned long long)hi, (unsigned long long)scr); }
    if (s != sam) { double p[3] = {}; sam = s; bool ok = mundo::SamPos(p); n++; if (s) Log(LV_DEBUG, "Sam: entity %016llX at %.1f %.1f %.1f%s.", (unsigned long long)s, p[0], p[1], p[2], ok ? "" : " (unreadable)"); else Log(LV_DEBUG, "Sam: none."); }
    if (a != act) { act = a; n++; Log(LV_DEBUG, "Sam: action %d.", a); }
    if (f->time - t10 >= 60) { Log(LV_DEBUG, "Frame: %.0f per second over the last minute.", (double)(f->number - n10) / (f->time - t10)); t10 = f->time; n10 = f->number; }
}
// Lo pulsado, solo con DevMode. Las teclas de escribir no se anotan nunca: por ahi podria pasar una contrasena.
static void EachInput(const ChInputEvent& e) {
    static int n = 0; if (!g_dev || n > 20000) return;
    if (e.kind == CHIRAL_IN_BUTTON) { int i = 0; while (i < 18 && !(e.code >> i & 1)) i++; n++; Log(LV_DEBUG, "Input: %s %s (%s).", mandos::kBtn[i], e.down ? "down" : "up", mandos::kDev[e.device < 6 ? e.device : 0]); return; }
    uint32_t c = e.code; bool safe = c > 0xFF || c == 0x01 || c == 0x1D || c == 0x29 || c == 0x2A || c == 0x36 || c == 0x38 || (c >= 0x3B && c <= 0x44) || c == 0x57 || c == 0x58; if (c == 0xE01C || c == 0xE035) safe = false;
    if (safe) { n++; Log(LV_DEBUG, "Input: %s 0x%X %s.", c >= CHIRAL_MOUSE_LEFT && c <= CHIRAL_MOUSE_X2 ? "mouse button" : "key", c, e.down ? "down" : "up"); }
}
static void EachStick() {   // y los sticks y gatillos, al llegar a un extremo
    static int was[6] = {}, n = 0; ChInput s = { sizeof(s) }; if (n > 1000 || !entrada::State(&s, false)) return; const float v[6] = { s.lx, s.ly, s.rx, s.ry, s.l2, s.r2 };
    static const char* const nm[6][2] = { {"left stick left", "left stick right"}, {"left stick down", "left stick up"}, {"right stick left", "right stick right"}, {"right stick down", "right stick up"}, {"", "L2 full"}, {"", "R2 full"} };
    for (int i = 0; i < 6; i++) { int d = v[i] > 0.95f ? 1 : v[i] < -0.95f ? -1 : v[i] < 0.5f && v[i] > -0.5f ? 0 : was[i]; if (d != was[i]) { was[i] = d; if (d) { n++; Log(LV_DEBUG, "Input: %s.", nm[i][d > 0]); } } }
}
static void FrameName(ChMod m, char* out, size_t n) { std::string s = ModName(m); strncpy_s(out, n, s.c_str(), _TRUNCATE); }
// Con el turno de los mods tomado y las firmas ya resueltas.
// Migas: antes de tocar algo delicado se apunta en Cache\step.txt, y se borra a los 5 s. Si al arrancar sigue ahi, el juego se cerro justo entonces: esa pieza queda apagada esta vez.
struct CrumbOf { std::string what; DWORD end; }; static SRWLOCK g_crumbLock = SRWLOCK_INIT; static std::vector<CrumbOf> g_crumbs; static std::string g_skip; static volatile LONG g_crumbN = 0;
static std::wstring CrumbFile() { return std::wstring(g_dir) + L"\\Cache\\step.txt"; }
static void CrumbsWrite() { std::string s; for (auto& c : g_crumbs) s += c.what + "\n"; if (s.empty()) DeleteFileW(CrumbFile().c_str()); else cargador::Write(CrumbFile(), s); InterlockedExchange(&g_crumbN, (LONG)g_crumbs.size()); }   // con la cerradura tomada
static bool Crumb(const char* what) {
    AcquireSRWLockExclusive(&g_crumbLock); bool skip = ("\n" + g_skip).find("\n" + std::string(what) + "\n") != std::string::npos; if (!skip) { DWORD end = GetTickCount() + (strncmp(what, "actor", 5) ? 5000 : 30000); bool had = false; for (auto& c : g_crumbs) if (c.what == what) { c.end = end; had = true; } if (!had) g_crumbs.push_back({ what, end }); CrumbsWrite();   // el primer personaje para el juego hasta 9 s; si va bien, avisa antes
    } ReleaseSRWLockExclusive(&g_crumbLock); return !skip;
}
static void CrumbSafe(const char* what) { AcquireSRWLockExclusive(&g_crumbLock); for (auto& c : g_crumbs) if (c.what == what) c.end = GetTickCount(); ReleaseSRWLockExclusive(&g_crumbLock); }   // la borra el hilo de disco
static void CrumbsStart() { std::string t; if (cargador::Read(CrumbFile(), t) != 1) return; for (char c : t) if (c != '\r') g_skip += c; DeleteFileW(CrumbFile().c_str()); std::string s = g_skip; for (char& c : s) if (c == '\n') c = ' '; Log(LV_WARN, "Last time the game closed while Chiral was setting up: %.200s. That stays off this time.", s.c_str()); }
static void CrumbsStep() { if (!g_crumbN) return; AcquireSRWLockExclusive(&g_crumbLock); size_t n = g_crumbs.size(); DWORD now = GetTickCount(); for (size_t i = 0; i < g_crumbs.size();) if ((int)(now - g_crumbs[i].end) >= 0) g_crumbs.erase(g_crumbs.begin() + i); else i++; if (g_crumbs.size() != n) CrumbsWrite(); ReleaseSRWLockExclusive(&g_crumbLock); }
static bool Connected(const char* id) { AcquireSRWLockShared(&g_modsLock); bool r = false; for (auto* m : g_mods) if (!_stricmp(m->id, id)) r = true; ReleaseSRWLockShared(&g_modsLock); return r; }
static void StartWorld() {
    auto at = [](const char* name) -> uintptr_t { for (auto& s : g_sigs) if (s.how != firmas::H_NONE && s.name == name) return g_base + s.rva; return 0; };
    mundo::Dirs d = {}; d.game = at("State.Game"); d.gameVt = at("State.Game.Class"); d.ship = at("State.Ship"); d.shipVt = at("State.Ship.PrivateRoom.Class"); d.hud = at("State.Hud");
    d.players = at("State.Players"); d.playersVt = at("State.Players.Class"); d.samVt = at("Sam.Entity.Class"); d.action = at("Sam.Action.Zipline") && at("Sam.Action.Monorail"); mundo::d = d;
    enlinea::g_login = at("Online.Login"); enlinea::g_loginVt = at("Online.Login.Class"); enlinea::g_mgr = at("Structures.Manager"); enlinea::g_mgrVt = at("Structures.Manager.Class"); enlinea::g_area = (enlinea::AreaFn)at("Structures.SameArea");
    sam::g_set = g_tele ? at("Sam.SetTransform") : 0; sam::g_say = puertas::g_say = ganchos::g_say = Log; sam::g_flags = WithModal; sam::g_crumb = puertas::g_crumb = Crumb; sam::g_safe = CrumbSafe;  puertas::g_connected = Connected; puertas::g_sig = SigResolve; puertas::g_base = ganchos::g_base = g_base; ganchos::g_id = ModId; ocultar::g_told = BlockTold;
    fotograma::g_publish = [](const std::vector<atajos::Bind*>& b) { uint64_t f = WithModal(); if (f & CHIRAL_ST_PLAYING) InterlockedExchange(&puertas::g_played, 1); if (ocultar::g_want) ocultar::Publish(f, b); };
    ocultar::g_hold = [](ChMod m) { return fotograma::Hold(m) != 0; };
    fotograma::g_crash = [](ChMod m) { ocultar::Drop(m, "crash", true); actor::CancelMod(m); sonidos::CancelMod(m); textos::CancelMod(m); }; fotograma::g_drop = [](ChMod m) { ocultar::Drop(m, "cancel", true); sam::CancelMod(m); actor::CancelMod(m); mensajes::CancelMod(m); sonidos::CancelMod(m); textos::CancelMod(m); ganchos::CancelMod(m); };
    entidades::g_mgr = at("Frame.Manager"); entidades::g_mgrVt = at("Frame.Manager.Class"); entidades::g_lo = g_base; entidades::g_hi = g_base + ganchos::g_size; entidades::g_dmgType = at("Npc.Damage.Type"); { static const char* const n[] = { "Npc.Life.Class", "Npc.Life.Bandit.Class", "Npc.Life.Warrior.Class", "Npc.Life.Mech.Class", "Npc.Life.Neil.Class" }; for (int i = 0; i < 5; i++) entidades::g_life[i] = at(n[i]); } entidades::g_lowType = at("Npc.Low.Type"); entidades::g_lowVt = at("Npc.Low.Class");
    partida::g_weather = at("World.Weather"); partida::g_weatherVt = at("World.Weather.Class"); partida::g_rain = (partida::RainFn)at("World.Weather.Rain"); partida::g_type = (partida::TypeFn)at("World.Weather.Type"); partida::g_game = at("World.Game"); partida::g_gameVt = at("World.Game.Class"); partida::g_orders = at("Orders.System"); partida::g_ordersVt = at("Orders.System.Class");
    partida::g_cargo = at("Cargo.Manager"); partida::g_cargoVt = at("Cargo.Manager.Class"); partida::g_itemVt = at("Cargo.Item.Class"); partida::g_weigh = (partida::WeightFn)at("Cargo.Weight"); partida::g_lock = at("Cargo.Lock"); partida::g_app = at("Save.Application"); partida::g_saveVt = at("Save.System.Class");
    { auto& h = golpes::d; h.mgr = at("Frame.Manager"); h.slot = at("Frame.Manager.Class") ? at("Frame.Manager.Class") + 0x20 : 0; h.final = at("Hurt.Final"); h.attacker = at("Hurt.Attacker") != 0; h.link[0] = at("Hurt.Link.Class"); h.link[1] = at("Hurt.Link.Game.Class"); h.ctx[0] = at("Hurt.Context.Class"); h.ctx[1] = at("Hurt.Context.Game.Class"); h.mind = at("Sam.Mind") != 0;
      h.comp = at("Enemy.Component.Class"); h.ind = at("Enemy.Individual.Class"); h.aim = at("Enemy.Aim") != 0; h.info = at("Enemy.Info"); h.infoVt = at("Enemy.Info.Class"); }
    { auto& q = ataques::d; q.flush = at("Attack.Queue") ? at("Attack.Flush") : 0; q.blast = at("Attack.Blast"); q.sphere = at("Attack.Sphere"); q.capsule = at("Attack.Capsule"); q.sure = at("Attack.Blast.Start") + 0x65 == q.blast && at("Attack.Sphere.Start") + 0x49 == q.sphere && at("Attack.Capsule.Start") + 0x5E == q.capsule; golpes::g_table = at("Attack.Table");
      for (uintptr_t a : { q.flush, q.blast, q.sphere, q.capsule }) if (a) ganchos::g_guard.push_back({ (uint32_t)(a - g_base), 16, "Chiral itself", false }); }
    cuerpo::g_model = at("Body.Model.Class"); cuerpo::g_mark = { at("Enemy.Marks"), at("Enemy.Mark.Add"), at("Enemy.Mark.Has"), at("Enemy.Mark.Notify.Class"), at("Entity.Send") }; mundo::g_speed = at("World.TimeScale");
    partida::g_phase = at("World.Phase"); partida::g_phaseVt = at("World.Phase.Class"); partida::g_load = at("Sam.Load") != 0; camara::g_view = at("Camera.View") != 0; sam::g_ground = [](const double* p, double* z) { return rayo::Ground(p, 2, 50, z); };
    actor::Wire(at, g_base, (uint32_t)ganchos::g_size);
    mensajes::g_id = ModId; sonidos::g_say = Log; sonidos::g_sys = at("Sound.System"); sonidos::Find((HMODULE)g_base);
    fotograma::g_say = Log; fotograma::g_name = FrameName; fotograma::g_each = EachFrame; fotograma::g_input = EachInput; entrada::g_say = Log; fotograma::g_flags = WithModal; avisos::g_say = Log; avisos::g_hide = PhotoMode;
    uintptr_t cls = at("Frame.Manager.Class"), upd = at("Frame.Update");
    const char* bad = cls && upd ? fotograma::Install(cls + 0x10, upd) : "its signatures are missing"; if (bad) InterlockedExchange(&fotograma::g_state, -1);
    if (bad) Log(LV_WARN, "Frame: not available (%s). Mods that need it will not run.", bad); else Log(LV_INFO, "Frame: ready (one pointer changed, no game code).");
    static const char* const f[] = { "states", "ship", "screen", "sam", "action" }; bool ok[] = { mundo::HasStates(), mundo::HasShip(), mundo::HasScreen(), mundo::HasSam(), mundo::HasAction() };
    for (int i = 0; i < 5; i++) if (!ok[i]) Log(LV_WARN, "Feature %s is not available in this game version: its signatures are missing.", f[i]);
}
// Toda la tabla pasa por aqui: si a un mod casi no le queda pila (recursion sin fin), falla ya, antes de que Chiral coja una cerradura que no podria soltar.
static void Room() { ULONG_PTR lo, hi; GetCurrentThreadStackLimits(&lo, &hi); if ((ULONG_PTR)&lo - lo < 48 * 1024 && hi - lo > 200 * 1024) RaiseException(EXCEPTION_STACK_OVERFLOW, EXCEPTION_NONCONTINUABLE, 0, nullptr); }
template <auto F> struct Guard; template <class R, class... A, R (*F)(A...)> struct Guard<F> { static R Go(A... a) { Room(); return F(a...); } };
template <auto F> static constexpr auto G = &Guard<F>::Go;
static const ChiralApi g_api = { sizeof(ChiralApi), CHIRAL_ABI, G<BaseVersion>, G<IsReady>, G<GameBase>, G<GameVer>, G<SigResolve>, G<ApiLogText>,
                                 G<ApiDeclare>, G<ApiRequire>, G<ApiModVersion>, G<ApiPublish>, G<ApiLookup>,
                                 G<ApiFeature>, G<ApiOnFrame>, G<ApiCancel>, G<ApiFlags>, G<ApiRaw>, G<ApiSam>, G<ApiSamPos>, G<ApiSamAction>, G<ApiSymbol>,
                                 G<ApiInput>, G<ApiKey>, G<ApiOnInput>, G<ApiFocused>,
                                 G<ApiRun>, G<ApiTimer>, G<ApiBind>, G<ApiNotify>,
                                 G<ApiConfigGet>, G<ApiConfigNum>, G<ApiConfigSet>, G<ApiConfigSetNum>,
                                 G<ApiHide>, G<ApiBlock>, G<ApiKeep>, G<ApiCover>, G<ApiOnEvent>, G<ApiTeleport>, G<ApiHook>, G<ApiUnhook>, G<ApiForeign>, G<ApiOnline>, G<ApiStructures>,
                                 G<ApiSend>, G<ApiOnMessage>, G<ApiSound>, G<ApiSoundStop>, G<ApiEntities>, G<ApiEnemy>, G<ApiEntity>, G<ApiWorld>, G<ApiOrders>, G<ApiCargo>, G<ApiActor>, G<ApiActorState>, G<ApiActorPlace>, G<ApiActorPlay>, G<ApiActorShow>,
                                 G<ApiActorWalk>, G<ApiCamera>, G<ApiScreen>, G<ApiRay>, G<ApiGround>, G<ApiText>, G<ApiSamInfo>, G<ApiDataGet>, G<ApiDataSet>, G<ApiModsList>,
                                 G<ApiBones>, G<ApiActorBones>, G<ApiMark> };

static ChMod Connect(const char* mod_id, bool& fresh) {   // 0 = no caben mas
    ChMod id = 0; fresh = false; AcquireSRWLockExclusive(&g_modsLock);
    for (size_t i = 0; i < g_mods.size(); i++) if (!_stricmp(g_mods[i]->id, mod_id)) id = (ChMod)(i + 1);
    if (!id && g_mods.size() < 256) { ModRec* m = new ModRec{}; strcpy_s(m->id, mod_id); g_mods.push_back(m); id = (ChMod)g_mods.size(); fresh = true; }
    ReleaseSRWLockExclusive(&g_modsLock); return id;
}
static void SayMod(ChMod id) { AcquireSRWLockShared(&g_modsLock); ModRec* m = id >= 1 && id <= g_mods.size() ? g_mods[id - 1] : nullptr; ReleaseSRWLockShared(&g_modsLock); if (m && g_log && !InterlockedExchange(&m->said, 1)) Log(LV_INFO, "Mod %s connected.", m->id); }
static void SayMods() { for (ChMod i = 1; i <= 256; i++) { AcquireSRWLockShared(&g_modsLock); ModRec* m = i <= g_mods.size() ? g_mods[i - 1] : nullptr; ReleaseSRWLockShared(&g_modsLock); if (!m) return; bool late = !m->said; SayMod(i); if (late && m->version[0]) Log(LV_INFO, "Mod %s is version %s.", m->id, m->version); } }   // un .asi suelto puede conectarse antes de que el registro este abierto
extern "C" __declspec(dllexport) const ChiralApi* Chiral_Connect(uint32_t abi, const char* mod_id, ChMod* out_self) {
    if (abi != CHIRAL_ABI || !mod_id) return nullptr;
    if (!ValidId(mod_id)) { Log(LV_WARN, "A mod tried to connect with an invalid name (letters, digits, '.', '-' and '_', up to 48)."); return nullptr; }
    bool fresh; ChMod id = Connect(mod_id, fresh); if (!id) return nullptr;
    if (fresh) SayMod(id);
    if (out_self) *out_self = id;
    return &g_api;
}

// ---- los mods de Chiral\Mods (H4) --------------------------------------------------------------------------------------------
// Cada uno carga en su hilo. Si uno tarda mas de 10 s se sigue con el siguiente: ni el juego ni los demas mods lo esperan.
#ifdef PRUEBA_BASE
enum { LOAD_WAIT = 1500, TELL_WAIT = 0 };
#else
enum { LOAD_WAIT = 10000, TELL_WAIT = 10000 };
#endif
struct LoadArg { guion::Mod* lua; std::shared_ptr<guion::Files> files; ChMod mod; ChiralModLoadFn fn; std::wstring dll; std::string dir; HANDLE done; volatile LONG ok, refs; };
static void Drop(LoadArg* a) { if (!InterlockedDecrement(&a->refs)) { CloseHandle(a->done); delete a; } }
static void LoadOne(LoadArg* a) {
    const char* dir = a->dir.c_str(); HMODULE m = LoadLibraryExW(a->dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32); DWORD e = GetLastError(); int r = 0; bool fine = false;
    if (!m) Log(LV_WARN, "Mods\\%s: main.dll could not be loaded (%s, error %lu).", dir, e == ERROR_BAD_EXE_FORMAT ? "it is not a 64 bit DLL" : e == ERROR_MOD_NOT_FOUND ? "it needs another DLL that is missing; build it with /MT" : "Windows refused it", e);
    else if (!(a->fn = (ChiralModLoadFn)GetProcAddress(m, "ChiralMod_Load"))) Log(LV_WARN, "Mods\\%s: main.dll does not export ChiralMod_Load.", dir);
    else { auto go = [&] { r = a->fn(&g_api, a->mod); }; fine = fotograma::Safe(a->mod, "load", nullptr, go); if (fine && !r) Log(LV_WARN, "Mods\\%s: the mod chose not to load.", dir); }
    if (fine && r) { InterlockedExchange(&fotograma::g_hold[a->mod], 0); InterlockedExchange(&a->ok, 1); Log(LV_INFO, "Mods\\%s: loaded.", dir); if (a->lua) guion::Queue(a->lua, a->files, false); }
    else { InterlockedExchange(&fotograma::g_hold[a->mod], -1); fotograma::CancelMod(a->mod); }   // la DLL se queda: puede tener hilos
}
static DWORD WINAPI LoadThread(LPVOID p) { LoadArg* a = (LoadArg*)p; LoadOne(a); SetEvent(a->done); Drop(a); return 0; }
static bool LoadMod(const std::wstring& root, const std::wstring& folder) {   // false = no cargo (y el registro dice por que)
    std::wstring d = root + L"\\" + folder; std::string u = cargador::Utf8(folder), t; const char* dir = u.c_str(); if (cargador::Read(d + L"\\mod.ini", t) != 1) { Log(LV_WARN, "Mods\\%s: there is no mod.ini (or it cannot be read): skipped.", dir); return false; }
    cargador::Ini i = cargador::ParseIni(t);
    if (!ValidId(i.id.c_str()) || !ValidVer(i.version.c_str())) { Log(LV_WARN, "Mods\\%s: its mod.ini needs a valid id (letters, digits, '.', '-' and '_', up to 48) and version (like 1.0.0).", dir); return false; }
    if (!i.chiral.empty() && (!ValidVer(i.chiral.c_str()) || VerCmp(g_chiralVer, i.chiral.c_str()) < 0)) { Log(LV_WARN, "Mods\\%s needs Chiral Framework %.31s or newer, but this is %s. Update Chiral Framework.", dir, i.chiral.c_str(), g_chiralVer); return false; }
    if (!i.game.empty() && (!ValidVer(i.game.c_str()) || VerCmp(g_gameVer, i.game.c_str()) < 0)) { Log(LV_WARN, "Mods\\%s needs the game at version %.31s or newer, but it is %s.", dir, i.game.c_str(), g_gameVer); return false; }
    std::wstring dll = d + L"\\main.dll"; bool native = GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES, lua = GetFileAttributesW((d + L"\\main.lua").c_str()) != INVALID_FILE_ATTRIBUTES; if (!native && !lua) { Log(LV_WARN, "Mods\\%s: there is no main.lua or main.dll.", dir); return false; }
    if (lua && LuaState() < 0) { Log(LV_WARN, "Mods\\%s: it needs Lua, which is off%s.", dir, fotograma::g_state == 1 ? "" : " because Chiral could not hook the game's frame"); return false; }
    std::shared_ptr<guion::Files> files; if (lua && !(files = guion::ReadAll(d, dir))) return false;
    bool fresh; ChMod id = Connect(i.id.c_str(), fresh); if (!id || !fresh) { Log(LV_WARN, id ? "Mods\\%s: another mod with the id %s is already there: skipped." : "Mods\\%s: too many mods; %s is skipped.", dir, i.id.c_str()); return false; }
    InterlockedExchange(&fotograma::g_hold[id], 1); AcquireSRWLockExclusive(&g_modsLock); strcpy_s(g_mods[id - 1]->version, i.version.c_str()); strncpy_s(g_mods[id - 1]->name, i.name.c_str(), _TRUNCATE); ReleaseSRWLockExclusive(&g_modsLock);
    Log(LV_INFO, "Mods\\%s: %s %s%s%.60s.", dir, i.id.c_str(), i.version.c_str(), i.author.empty() ? "" : ", by ", i.author.c_str()); OpenCfg(id, d + L"\\config.ini");
    guion::Mod* lm = nullptr; if (lua) { lm = new guion::Mod; lm->id = id; lm->folder = u; lm->dir = d; lm->name = i.name.empty() ? i.id : i.name; lm->version = i.version; } if (!native) { InterlockedExchange(&fotograma::g_hold[id], 0); guion::Queue(lm, files, false); return true; }
    auto* a = new LoadArg{ lm, files, id, nullptr, dll, u, CreateEventW(nullptr, TRUE, FALSE, nullptr), 0, 2 }; HANDLE h = a->done ? CreateThread(nullptr, 0, LoadThread, a, 0, nullptr) : nullptr;
    if (!h) { InterlockedExchange(&fotograma::g_hold[id], -1); Log(LV_WARN, "Mods\\%s: no thread to load it.", dir); if (a->done) CloseHandle(a->done); delete a; return false; } CloseHandle(h);
    bool ok = true; if (WaitForSingleObject(a->done, LOAD_WAIT) != WAIT_OBJECT_0) Log(LV_WARN, "Mods\\%s is taking long to load. The others go on without waiting for it.", dir); else ok = a->ok != 0; Drop(a); return ok;
}
// El hilo "disco": todo lo que se escribe mientras se juega, y con DevMode, lo que cambio el autor del mod.
static bool g_cfgNew[258] = {};
static void FlushOne(ajustes::Store* s, double quiet, const char* what) { if (s && ajustes::Flush(s, quiet) < 0 && s->fails % 4 == 1) Log(LV_WARN, "%s could not be written%s.", what, s->fails >= 5 ? ": given up until the game restarts" : "; trying again"); }
static DWORD WINAPI DiskThread(LPVOID) {
    for (int n = 0;; n++) {
        Sleep(100); CrumbsStep(); if (n % 50 == 49) { ganchos::Watch(); informe::Write(); } FlushOne(g_binds, 0.3, "Chiral\\Binds.ini"); for (ChMod i = 1; i < _countof(g_cfg); i++) if (g_cfg[i]) FlushOne(g_cfg[i], 0.5, ("The settings of " + ModName(i)).c_str());
        for (ChMod i = 1; i < _countof(datos::g_all); i++) if (datos::g_all[i] && datos::Flush(i, fotograma::Now()) < 0 && datos::g_all[i]->fails % 4 == 1) Log(LV_WARN, "The data of %s could not be written%s.", ModName(i).c_str(), datos::g_all[i]->fails >= 5 ? ": given up until the game restarts" : "; trying again");
        if (!g_dev || n % 5) continue; for (ChMod i = 1; i < _countof(g_cfg); i++) g_cfgNew[i] = g_cfg[i] && ajustes::Changed(g_cfg[i]); guion::Watch([](ChMod i) { return i < _countof(g_cfgNew) && g_cfgNew[i]; });
    }
}
// Las firmas de cada mod (Mods\\<mod>\\signatures.ini), todas juntas y antes de cargar el primero. Al reves que las de Chiral, primero se busca, y la pista del
// autor solo sirve si no aparece (otro mod puede haber puesto un salto dentro): una pista suya no garantiza que el patron sea unico.
static firmas::Key g_key; static bool g_useCache = false;
static void ModSignatures(const std::wstring& root, const std::vector<cargador::Entry>& order) {
    std::vector<firmas::Sig> all; std::vector<std::string> ids;
    for (auto& e : order) if (e.on) {
        std::wstring d = root + L"\\" + e.dir; std::string t, dir = cargador::Utf8(e.dir), label = "Mods\\" + dir + "\\signatures.ini"; if (GetFileAttributesW((d + L"\\signatures.ini").c_str()) == INVALID_FILE_ATTRIBUTES || cargador::Read(d + L"\\mod.ini", t) != 1) continue;
        cargador::Ini n = cargador::ParseIni(t); const std::string& id = n.id; if (!ValidId(id.c_str()) || !ValidVer(n.version.c_str()) || (GetFileAttributesW((d + L"\\main.dll").c_str()) == INVALID_FILE_ATTRIBUTES && GetFileAttributesW((d + L"\\main.lua").c_str()) == INVALID_FILE_ATTRIBUTES)) continue;   // las mismas razones de LoadMod
        if ((!n.chiral.empty() && (!ValidVer(n.chiral.c_str()) || VerCmp(g_chiralVer, n.chiral.c_str()) < 0)) || (!n.game.empty() && (!ValidVer(n.game.c_str()) || VerCmp(g_gameVer, n.game.c_str()) < 0))) continue;
        bool twice = false; for (auto& x : ids) twice |= !_stricmp(x.c_str(), id.c_str()); if (twice) continue; ids.push_back(id);
        std::vector<firmas::Sig> v; if (firmas::LoadFile((d + L"\\signatures.ini").c_str(), label.c_str(), v, SigSay) < 0) { Log(LV_WARN, "%s could not be read: skipped.", label.c_str()); continue; }
        if (v.size() > 200) { Log(LV_WARN, "%s: only the first 200 signatures are used.", label.c_str()); v.resize(200); }
        for (auto& s : v) {
            if (s.name.size() > 96 || s.name.find_first_of(" \t:/") != std::string::npos) { Log(LV_WARN, "%s: %.96s is not a valid name (no spaces, ':' or '/', up to 96): skipped.", label.c_str(), s.name.c_str()); continue; }
            s.name = id + ":" + s.name; bool fixed = false; for (auto& o : g_sigs) fixed |= o.how != firmas::H_NONE && SameSig(o.name, s.name.c_str()); if (!fixed) all.push_back(s);   // una correccion en Signatures\\user gana
        }
    }
    firmas::Image im; if (!all.empty() && im.Open((void*)g_base)) {
        puertas::Turn turn(10000); wchar_t c[1024]; bool cache = g_useCache && WF(c, L"%s\\Cache\\mods.txt", g_dir); firmas::kScanMs = 6000; DWORD t0 = GetTickCount(); int miss = firmas::Resolve(im, all, cache ? c : nullptr, g_key, nullptr, false);
        for (auto& s : all) if (s.how == firmas::H_NONE) {
            uint32_t r = s.kind == firmas::K_RIP ? s.site : s.hint; if (!s.count && r && s.why == "not found" && firmas::Check(im, s, r)) { s.how = firmas::H_HINT; miss--; continue; }
            s.rva = s.siteFound = 0; Log(LV_WARN, "Signature %s NOT FOUND (%s): that mod may not work fully in this game version. A fix can go in Chiral\\Signatures\\user\\.", s.name.c_str(), s.why.c_str());
        } else Log(LV_DEBUG, "Signature %s = 0x%X (%s).", s.name.c_str(), s.rva, s.how == firmas::H_CACHE ? "cache" : "search");
        Log(miss ? LV_WARN : LV_INFO, "Signatures of mods: %d of %d found in %lu ms.", (int)all.size() - miss, (int)all.size(), GetTickCount() - t0); if (cache) firmas::SaveCache(c, g_key, all);
    }
    g_modSigs.swap(all); InterlockedExchange(&g_modSigsReady, 1);
}
static DWORD WINAPI ModsThread(LPVOID) {
    if (g_luaState == 0 && !guion::SelfTest()) { InterlockedExchange(&g_luaState, -1); Log(LV_ERROR, "Lua failed its own test on this computer: mods written in Lua do not run."); }
    std::wstring root = std::wstring(g_dir) + L"\\Mods", list = std::wstring(g_dir) + L"\\Mods.txt"; CreateDirectoryW(root.c_str(), nullptr); std::vector<std::wstring> dirs; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((root + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) { do if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.') dirs.push_back(fd.cFileName); while (FindNextFileW(h, &fd)); FindClose(h); }
    std::sort(dirs.begin(), dirs.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    std::string t, was; int r = cargador::Read(list, t), bad = 0, off = 0; was = t; auto order = cargador::Order(t, dirs);
    if (r < 0) Log(LV_WARN, "Chiral\\Mods.txt could not be read: every mod in the folder is loaded."); else if (t != was && !cargador::Write(list, t)) Log(LV_WARN, "Chiral\\Mods.txt could not be written.");
    ModSignatures(root, order);
    for (auto& e : order) if (!e.on) { off++; Log(LV_INFO, "Mods\\%s is off in Mods.txt.", cargador::Utf8(e.dir).c_str()); } else if (!LoadMod(root, e.dir)) { bad++; informe::Failed(cargador::Utf8(e.dir).c_str()); }
    Log(LV_INFO, "Mods: %d in the folder, %d off, %d with problems.", (int)order.size(), off, bad); InterlockedExchange(&g_modsState, 1);
    if (bad) {   // y una vez en pantalla, ya con el juego delante
        for (int i = 0; i < 600 && !(fotograma::g_tid && ApiFocused()); i++) Sleep(1000); Sleep(TELL_WAIT); char m[160]; sprintf_s(m, bad == 1 ? "%d mod could not load. The reason is in Chiral\\Chiral.log." : "%d mods could not load. The reasons are in Chiral\\Chiral.log.", bad);
        avisos::Post(0, L"Chiral Framework", avisos::Wide(m, 200), 8);
    }
    return 0;
}

#ifdef PRUEBA_BASE
extern "C" __declspec(dllexport) void Prueba_Ventana(HWND w) { textos::g_test = w; }
extern "C" __declspec(dllexport) void Prueba_Entrada(int foco, uint32_t botones, float lx) { InterlockedExchange(&g_pruebaFoco, foco); entrada::Lock l; entrada::g_core.Focus(foco != 0, entrada::Now()); mandos::Raw r = {}; r.b = botones; r.lx = lx; entrada::g_core.Pad(7, CHIRAL_DEV_DUALSENSE, r, entrada::Now()); }
#endif

// ---- la tabla ExportedSymbols: indice para symbol() (b3) y, con DevMode = on, su copia en Chiral\Dump (b2) ------------------------------------------------------
// Donde esta la tabla: el codigo que lee su numero de grupos, "movsxd rax, [rip+X]; mov r15, [r14]" (48 63 05 X 4D 8B 3E).
// En DS2 1.10.89.0 sale dos veces; se prueban las dos y vale la que tenga grupos con su tabla virtual dentro del juego.
static int FindTables(const uint8_t* b, uint32_t va, uint32_t vs, uintptr_t* out, int max) {
    int n = 0;
    __try {
        for (uint32_t i = va; i + 10 <= va + vs && n < max; i++)
            if (b[i] == 0x48 && b[i + 1] == 0x63 && b[i + 2] == 0x05 && b[i + 7] == 0x4D && b[i + 8] == 0x8B && b[i + 9] == 0x3E)
                out[n++] = (uintptr_t)(b + i + 7) + *(const int32_t*)(b + i + 3);
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return n;
}
static bool LoadSymbols() {
    firmas::Image im; if (!im.Open((void*)g_base)) return false;
    uintptr_t cand[8]; int nc = FindTables(im.b, im.text.va, im.text.vs, cand, 8);
    { int k = 0; for (int i = 0; i < nc; i++) if (cand[i] >= g_base && cand[i] + 16 <= g_base + im.size) cand[k++] = cand[i]; nc = k; }   // solo dentro del juego
    if (!nc) { Log(LV_WARN, "Symbols: the engine's table was not found in this game version; symbol() is off."); return false; }
    // Se llena mientras arranca el juego: esperar a que el numero de grupos no cambie en 3 s (como mucho 3 minutos).
    // Gana el candidato con mas simbolos legibles; se da por lleno cuando grupos y simbolos no cambian en 3 s seguidos.
    uintptr_t table = 0, lastAt = 0; long long last = -2; int same = 0, groups = 0;
    for (int t = 0; t < 180 && !table; t++) {
        long long best = -1; uintptr_t at = 0; int g = 0;
        for (int i = 0; i < nc; i++) { int gi = simbolos::Groups(cand[i], g_base, im.size); long long n = gi > 0 ? simbolos::Count(cand[i]) : -1; if (n > best) { best = n; at = cand[i]; g = gi; } }
        long long sig = best > 0 ? best * 100000 + g : -1;
        if (sig > 0 && sig == last && at == lastAt) { if (++same >= 3) { table = at; groups = g; } } else same = 0;
        last = sig; lastAt = at; Sleep(1000);
    }
    if (!table) {
        Log(LV_WARN, "Symbols: the engine's table stayed empty or unreadable for 3 minutes; symbol() is off.");
        for (int i = 0; i < nc; i++) { uint8_t h[16] = {}; simbolos::Rd(cand[i], h, 16);
            Log(LV_DEBUG, "  candidate game+0x%llX: %02X %02X %02X %02X %02X %02X %02X %02X  %02X %02X %02X %02X %02X %02X %02X %02X", (unsigned long long)(cand[i] - g_base),
                h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7], h[8], h[9], h[10], h[11], h[12], h[13], h[14], h[15]); }
        return false;
    }
    FILE* f = nullptr; wchar_t dir[1100], p[1200];
    if (g_dev && WF(dir, L"%s\\Dump", g_dir) && WF(p, L"%s\\symbols-%S.txt", dir, g_gameVer)) { CreateDirectoryW(dir, nullptr); f = _wfsopen(p, L"w", _SH_DENYWR); if (!f) Log(LV_WARN, "DevMode: could not write Chiral\\Dump."); }
    if (f) fprintf(f, "# Chiral Framework %s%s: ExportedSymbols of DS2.exe %s (table at game+0x%llX, %d groups)\n", g_chiralVer, CHIRAL_BUILD, g_gameVer, (unsigned long long)(table - g_base), groups);
    simbolos::Totals tt; bool ok = simbolos::Write(f, table, g_base, im.size, tt, &g_sym); if (f) fclose(f);
    Log(ok ? LV_INFO : LV_WARN, "Symbols: %d names of the game %s (%d functions, %d variables, %d unreadable)%s.", tt.symbols, ok ? "ready" : "read, then stopped: unexpected layout", tt.functions, tt.variables, tt.bad, f ? "; list in Chiral\\Dump" : "");
    return ok && !g_sym.empty();
}
static DWORD WINAPI SymbolsThread(LPVOID) { InterlockedExchange(&g_symState, LoadSymbols() ? 1 : -1);
    if (fotograma::g_state == 1) { for (int i = 0; i < 60 && !g_seen; i++) Sleep(1000); if (!g_seen) Log(LV_WARN, "Frame: the game has not called it for a minute. Mods that need it are not running."); }
    return 0; }

// ---- arranque ----------------------------------------------------------------------------------------------------------
static std::vector<std::wstring> Files(const wchar_t* pattern) {
    std::vector<std::wstring> r; WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) { do if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) r.push_back(fd.cFileName); while (FindNextFileW(h, &fd)); FindClose(h); }
    std::sort(r.begin(), r.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; }); return r;
}
// Devuelve false si las firmas son de otra version del juego: entonces sus pistas no se usan y todo se busca.
static bool LoadSignatures(const std::string& ver) {
    wchar_t p[1024]; char label[300]; bool own = true;
    if (!WF(p, L"%s\\Signatures\\DS2-%S.ini", g_dir, ver.c_str()) || (AF(label, "DS2-%s.ini", ver.c_str()), firmas::LoadFile(p, label, g_sigs, SigSay) < 0)) {
        own = false;
        Log(LV_WARN, "No signatures for game version %s. Trying the newest signature file; every address will be searched.", ver.c_str());
        if (!WF(p, L"%s\\Signatures\\DS2-*.ini", g_dir)) return false; auto f = Files(p);
        if (f.empty()) { Log(LV_ERROR, "No signature files in Chiral\\Signatures. Reinstall Chiral Framework."); return false; }
        if (WF(p, L"%s\\Signatures\\%s", g_dir, f.back().c_str())) { AF(label, "%S", f.back().c_str()); firmas::LoadFile(p, label, g_sigs, SigSay); }
    }
    if (WF(p, L"%s\\Signatures\\user\\*.ini", g_dir))   // correcciones de la comunidad: ganan, por nombre
        for (auto& u : Files(p)) { wchar_t q[1024]; if (!WF(q, L"%s\\Signatures\\user\\%s", g_dir, u.c_str())) { Log(LV_WARN, "A file in Signatures\\user has a name too long: skipped."); continue; } AF(label, "user\\%S", u.c_str()); if (firmas::LoadFile(q, label, g_sigs, SigSay) < 0) Log(LV_WARN, "%s could not be read: skipped.", label); }
    return own;
}

static void Start() {
    wchar_t exe[1024]; DWORD el = GetModuleFileNameW(nullptr, exe, _countof(exe)); if (!el || el >= _countof(exe)) { g_ready = -1; return; }
    wchar_t* sl = wcsrchr(exe, L'\\'); if (!sl || !WF(g_dir, L"%.*s\\Chiral", (int)(sl - exe), exe)) { g_ready = -1; return; }
    CreateDirectoryW(g_dir, nullptr);
    wchar_t p[1024], q[1024]; Settings st; if (WF(p, L"%s\\Chiral.ini", g_dir)) ReadSettings(p, st); g_logLevel = st.dev ? LV_DEBUG : st.level; g_dev = st.dev;
    if (!WF(p, L"%s\\Chiral.log", g_dir) || !WF(q, L"%s\\Chiral-previous.log", g_dir)) { g_ready = -1; return; } { wchar_t a[1024], b[1024]; for (int i = 3; i > 1; i--) if (WF(b, L"%s\\Chiral-previous-%d.log", g_dir, i) && (i > 2 ? WF(a, L"%s\\Chiral-previous-%d.log", g_dir, i - 1) : WF(a, L"%s\\Chiral-previous.log", g_dir))) MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING); } MoveFileExW(p, q, MOVEFILE_REPLACE_EXISTING);   // se guardan los cuatro ultimos
    g_log = _wfsopen(p, L"w", _SH_DENYWR);
    Log(LV_INFO, "Chiral Framework %s%s, ABI %u.", g_chiralVer, CHIRAL_BUILD, CHIRAL_ABI); SayMods();
    if (!st.enabled) { Log(LV_INFO, "Disabled in Chiral.ini (Enabled = off). Nothing else runs."); g_ready = -1; return; }

#ifdef PRUEBA_BASE   // solo en pruebas: DS2.exe cargado como imagen, sin ejecutarlo
    HMODULE game = GetModuleHandleW(L"DS2.exe"); GetModuleFileNameW(game, exe, _countof(exe));
#else
    HMODULE game = GetModuleHandleW(nullptr);
#endif
    std::string ver = GameVersion(exe); strcpy_s(g_gameVer, ver.c_str()); g_base = (uintptr_t)game;
    firmas::Image im; if (!im.Open((void*)g_base)) { Log(LV_ERROR, "Cannot read the game image."); g_ready = -1; return; }
    firmas::Key k; k.version = ver; k.stamp = im.stamp; k.imageSize = im.size;
    WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExW(exe, GetFileExInfoStandard, &fa)) k.fileSize = ((uint64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    Log(LV_INFO, "Game: DS2.exe %s, base %p.", ver.c_str(), (void*)g_base);


    bool hints = LoadSignatures(ver);
    if (g_sigs.empty()) { Log(LV_ERROR, "No signatures loaded: Chiral stays off."); g_ready = -1; return; }
    // Otros mods (Sam's Dooms, por ejemplo) enganchan por turnos con este mutex; leer con el turno evita ver un salto a medio escribir.
    wchar_t nm[80]; WF(nm, L"Local\\DS2SamTomorrow-%lu", GetCurrentProcessId()); HANDLE turn = CreateMutexW(nullptr, FALSE, nm); if (turn) WaitForSingleObject(turn, 30000);
    wchar_t cdir[1024], cache[1024]; bool useCache = WF(cdir, L"%s\\Cache", g_dir) && WF(cache, L"%s\\addresses.txt", cdir); if (useCache) CreateDirectoryW(cdir, nullptr);
    g_key = k; g_useCache = useCache;
    DWORD t0 = GetTickCount(), scan = 0; int miss = firmas::Resolve(im, g_sigs, useCache ? cache : nullptr, k, &scan, hints); DWORD ms = GetTickCount() - t0;
    sonidos::g_on = st.sounds; golpes::g_off = !st.hits; ataques::g_off = !st.attacks; actor::g_off = !st.actors; actor::g_max = st.actorsTop; rayo::g_off = !st.rays; camara::g_off = !st.camera; textos::g_off = !st.texts; datos::g_off = !st.data; golpes::g_noEnemies = !st.enemies; partida::g_offW = !st.weather; partida::g_offC = !st.cargo; actor::g_dev = st.dev; g_events = st.events; g_tele = st.tele; puertas::g_off = !st.hide; ganchos::g_off = !st.hooks; ganchos::g_size = im.size; CrumbsStart();
    { wchar_t gp[1024]; std::string gt; if (WF(gp, L"%s\\Signatures\\DS2-%S.protected.txt", g_dir, ver.c_str()) && cargador::Read(gp, gt) == 1) ganchos::LoadGuard(gt); if (ganchos::g_guard.empty() && st.hooks) Log(LV_INFO, "Hooks: there is no list of protected places for this game version."); }
    StartWorld();   // con el turno: nadie mas esta enganchando
    if (turn) { ReleaseMutex(turn); CloseHandle(turn); }

    int n = (int)g_sigs.size(), byHow[4] = {}; for (auto& s : g_sigs) byHow[s.how]++;
    for (auto& s : g_sigs) {
        if (s.how == firmas::H_NONE) Log(LV_WARN, "Signature %s NOT FOUND (%s): what needs it is turned off. A fix can go in Chiral\\Signatures\\user\\.", s.name.c_str(), s.why.c_str());
        else if (s.how == firmas::H_SCAN && s.hint && s.rva != s.hint) Log(LV_INFO, "Signature %s moved: 0x%X (was 0x%X).", s.name.c_str(), s.rva, s.hint);
        else Log(LV_DEBUG, "Signature %s = 0x%X (%s).", s.name.c_str(), s.rva, s.how == firmas::H_CACHE ? "cache" : s.how == firmas::H_HINT ? "hint" : "search");
        if (s.patched) Log(LV_INFO, "Signature %s: another mod already changed this code; found anyway.", s.name.c_str());
    }
    if (!miss) Log(LV_INFO, "All signatures found (%d/%d) in %lu ms: %d from cache, %d by hint, %d by search.", n, n, ms, byHow[firmas::H_CACHE], byHow[firmas::H_HINT], byHow[firmas::H_SCAN]);
    else Log(LV_WARN, "%d of %d signatures found in %lu ms (search %lu ms).", n - miss, n, ms, scan);
    if (useCache && !firmas::SaveCache(cache, k, g_sigs)) Log(LV_WARN, "Could not write the address cache.");
    if (!st.lua) { InterlockedExchange(&g_luaState, -1); Log(LV_INFO, "Lua is off in Chiral.ini."); } fotograma::g_pre = guion::Pump; sam::g_lua = g_events ? guion::SamEvent : nullptr; mensajes::g_lua = guion::Message; mensajes::g_waits = guion::Waits; enlinea::g_luaWants = guion::Wants;
    BindsReady(); if (g_dev) entrada::WatchKeys(); if (!entrada::Start()) Log(LV_WARN, "Input: part of it could not start.");
    InterlockedExchange(&g_ready, 1);
    Log(LV_INFO, "Ready."); InterlockedExchange(&fotograma::g_go, 1);
    Log(LV_INFO, "Self-check: frame=%s states=%s sam=%s input=on hide=%s events=%s teleport=%s hooks=%s (%d protected) lua=%s online=%s structures=%s.", fotograma::g_state == 1 ? "on" : "off", mundo::HasStates() ? "on" : "off", mundo::HasSam() ? "on" : "off", puertas::g_off ? "off" : "wait", g_events ? "on" : "off", sam::g_set ? "on" : "off", ganchos::g_off ? "off" : "on", (int)ganchos::g_guard.size(), g_luaState < 0 ? "off" : "on", enlinea::HasOnline() ? "on" : "off", enlinea::HasList() ? "on" : "off");
    if (HANDLE t = CreateThread(nullptr, 0, puertas::Thread, nullptr, 0, nullptr)) CloseHandle(t); else puertas::g_off = true;
    if (HANDLE t = CreateThread(nullptr, 0, DiskThread, nullptr, 0, nullptr)) CloseHandle(t);
    if (HANDLE t = CreateThread(nullptr, 0, ModsThread, nullptr, 0, nullptr)) CloseHandle(t); else InterlockedExchange(&g_modsState, -1);
    if (HANDLE t = CreateThread(nullptr, 0, SymbolsThread, nullptr, 0, nullptr)) CloseHandle(t); else InterlockedExchange(&g_symState, -1);
}

static DWORD WINAPI Init(LPVOID) {
    // Una sola copia por proceso, aunque el archivo se llame distinto.
    wchar_t nm[64]; WF(nm, L"Local\\ChiralFramework-%lu", GetCurrentProcessId());
    CreateMutexW(nullptr, FALSE, nm); if (GetLastError() == ERROR_ALREADY_EXISTS) { g_ready = -1; return 0; }   // esta copia no hace nada
    Start();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        // Con algunos cargadores tambien lo carga crs-handler.exe (informes de errores del juego): ahi no hace nada.
        wchar_t host[MAX_PATH] = L""; GetModuleFileNameW(nullptr, host, MAX_PATH); const wchar_t* hn = wcsrchr(host, L'\\');
        if (!_wcsnicmp(hn ? hn + 1 : host, L"crs-", 4)) return TRUE;
        InitializeCriticalSection(&g_logCs);
        HMODULE pin; GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&g_api, &pin);   // los mods guardan &g_api: nunca se descarga
        if (HANDLE t = CreateThread(nullptr, 0, Init, nullptr, 0, nullptr)) CloseHandle(t);
    }
    return TRUE;
}
