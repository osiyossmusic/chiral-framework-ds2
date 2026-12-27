// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// lua_mod.h (H5): los mods en Lua. Se incluye desde chiral.cpp, despues de las funciones de la API: Lua usa las mismas que un mod en C++.
// - Un estado por mod, en su propio monton de Windows: parar un mod es soltar lo suyo y destruir el monton, sin lua_close.
// - Lua solo corre en el hilo del juego. Los archivos los lee otro hilo; aqui llegan ya en memoria.
// - Sin io, os, package ni debug: ni se compilan. Instrucciones, memoria y tiempo con limite: un bucle sin fin para al mod, no al juego.
// - Lua va compilado como C++: sus errores son excepciones que no salen de lua_pcall. Un fallo de memoria lo recoge fotograma::Safe, por fuera.
#pragma once
#include <memory>
#include <set>
#pragma warning(push)
#pragma warning(disable: 4244 4310 4334 4702)
#include "lua/lua.h"
#include "lua/lauxlib.h"
#include "lua/lualib.h"
#pragma warning(pop)

namespace guion {

typedef std::map<std::string, std::string> Files;   // "lib/util.lua" en minusculas -> texto
enum { K_FRAME, K_INPUT, K_BIND, K_TIMER, K_ONCE, K_EVENT, K_HOLD };
struct Mod; struct Ref { Mod* m; int ref; ChHandle h; int kind, errors; std::string ev; };
struct Mod {
    ChMod id = 0; std::string folder, name, version; std::wstring dir; std::shared_ptr<Files> files; lua_State* L = nullptr; HANDLE heap = nullptr; size_t mem = 0;
    long long left = 0, frameLeft = 0; double until = 0; uint64_t frame = 0; const char* dead = nullptr; int state = 0, reloads = 0;   // state: 0 en espera, 1 en marcha, -1 parado
    std::map<ChHandle, Ref*> refs; double tokens = 100, tokenT = 0; double hushT = -9; int hushed = 0, tries = 0; bool cfg = false; std::vector<double> stamp, stampWas; ChHandle block = 0;
};
struct Job { Mod* m; std::shared_ptr<Files> files; bool reload; };
static const long long CALL = 5000000, FRAME = 20000000, MAIN = 100000000; static const size_t MEM = 64u << 20;
static SRWLOCK g_lock = SRWLOCK_INIT; static std::vector<Job> g_jobs; static std::vector<Mod*> g_all; static volatile LONG g_pending = 0; static bool g_on = true;
static ChFrame g_f = {};

struct Val { int t = 0; lua_Integer i = 0; lua_Number n = 0; std::string s; ChMod by = 0; }; static std::map<std::string, Val> g_pub;   // lo que publican los mods en Lua; solo el hilo del juego
static Mod* Of(lua_State* L) { return *(Mod**)lua_getextraspace(L); }
static void* Alloc(void* ud, void* p, size_t os, size_t ns) {
    Mod* m = (Mod*)ud; size_t old = p ? os : 0; if (!ns) { if (p) { m->mem -= old; HeapFree(m->heap, 0, p); } return nullptr; }
    if (ns > old && m->mem - old + ns > MEM) return nullptr; void* q = p ? HeapReAlloc(m->heap, 0, p, ns) : HeapAlloc(m->heap, 0, ns); if (q) m->mem = m->mem - old + ns; return q;
}
static int Panic(lua_State*) { RaiseException(0xE0C41A1, EXCEPTION_NONCONTINUABLE, 0, nullptr); return 0; }
static void Hook(lua_State* L, lua_Debug*);
static void Spend(lua_State* L, int n) {   // tras el corte salta en cada instruccion: ni pcall dentro de pcall lo retiene
    Mod* m = Of(L); m->left -= n; if (!m->dead && (m->left <= 0 || fotograma::Now() > m->until)) m->dead = "it ran for too long without returning";
    if (m->dead) { lua_sethook(L, Hook, LUA_MASKCOUNT, 1); luaL_error(L, "%s", m->dead); }
}
static void Hook(lua_State* L, lua_Debug*) { Spend(L, lua_gethookcount(L)); }
static void Say(Mod* m, int lv, const char* text) {   // 20 lineas por segundo, con 100 de margen
    double t = fotograma::Now(); m->tokens = (std::min)(100.0, m->tokens + (t - m->tokenT) * 20); m->tokenT = t; if (m->tokens < 1) { m->hushed++; return; } m->tokens -= 1;
    if (m->hushed && t - m->hushT >= 5) { m->hushT = t; char s[80]; sprintf_s(s, "(%d lines not written: too many per second)", m->hushed); m->hushed = 0; ApiLogText(m->id, LV_WARN, s); } ApiLogText(m->id, lv, text);
}
static int Trace(lua_State* L) { const char* s = lua_tostring(L, 1); if (Of(L)->dead) { lua_settop(L, 1); return 1; } luaL_traceback(L, L, s ? s : luaL_tolstring(L, 1, nullptr), 1); return 1; }

static void Release(Mod* m) {
    std::map<ChHandle, Ref*> r; r.swap(m->refs); for (auto& x : r) { if (x.second->kind != K_EVENT) ApiCancel(m->id, x.first); delete x.second; } if (m->block) ApiCancel(m->id, m->block); m->block = 0; textos::CancelMod(m->id); if (!sonidos::Stop(m->id, 0, 0)) sonidos::CancelMod(m->id);
    for (auto it = g_pub.begin(); it != g_pub.end();) if (it->second.by == m->id) it = g_pub.erase(it); else ++it;
    m->L = nullptr; if (m->heap) HeapDestroy(m->heap); m->heap = nullptr; m->mem = 0;
}
static void Stop(Mod* m, const char* why) {
    Release(m); m->state = -1; Log(LV_ERROR, "Mods\\%s: its Lua is stopped: %s.%s", m->folder.c_str(), why, g_dev ? " Save the file to try again." : ""); ApiNotify(m->id, "This mod stopped. The reason is in Chiral\\Chiral.log.", 6);
}
template <class P> struct Body { int ref; P* push; };
template <class P> static int CallBody(lua_State* L) { auto* b = (Body<P>*)lua_touserdata(L, 1); lua_settop(L, 0); if (b->ref != LUA_NOREF) lua_rawgeti(L, LUA_REGISTRYINDEX, b->ref); int n = (*b->push)(L); if (n >= 0) lua_call(L, n, 0); return 0; }
// Todo lo que entra en Lua pasa por aqui. push(L) pone los argumentos y dice cuantos; -1 = ya hizo el trabajo. false = fallo (y el mod puede haberse parado).
template <class P> static bool Run(Mod* m, const char* kind, int ref, ChHandle h, long long limit, P push) {
    lua_State* L = m->L; if (!L) return false; if (m->frame != g_f.number) { m->frame = g_f.number; m->frameLeft = FRAME; } if (limit <= CALL && limit > m->frameLeft) limit = m->frameLeft;
    m->left = limit; m->until = fotograma::Now() + (limit > CALL ? 10 : 3); Body<P> b = { ref, &push }; int r = 0;
    auto go = [&] { lua_settop(L, 0); lua_pushcfunction(L, Trace); lua_pushcfunction(L, CallBody<P>); lua_pushlightuserdata(L, &b); r = lua_pcall(L, 1, 0, 1); };
    if (!fotograma::Safe(m->id, kind, nullptr, go)) { Stop(m, "it crashed"); return false; }
    m->frameLeft -= limit - m->left; auto it = m->refs.find(h); if (r == LUA_OK) { if (it != m->refs.end()) it->second->errors = 0; lua_settop(L, 0); return true; }
    char t[1500]; strncpy_s(t, lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "unknown error", _TRUNCATE); if (r == LUA_ERRMEM) strcpy_s(t, "it used more than 64 MB"); lua_settop(L, 0); if (m->dead) { Stop(m, m->dead); return false; }
    char s[1700]; _snprintf_s(s, _TRUNCATE, "Error in a %s function: %s", kind, t); Say(m, LV_ERROR, s); if (m->block) { ApiCancel(m->id, m->block); m->block = 0; }   // puede ser justo la funcion que iba a soltar los mandos
    if (it != m->refs.end() && ++it->second->errors >= 5) Stop(m, "the same function failed 5 times in a row"); return false;
}

// ---- de nombres a numeros ------------------------------------------------------------------------------------------------
static const char* const kDevName[6] = { "none", "keyboard", "mouse", "dualsense", "dualshock4", "xbox" };
static const char* Dev(uint32_t d) { return kDevName[d < 6 ? d : 0]; }
static uint32_t Pad(const char* n) { for (auto& k : atajos::kPad) if (!_stricmp(k.n, n)) return k.c; return 0; }
static uint32_t Pads(lua_State* L, int i) { const char* s = luaL_checkstring(L, i); uint32_t r = 0; char w[24]; while (*s) { size_t n = strcspn(s, "+"); if (n >= sizeof(w)) return luaL_error(L, "there is no such button"); memcpy(w, s, n); w[n] = 0; uint32_t b = Pad(w); if (!b) return luaL_error(L, "there is no button called '%s'", w); r |= b; s += n + (s[n] == '+'); } return r; }
static const char* PadName(uint32_t b) { for (auto& k : atajos::kPad) if (k.c == b) return k.n; return "?"; }
static uint32_t KeyCode(lua_State* L, int i) { if (lua_isinteger(L, i)) return (uint32_t)lua_tointeger(L, i); const char* n = luaL_checkstring(L, i); for (auto& k : atajos::kKey) if (!_stricmp(k.n, n)) return k.c; return luaL_error(L, "there is no key called '%s'", n); }
static std::string KeyName(uint32_t c) { for (auto& k : atajos::kKey) if (k.c == c) return k.n; char t[16]; sprintf_s(t, "0x%02X", c); return t; }
static uint64_t FlagOf(lua_State* L, const char* n) { for (int i = 0; i < (int)_countof(mundo::kFlagName); i++) if (!_stricmp(mundo::kFlagName[i], n)) return 1ull << i; luaL_error(L, "there is no state called '%s'", n); return 0; }
static uint64_t When(lua_State* L, int i, uint64_t def) {
    if (lua_isnoneornil(L, i)) return def; if (lua_type(L, i) == LUA_TSTRING) { const char* s = lua_tostring(L, i); return _stricmp(s, "always") ? FlagOf(L, s) : CHIRAL_WHEN_ALWAYS; }
    luaL_checktype(L, i, LUA_TTABLE); uint64_t f = 0; for (int k = 1; k <= 64; k++) { if (lua_rawgeti(L, i, k) == LUA_TNIL) { lua_pop(L, 1); break; } f |= FlagOf(L, luaL_checkstring(L, -1)); lua_pop(L, 1); } return f ? f : luaL_error(L, "the list of states is empty");
}

// ---- lo registrado ---------------------------------------------------------------------------------------------------------
static Ref* NewRef(lua_State* L, int fn, int kind) { luaL_checktype(L, fn, LUA_TFUNCTION); if (Of(L)->refs.size() >= 5000) luaL_error(L, "too many functions registered at once"); lua_pushvalue(L, fn); int r = luaL_ref(L, LUA_REGISTRYINDEX); return new Ref{ Of(L), r, 0, kind, 0, "" }; }
static int Keep(lua_State* L, Ref* r, ChHandle h) { if (!h) { luaL_unref(L, LUA_REGISTRYINDEX, r->ref); delete r; lua_pushnil(L); return 1; } r->h = h; r->m->refs[h] = r; lua_pushinteger(L, (lua_Integer)h); return 1; }
static void Drop(Mod* m, ChHandle h) { auto it = m->refs.find(h); if (it == m->refs.end()) return; Ref* r = it->second; m->refs.erase(it); luaL_unref(m->L, LUA_REGISTRYINDEX, r->ref); delete r; }
static void TFrame(const ChFrame* f, void* u) { Ref* r = (Ref*)u; double d = f->delta, t = f->time; lua_Integer n = (lua_Integer)f->number; Run(r->m, "on_frame", r->ref, r->h, CALL, [=](lua_State* L) { lua_pushnumber(L, d); lua_pushnumber(L, t); lua_pushinteger(L, n); return 3; }); }
static void TInput(const ChInputEvent* e, void* u) {
    Ref* r = (Ref*)u; ChInputEvent v = *e; Run(r->m, "on_input", r->ref, r->h, CALL, [&](lua_State* L) {
        if (v.kind == CHIRAL_IN_WHEEL) { lua_pushliteral(L, "wheel"); lua_pushinteger(L, (int32_t)v.code); } else if (v.kind == CHIRAL_IN_BUTTON) { lua_pushliteral(L, "button"); lua_pushstring(L, PadName(v.code)); } else { lua_pushliteral(L, "key"); char t[24]; strcpy_s(t, KeyName(v.code).c_str()); lua_pushstring(L, t); } lua_pushboolean(L, v.down); lua_pushstring(L, Dev(v.device)); lua_pushnumber(L, v.time); return 5; });
}
static void TBind(const ChBindEvent* e, void* u) { Ref* r = (Ref*)u; uint32_t d = e->device; double t = e->time; Run(r->m, "bind", r->ref, r->h, CALL, [=](lua_State* L) { lua_pushstring(L, Dev(d)); lua_pushnumber(L, t); return 2; }); }
static void TTimer(void* u) { Ref* r = (Ref*)u; Run(r->m, "timer", r->ref, r->h, CALL, [](lua_State*) { return 0; }); }
static void TOnce(void* u) { Ref* r = (Ref*)u; Mod* m = r->m; ChHandle h = r->h; lua_State* L = m->L; Run(m, "timer or run", r->ref, h, CALL, [](lua_State*) { return 0; }); if (m->L == L && L) Drop(m, h); }
template <class P> static void Event(const char* ev, P push, ChMod only = 0) {   // a todos los mods; los que se paren por el camino, fuera
    std::vector<Mod*> all; AcquireSRWLockShared(&g_lock); all = g_all; ReleaseSRWLockShared(&g_lock);
    for (Mod* m : all) { if (only && m->id != only) continue; std::vector<ChHandle> hs; for (auto& x : m->refs) if (x.second->kind == K_EVENT && x.second->ev == ev) hs.push_back(x.first); for (ChHandle h : hs) { auto it = m->refs.find(h); if (it != m->refs.end()) Run(m, ev, it->second->ref, h, CALL, push); } }
}

// ---- la tabla chiral ---------------------------------------------------------------------------------------------------------
#define F(name) static int name(lua_State* L)
F(l_game_version) { lua_pushstring(L, GameVer()); return 1; }
F(l_feature) { int f = ApiFeature(luaL_checkstring(L, 1)); if (f < 0) lua_pushnil(L); else lua_pushboolean(L, f == 1); return 1; }
F(l_requires) { lua_pushboolean(L, ApiRequire(Of(L)->id, luaL_checkstring(L, 1), luaL_checkstring(L, 2))); return 1; }
F(l_mod_version) { lua_pushstring(L, ApiModVersion(luaL_checkstring(L, 1))); return 1; }
static int Print(lua_State* L, int lv) {
    int n = lua_gettop(L); luaL_Buffer b; luaL_buffinit(L, &b); for (int i = 1; i <= n; i++) { if (i > 1) luaL_addchar(&b, ' '); luaL_tolstring(L, i, nullptr); luaL_addvalue(&b); } luaL_pushresult(&b);
    char t[1500]; strncpy_s(t, lua_tostring(L, -1), _TRUNCATE); for (char* c = t; *c; c++) if (*c == '\r') *c = ' '; Say(Of(L), lv, t); return 0;
}
F(l_log) { return Print(L, LV_INFO); } F(l_log_warn) { return Print(L, LV_WARN); } F(l_log_error) { return Print(L, LV_ERROR); } F(l_log_debug) { return Print(L, LV_DEBUG); }
F(l_state) { uint64_t m = 0; int n = lua_gettop(L); luaL_checkstring(L, 1); for (int i = 1; i <= n; i++) m |= FlagOf(L, luaL_checkstring(L, i)); lua_pushboolean(L, (ApiFlags() & m) != 0); return 1; }
F(l_state_flags) { lua_pushinteger(L, (lua_Integer)ApiFlags()); return 1; }
F(l_state_raw) { uint64_t v; if (ApiRaw((int)luaL_checkinteger(L, 1), &v)) lua_pushinteger(L, (lua_Integer)v); else lua_pushnil(L); return 1; }
F(l_sam_exists) { lua_pushboolean(L, ApiSam() != 0); return 1; }
F(l_sam_position) { double p[3]; if (!ApiSamPos(p)) { lua_pushnil(L); return 1; } for (double x : p) lua_pushnumber(L, x); return 3; }
F(l_sam_action) { int a = ApiSamAction(); if (a < 0) lua_pushnil(L); else lua_pushinteger(L, a); return 1; }
F(l_time) { lua_pushnumber(L, g_f.time); return 1; } F(l_frame) { lua_pushinteger(L, (lua_Integer)g_f.number); return 1; }
F(l_button) { const char* n = luaL_checkstring(L, 1); uint32_t b = Pad(n); if (!b) return luaL_error(L, "there is no button called '%s'", n); ChInput s = { sizeof(s) }; ApiInput(&s); lua_pushboolean(L, (s.buttons & b) != 0); lua_pushboolean(L, (s.pressed & b) != 0); lua_pushboolean(L, (s.released & b) != 0); return 3; }
F(l_key) { int k = ApiKey(KeyCode(L, 1)); lua_pushboolean(L, k & CHIRAL_KEY_DOWN); lua_pushboolean(L, k & CHIRAL_KEY_PRESSED); lua_pushboolean(L, k & CHIRAL_KEY_RELEASED); return 3; }
F(l_axis) { static const char* const n[] = { "lx", "ly", "rx", "ry", "l2", "r2", nullptr }; int i = luaL_checkoption(L, 1, nullptr, n); ChInput s = { sizeof(s) }; ApiInput(&s); const float v[] = { s.lx, s.ly, s.rx, s.ry, s.l2, s.r2 }; lua_pushnumber(L, v[i]); return 1; }
F(l_device) { ChInput s = { sizeof(s) }; ApiInput(&s); lua_pushstring(L, Dev(s.device)); return 1; }
F(l_pads) { ChInput s = { sizeof(s) }; ApiInput(&s); lua_pushinteger(L, s.pads); return 1; }
F(l_game_focused) { lua_pushboolean(L, ApiFocused()); return 1; }
F(l_on_frame) { int p = (int)luaL_optinteger(L, 2, 0); Ref* r = NewRef(L, 1, K_FRAME); return Keep(L, r, ApiOnFrame(r->m->id, TFrame, r, p)); }
F(l_on_input) { static const char* const n[] = { "button", "key", "all", "wheel", nullptr }; int k = luaL_checkoption(L, 2, "all", n); Ref* r = NewRef(L, 1, K_INPUT); return Keep(L, r, ApiOnInput(r->m->id, TInput, r, k == 0 ? CHIRAL_IN_BUTTON : k == 1 ? CHIRAL_IN_KEY : k == 3 ? CHIRAL_IN_WHEEL : CHIRAL_IN_BUTTON | CHIRAL_IN_KEY)); }
F(l_bind) {
    const char* id = luaL_checkstring(L, 1); const char* t = luaL_checkstring(L, 2); uint64_t w = When(L, 4, CHIRAL_ST_PLAYING); ChBind b = { sizeof(b) }; bool ok;
    { atajos::Combo c; ok = strlen(t) < 200 && atajos::Parse(t, c) && !c.off; b.pad = c.pad; memcpy(b.keys, c.keys, sizeof(b.keys)); b.taps = c.taps; b.hold_ms = c.hold; b.flags = c.release ? CHIRAL_BIND_ON_RELEASE : 0; }
    if (ok && lua_isboolean(L, 5)) { if (lua_toboolean(L, 5)) { b.hide = b.pad; if (b.keys[0]) b.flags |= CHIRAL_BIND_HIDE_KEYS; } } else if (ok && !lua_isnoneornil(L, 5)) { b.hide = Pads(L, 5); if (b.hide & ~b.pad) return luaL_error(L, "only buttons of the shortcut can be hidden"); }
    if (!ok) return luaL_error(L, "'%s' is not a shortcut (like \"pad L1+R1, key LeftCtrl+K, x2\")", t); b.id = id; b.when = w; Ref* r = NewRef(L, 3, K_BIND); return Keep(L, r, ApiBind(r->m->id, &b, TBind, r));
}
static uint32_t Ms(lua_State* L, int i) { lua_Number n = luaL_checknumber(L, i); return n < 0 ? 0 : n > 86400000 ? 86400000 : (uint32_t)n; }
F(l_timer) { uint32_t d = Ms(L, 1), e = Ms(L, 2); Ref* r = NewRef(L, 3, e ? K_TIMER : K_ONCE); return Keep(L, r, ApiTimer(r->m->id, e ? TTimer : TOnce, r, d, e)); }
F(l_run) { Ref* r = NewRef(L, 1, K_ONCE); return Keep(L, r, ApiRun(r->m->id, TOnce, r)); }
F(l_cancel) { Mod* m = Of(L); ChHandle h = (ChHandle)luaL_optinteger(L, 1, 0); auto it = m->refs.find(h); bool ok = it != m->refs.end() && (it->second->kind == K_EVENT || ApiCancel(m->id, h)); if (ok) Drop(m, h); else if (it == m->refs.end()) ok = h && ApiCancel(m->id, h); lua_pushboolean(L, ok); return 1; }
F(l_notify) { lua_pushboolean(L, ApiNotify(Of(L)->id, luaL_checkstring(L, 1), (float)luaL_optnumber(L, 2, 3))); return 1; }
F(l_config_get) {
    const char* k = luaL_checkstring(L, 1); int t = lua_type(L, 2); if (t != LUA_TSTRING && t != LUA_TNUMBER && t != LUA_TBOOLEAN) return luaL_argerror(L, 2, "a text, a number or true/false expected");
    char d[64]; const char* def = d; if (t == LUA_TBOOLEAN) strcpy_s(d, lua_toboolean(L, 2) ? "on" : "off"); else if (t == LUA_TSTRING) def = lua_tostring(L, 2); else if (lua_isinteger(L, 2)) sprintf_s(d, "%lld", lua_tointeger(L, 2)); else strcpy_s(d, ajustes::NumText(lua_tonumber(L, 2)).c_str());
    char v[1100]; if (ApiConfigGet(Of(L)->id, k, def, v, sizeof(v)) < 0) return luaL_error(L, "'%s' is not a valid setting name, or its value is not", k); if (t == LUA_TSTRING) { lua_pushstring(L, v); return 1; }
    double x = 0; bool ok = ajustes::Number(v, x); if (!ok) lua_pushvalue(L, 2); else if (t == LUA_TBOOLEAN) lua_pushboolean(L, x != 0); else if (lua_isinteger(L, 2) && x == (double)(long long)x) lua_pushinteger(L, (lua_Integer)x); else lua_pushnumber(L, x); return 1;
}
F(l_config_set) {
    const char* k = luaL_checkstring(L, 1); int t = lua_type(L, 2); ChMod id = Of(L)->id; int r; if (t == LUA_TNIL || t == LUA_TNONE) r = ApiConfigSet(id, k, nullptr); else if (t == LUA_TBOOLEAN) r = ApiConfigSet(id, k, lua_toboolean(L, 2) ? "on" : "off"); else if (t == LUA_TNUMBER) r = ApiConfigSetNum(id, k, lua_tonumber(L, 2)); else r = ApiConfigSet(id, k, luaL_checkstring(L, 2)); lua_pushboolean(L, r); return 1;
}
static int Hold(lua_State* L, ChHide& h) { if (Of(L)->refs.size() >= 5000) return luaL_error(L, "too many things registered at once"); ChHandle id = ApiHide(Of(L)->id, &h); if (!id) { lua_pushnil(L); return 1; } Of(L)->refs[id] = new Ref{ Of(L), LUA_NOREF, id, K_HOLD, 0, "" }; lua_pushinteger(L, (lua_Integer)id); return 1; }
F(l_hide_button) {
    ChHide h = { sizeof(h) }; h.pad = Pads(L, 1); if (!lua_isnoneornil(L, 2)) { luaL_checktype(L, 2, LUA_TTABLE); lua_settop(L, 2); if (lua_getfield(L, 2, "with") != LUA_TNIL) h.with = Pads(L, 3); lua_settop(L, 2); lua_getfield(L, 2, "when"); h.when = When(L, 3, 0); lua_settop(L, 2); if (lua_getfield(L, 2, "wait_ms") != LUA_TNIL) { lua_Integer w = luaL_checkinteger(L, 3); if (w < 1 || w > 250) return luaL_error(L, "wait_ms goes from 1 to 250"); h.wait_ms = (uint32_t)w; } }
    if (h.pad & h.with) return luaL_error(L, "the same button cannot be hidden and in 'with'"); return Hold(L, h);
}
F(l_hide_key) { ChHide h = { sizeof(h) }; h.keys[0] = KeyCode(L, 1); h.when = When(L, 2, 0); return Hold(L, h); }
F(l_block_all) { Mod* m = Of(L); luaL_checktype(L, 1, LUA_TBOOLEAN); if (lua_toboolean(L, 1)) { if (!m->block || !ApiKeep(m->id, m->block)) m->block = ApiBlock(m->id, CHIRAL_BLOCK_PAD | CHIRAL_BLOCK_KEYS | CHIRAL_BLOCK_MOUSE, 0); } else if (m->block) { ApiCancel(m->id, m->block); m->block = 0; } lua_pushboolean(L, m->block != 0); return 1; }
F(l_blocked) { lua_pushboolean(L, Of(L)->block != 0); return 1; }
F(l_sam_teleport) { double p[3] = { luaL_checknumber(L, 1), luaL_checknumber(L, 2), luaL_checknumber(L, 3) }, y = luaL_optnumber(L, 4, 0); int r = ApiTeleport(Of(L)->id, p, lua_isnoneornil(L, 4) ? nullptr : &y, (lua_toboolean(L, 5) ? CHIRAL_TP_ANY_DISTANCE : 0) | (lua_toboolean(L, 6) ? CHIRAL_TP_GROUND : 0)); lua_pushboolean(L, r == CHIRAL_TP_OK); if (r == CHIRAL_TP_OK) return 1; lua_pushstring(L, sam::kTp[-r]); return 2; }
static std::vector<std::string> g_events = { "unload", "state", "sam_spawn", "sam_teleported", "online", "structure", "entity", "health", "save", "hit", "actor", "order", "attack" };
static const char* const kTeam[] = { "none", "enemy", "friend", "wildlife", "player", "other" };
static void Str(lua_State* L, const char* k, const char* v) { lua_pushstring(L, v); lua_setfield(L, -2, k); } static void Num(lua_State* L, const char* k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); } static void Int(lua_State* L, const char* k, lua_Integer v) { lua_pushinteger(L, v); lua_setfield(L, -2, k); } static void Bool(lua_State* L, const char* k, bool v) { lua_pushboolean(L, v); lua_setfield(L, -2, k); }
static void Place3(lua_State* L, const double* p) { Num(L, "x", p[0]); Num(L, "y", p[1]); Num(L, "z", p[2]); double s[3]; if (mundo::SamPos(s)) Num(L, "distance", sam::Far(s, p)); }
static void Uuid(lua_State* L, const uint8_t* u) { char t[33]; bool any = false; for (int i = 0; i < 16; i++) { sprintf_s(t + 2 * i, 3, "%02x", u[i]); any |= u[i] != 0; } if (any) Str(L, "uuid", t); }
static void PushEntity(lua_State* L, const ChEntity& e) {
    lua_createtable(L, 0, 17); Int(L, "id", (lua_Integer)e.id); Str(L, "kind", e.kind < entidades::KINDS ? entidades::kKind[e.kind] : "unknown"); Str(L, "team", kTeam[e.team < 6 ? e.team : 0]); Str(L, "faction", e.faction); Place3(L, e.pos); Num(L, "yaw", e.yaw); Bool(L, "dead", e.flags & CHIRAL_ENT_DEAD); Bool(L, "down", e.flags & CHIRAL_ENT_DOWN); Bool(L, "asleep", e.flags & CHIRAL_ENT_ASLEEP);
    if (e.flags & CHIRAL_ENT_HEALTH) { Num(L, "health", e.health); Num(L, "health_max", e.health_max); } Uuid(L, e.uuid); Bool(L, "same_uuid", e.flags & CHIRAL_ENT_SAME_UUID);
}
template <class T, class P> static int PushList(lua_State* L, const T* v, int n, int max, P push) { if (n < 0) { lua_pushnil(L); return 1; } int k = n < max ? n : max; lua_createtable(L, k, 0); for (int i = 0; i < k; i++) { push(L, v[i]); lua_rawseti(L, -2, i + 1); } lua_pushinteger(L, n); return 2; }
F(l_entities) {   // entities(radio, tipos): tipos = un nombre, una lista de nombres o nada
    double r = luaL_checknumber(L, 1), p[3]; luaL_argcheck(L, r >= 0, 1, "must be 0 or more"); uint64_t lo = 0, hi = 0; auto add = [&](const char* n) { bool k = false; for (int i = 0; i < entidades::KINDS; i++) if (!strcmp(entidades::kKind[i], n) && strcmp(n, "unknown")) { lo |= CHIRAL_KIND_LOW(i); hi |= CHIRAL_KIND_HIGH(i); k = true; } if (!k) luaL_error(L, "there is no kind called '%s'", n); };
    if (lua_type(L, 2) == LUA_TSTRING) add(lua_tostring(L, 2)); else if (!lua_isnoneornil(L, 2)) { luaL_checktype(L, 2, LUA_TTABLE); for (int k = 1; k <= 70; k++) { if (lua_rawgeti(L, 2, k) == LUA_TNIL) { lua_pop(L, 1); break; } add(luaL_checkstring(L, -1)); lua_pop(L, 1); } if (!lo && !hi) return luaL_argerror(L, 2, "the list is empty"); }
    Spend(L, 2000); static ChEntity e[256]; return PushList(L, e, mundo::SamPos(p) ? ApiEntities(Of(L)->id, p, r, lo, hi, e, 256) : -1, 256, PushEntity);
}
F(l_entity) { ChEntity e; if (ApiEntity(Of(L)->id, (uint64_t)luaL_checkinteger(L, 1), &e) == 1) PushEntity(L, e); else lua_pushnil(L); return 1; }
static int ActorSaid(lua_State* L, int r) { lua_pushboolean(L, r == CHIRAL_ACTOR_OK); if (r == CHIRAL_ACTOR_OK) return 1; lua_pushstring(L, actor::kErr[-r]); return 2; }
static const char* const kReaction[] = { "none", "flinch", "small", nullptr, nullptr, "shockwave", "stagger", "stagger_long", "down", "blown", "blown_far", "by_impact", "blown_on_foot" };
static void Point3(lua_State* L, const char* x, const char* y, const char* z, const double* p) { Num(L, x, p[0]); Num(L, y, p[1]); Num(L, z, p[2]); }
static void AttackMore(lua_State* L, const ChAttack& a) { if (a.type) Int(L, "type", a.type); if (a.reaction >= 0) { const char* r = a.reaction < (int)_countof(kReaction) ? kReaction[a.reaction] : nullptr; Str(L, "reaction", r ? r : "other"); } if (a.part >= 0) Int(L, "part", a.part); if (a.flags & CHIRAL_ATTACK_POINT) Point3(L, "point_x", "point_y", "point_z", a.point); if (a.flags & CHIRAL_ATTACK_DIR) { double d[3] = { a.dir[0], a.dir[1], a.dir[2] }; Point3(L, "dir_x", "dir_y", "dir_z", d); } }
static void PushAttack(lua_State* L, const ChAttack& a) {
    static const char* const k[] = { "unknown", "shot", "blast", "blow" }; lua_createtable(L, 0, 20); Str(L, "kind", k[a.kind & 3]); if (a.attacker) { Int(L, "attacker", (lua_Integer)a.attacker); Str(L, "attacker_kind", entidades::kKind[a.attacker_kind < entidades::KINDS ? a.attacker_kind : 4]); } if (a.weapon) Int(L, "weapon", (lua_Integer)a.weapon); Bool(L, "by_sam", a.flags & CHIRAL_ATTACK_BY_SAM);
    Place3(L, a.pos); if (a.kind == CHIRAL_ATTACK_SHOT) Num(L, "speed", a.speed); else { Num(L, "radius", a.radius); Point3(L, "end_x", "end_y", "end_z", a.end); } AttackMore(L, a);
}
static int PushBones(lua_State* L, int n, const ChBone* b) { if (n <= 0) { lua_pushnil(L); return 1; } lua_createtable(L, n, 0); for (int i = 0; i < n; i++) { lua_createtable(L, 0, 5); Str(L, "name", b[i].name); if (b[i].parent >= 0) Int(L, "parent", b[i].parent + 1); Place3(L, b[i].pos); lua_rawseti(L, -2, i + 1); } return 1; }
static ChBone g_bones[cuerpo::MAXB];
F(l_bones) { Spend(L, 2000); return PushBones(L, ApiBones(Of(L)->id, (uint64_t)luaL_checkinteger(L, 1), g_bones, cuerpo::MAXB), g_bones); }
F(l_actor_bones) { Spend(L, 2000); return PushBones(L, ApiActorBones(Of(L)->id, (ChHandle)luaL_checkinteger(L, 1), g_bones, cuerpo::MAXB), g_bones); }
F(l_bone) {   // bone(id, nombre) -> x, y, z
    Spend(L, 1000); uint64_t id = (uint64_t)luaL_checkinteger(L, 1); const char* w = luaL_checkstring(L, 2); int n = ApiBones(Of(L)->id, id, g_bones, cuerpo::MAXB); for (int i = 0; i < n; i++) if (!strcmp(g_bones[i].name, w)) { for (double x : g_bones[i].pos) lua_pushnumber(L, x); return 3; } lua_pushnil(L); return 1;
}
F(l_enemy_mark) { int r = ApiMark(Of(L)->id, (uint64_t)luaL_checkinteger(L, 1)); if (r < 0) lua_pushnil(L); else lua_pushboolean(L, r); return 1; }
F(l_actor) { ChActor a = { sizeof(a) }; a.model = luaL_checkstring(L, 1); for (int i = 0; i < 3; i++) a.pos[i] = luaL_checknumber(L, i + 2); a.yaw = luaL_optnumber(L, 5, 0); a.flags = (lua_toboolean(L, 6) ? CHIRAL_ACTOR_ALLOW_UNTESTED : 0) | (lua_toboolean(L, 7) ? CHIRAL_ACTOR_FEELS_ATTACKS : 0);
    if (Of(L)->refs.size() >= 5000) return luaL_error(L, "too many things registered at once"); int e = 0; ChHandle h = ApiActor(Of(L)->id, &a, &e); if (!h) { lua_pushnil(L); lua_pushstring(L, actor::kErr[-e]); return 2; }
    Of(L)->refs[h] = new Ref{ Of(L), LUA_NOREF, h, K_HOLD, 0, "" }; lua_pushinteger(L, (lua_Integer)h); return 1; }
F(l_actor_state) { ChActorState s = { sizeof(s) }; if (!actor::State(Of(L)->id, (ChHandle)luaL_checkinteger(L, 1), &s)) { lua_pushnil(L); return 1; } static const char* const k[] = { "", "loading", "placing", "ready", "removed" }; lua_newtable(L);
    lua_pushstring(L, k[s.state]); lua_setfield(L, -2, "state"); if (s.reason) { lua_pushstring(L, actor::kErr[-s.reason]); lua_setfield(L, -2, "reason"); } const char* n[] = { "x", "y", "z" }; for (int i = 0; i < 3; i++) { lua_pushnumber(L, s.pos[i]); lua_setfield(L, -2, n[i]); }
    lua_pushnumber(L, s.yaw); lua_setfield(L, -2, "yaw"); lua_pushinteger(L, s.animation); lua_setfield(L, -2, "animation"); lua_pushinteger(L, s.animations); lua_setfield(L, -2, "animations"); { static const char* const w[] = { "still", "walking", "arrived", "blocked" }; Str(L, "walk", w[s.walk >= 0 && s.walk < 4 ? s.walk : 0]); Num(L, "speed", s.speed); } lua_pushboolean(L, s.visible); lua_setfield(L, -2, "visible"); return 1; }
F(l_actor_place) { double p[3]; for (int i = 0; i < 3; i++) p[i] = luaL_checknumber(L, i + 2); double y = luaL_optnumber(L, 5, 0); return ActorSaid(L, actor::Place(Of(L)->id, (ChHandle)luaL_checkinteger(L, 1), p, lua_isnoneornil(L, 5) ? nullptr : &y)); }
F(l_actor_play) { return ActorSaid(L, actor::Play(Of(L)->id, (ChHandle)luaL_checkinteger(L, 1), (int)luaL_checkinteger(L, 2), lua_toboolean(L, 3))); }
F(l_actor_show) { return ActorSaid(L, actor::Show(Of(L)->id, (ChHandle)luaL_checkinteger(L, 1), lua_toboolean(L, 2))); }
F(l_actor_walk_to) { double p[3]; for (int i = 0; i < 3; i++) p[i] = luaL_checknumber(L, i + 2); double y = luaL_optnumber(L, 5, 0); return ActorSaid(L, actor::WalkTo(Of(L)->id, (ChHandle)luaL_checkinteger(L, 1), p, lua_isnoneornil(L, 5) ? nullptr : &y, (float)luaL_optnumber(L, 6, 0), (lua_toboolean(L, 7) ? CHIRAL_WALK_NO_SNAP : 0) | (lua_toboolean(L, 8) ? CHIRAL_WALK_THROUGH : 0))); }
static void Vec(lua_State* L, const char* k, const float* v) { lua_createtable(L, 0, 3); Num(L, "x", v[0]); Num(L, "y", v[1]); Num(L, "z", v[2]); lua_setfield(L, -2, k); }
F(l_camera) { ChCamera c = { sizeof(c) }; if (!ApiCamera(&c)) { lua_pushnil(L); return 1; } lua_createtable(L, 0, 9); Num(L, "x", c.pos[0]); Num(L, "y", c.pos[1]); Num(L, "z", c.pos[2]); Vec(L, "forward", c.forward); Vec(L, "right", c.right); Vec(L, "up", c.up); Num(L, "fov_x", c.fov_x); Num(L, "fov_y", c.fov_y); Num(L, "aspect", c.aspect); return 1; }
F(l_world_to_screen) { double p[3] = { luaL_checknumber(L, 1), luaL_checknumber(L, 2), luaL_checknumber(L, 3) }; float xy[2] = {}; if (ApiScreen(p, xy) != 1) { lua_pushnil(L); return 1; } lua_pushnumber(L, xy[0]); lua_pushnumber(L, xy[1]); return 2; }
F(l_ray) {   // nil = no se puede ahora; false = libre; una tabla = choca
    double a[3], b[3]; for (int i = 0; i < 3; i++) { a[i] = luaL_checknumber(L, i + 1); b[i] = luaL_checknumber(L, i + 4); } ChRayHit h = { sizeof(h) }; int r = ApiRay(Of(L)->id, a, b, 0, &h); if (r != 1) { if (r < 0) lua_pushnil(L); else lua_pushboolean(L, 0); return 1; }
    lua_createtable(L, 0, 6); Num(L, "x", h.pos[0]); Num(L, "y", h.pos[1]); Num(L, "z", h.pos[2]); Num(L, "distance", h.distance); Vec(L, "normal", h.normal); if (h.entity) Int(L, "entity", (lua_Integer)h.entity); return 1;
}
F(l_ground) { double p[3] = { luaL_checknumber(L, 1), luaL_checknumber(L, 2), luaL_checknumber(L, 3) }, z = 0; int r = ApiGround(Of(L)->id, p, luaL_optnumber(L, 4, 2), luaL_optnumber(L, 5, 50), &z); if (r == 1) lua_pushnumber(L, z); else if (r < 0) lua_pushnil(L); else lua_pushboolean(L, 0); return 1; }
F(l_sam_info) { ChSam s = { sizeof(s) }; if (!ApiSamInfo(Of(L)->id, &s)) { lua_pushnil(L); return 1; } lua_createtable(L, 0, 4); if (s.flags & CHIRAL_SAM_WEIGHT) { Num(L, "weight", s.weight); Num(L, "max_weight", s.max_weight); } if (s.flags & CHIRAL_SAM_BATTERY) { Num(L, "battery", s.battery); Num(L, "max_battery", s.max_battery); } return 1; }
static float Fld(lua_State* L, const char* k) { lua_getfield(L, 3, k); float v = (float)luaL_optnumber(L, -1, 0); lua_pop(L, 1); return v; }
F(l_text) {   // text(id, texto, { x =, y = } | { corner = } | { world = {x, y, z} } | { actor = n }, y color, scale, height, max_distance, seconds, when). text(id) lo quita; text(), todos
    if (lua_isnoneornil(L, 2)) { lua_pushboolean(L, ApiText(Of(L)->id, (uint32_t)luaL_optinteger(L, 1, 0), nullptr, nullptr)); return 1; } lua_Integer id = luaL_checkinteger(L, 1); luaL_argcheck(L, id >= 1 && id <= textos::MAXID, 1, "from 1 to 16"); const char* s = luaL_checkstring(L, 2); lua_settop(L, 3);
    if (lua_isnil(L, 3)) { lua_pushboolean(L, ApiText(Of(L)->id, (uint32_t)id, s, nullptr)); return 1; } luaL_checktype(L, 3, LUA_TTABLE); ChText t = { sizeof(t) }; static const char* const cor[] = { "top_left", "top_right", "bottom_left", "bottom_right", nullptr };
    t.x = Fld(L, "x"); t.y = Fld(L, "y"); if (lua_getfield(L, 3, "x") != LUA_TNIL || lua_getfield(L, 3, "y") != LUA_TNIL) t.anchor = CHIRAL_TEXT_SCREEN; lua_settop(L, 3); if (lua_getfield(L, 3, "corner") != LUA_TNIL) { t.anchor = CHIRAL_TEXT_CORNER; t.corner = (uint32_t)luaL_checkoption(L, -1, nullptr, cor); } lua_settop(L, 3);
    if (lua_getfield(L, 3, "world") != LUA_TNIL) { luaL_checktype(L, 4, LUA_TTABLE); t.anchor = CHIRAL_TEXT_WORLD; static const char* const n[] = { "x", "y", "z" }; for (int i = 0; i < 3; i++) { if (lua_getfield(L, 4, n[i]) == LUA_TNIL) { lua_pop(L, 1); lua_rawgeti(L, 4, i + 1); } if (!lua_isnumber(L, -1)) return luaL_error(L, "world needs x, y and z"); t.pos[i] = lua_tonumber(L, -1); lua_pop(L, 1); } } lua_settop(L, 3);
    if (lua_getfield(L, 3, "actor") != LUA_TNIL) { t.anchor = CHIRAL_TEXT_ACTOR; t.actor = (ChHandle)luaL_checkinteger(L, 4); } lua_settop(L, 3); lua_getfield(L, 3, "color"); t.color = (uint32_t)luaL_optinteger(L, 4, 0); lua_settop(L, 3); lua_getfield(L, 3, "when"); t.when = When(L, 4, 0); lua_settop(L, 3);
    t.scale = Fld(L, "scale"); t.height = Fld(L, "height"); t.max_distance = Fld(L, "max_distance"); t.seconds = Fld(L, "seconds"); lua_pushboolean(L, ApiText(Of(L)->id, (uint32_t)id, s, &t)); return 1;
}
// Lo que se guarda desde Lua: "\1L" y el valor. Lo guardado por C++ se lee como texto.
static void Pack(lua_State* L, int i, std::string& o, int deep) {
    if (o.size() > datos::MAXVALUE) luaL_error(L, "it is too big: up to 64 KB for each key"); Spend(L, 5); i = lua_absindex(L, i); switch (lua_type(L, i)) {
    case LUA_TBOOLEAN: o += lua_toboolean(L, i) ? 'T' : 'F'; return; case LUA_TNUMBER: if (lua_isinteger(L, i)) { lua_Integer v = lua_tointeger(L, i); o += 'i'; o.append((const char*)&v, 8); } else { double v = lua_tonumber(L, i); o += 'd'; o.append((const char*)&v, 8); } return;
    case LUA_TSTRING: { size_t n; const char* s = lua_tolstring(L, i, &n); if (n > datos::MAXVALUE) luaL_error(L, "it is too big: up to 64 KB for each key"); uint32_t z = (uint32_t)n; o += 's'; o.append((const char*)&z, 4); o.append(s, n); return; }
    case LUA_TTABLE: if (deep >= 16) luaL_error(L, "there are too many tables one inside another (or one contains itself)"); luaL_checkstack(L, 4, "data"); o += '{'; lua_pushnil(L); while (lua_next(L, i)) { Pack(L, -2, o, deep + 1); Pack(L, -1, o, deep + 1); lua_pop(L, 1); } o += '}'; return;
    default: luaL_error(L, "only numbers, texts, true/false and tables of them can be kept"); }
}
static bool Unpack(lua_State* L, const std::string& s, size_t& at, int deep) {
    if (at >= s.size() || deep > 17) return false; Spend(L, 5); luaL_checkstack(L, 4, "data"); char c = s[at++]; if (c == 'T' || c == 'F') { lua_pushboolean(L, c == 'T'); return true; }
    if (c == 'i' || c == 'd') { if (s.size() - at < 8) return false; if (c == 'i') { lua_Integer v; memcpy(&v, &s[at], 8); lua_pushinteger(L, v); } else { double v; memcpy(&v, &s[at], 8); lua_pushnumber(L, v); } at += 8; return true; }
    if (c == 's') { uint32_t z; if (s.size() - at < 4) return false; memcpy(&z, &s[at], 4); at += 4; if (s.size() - at < z) return false; lua_pushlstring(L, s.data() + at, z); at += z; return true; }
    if (c != '{') return false; lua_newtable(L); while (at < s.size() && s[at] != '}') { if (!Unpack(L, s, at, deep + 1)) return false; if (lua_isnil(L, -1) || (lua_type(L, -1) == LUA_TNUMBER && lua_tonumber(L, -1) != lua_tonumber(L, -1)) || !Unpack(L, s, at, deep + 1)) return false; lua_rawset(L, -3); } if (at >= s.size()) return false; at++; return true;
}
F(l_data_get) { const char* k = luaL_checkstring(L, 1); luaL_argcheck(L, datos::Key(k), 1, "1 to 64 letters, digits, '.', '-' or '_'"); std::string s; int n = ApiDataGet(Of(L)->id, k, nullptr, 0); if (n < 0) { lua_settop(L, 2); return 1; } s.resize((size_t)n); if (n && ApiDataGet(Of(L)->id, k, &s[0], (uint32_t)n) != n) { lua_settop(L, 2); return 1; }
    size_t at = 2; int top = lua_gettop(L); if (s.size() > 2 && s[0] == 1 && s[1] == 'L' && Unpack(L, s, at, 0) && at == s.size()) return 1; lua_settop(L, top); lua_pushlstring(L, s.data(), s.size()); return 1; }
F(l_data_set) { const char* k = luaL_checkstring(L, 1); luaL_argcheck(L, datos::Key(k), 1, "1 to 64 letters, digits, '.', '-' or '_'"); if (lua_isnoneornil(L, 2)) { lua_pushboolean(L, ApiDataSet(Of(L)->id, k, nullptr, 0)); return 1; } std::string s = "\1L"; lua_settop(L, 2); Pack(L, 2, s, 0); if (s.size() > datos::MAXVALUE) return luaL_error(L, "it is too big: up to 64 KB for each key"); lua_pushboolean(L, ApiDataSet(Of(L)->id, k, s.data(), (uint32_t)s.size())); return 1; }
static int ApiModsListLua(lua_State* L);
F(l_mods) { return ApiModsListLua(L); }
F(l_enemy) {
    static const char* const n[] = { "calm", "caution", "wary", "evasion", "combat" }; ChEnemy e; if (ApiEnemy(Of(L)->id, (uint64_t)luaL_checkinteger(L, 1), &e) != 1) { lua_pushnil(L); return 1; } lua_createtable(L, 0, 6);
    if (e.alert >= 0 && e.alert < 5) Str(L, "alert", n[e.alert]); Bool(L, "at_sam", e.flags & CHIRAL_ENEMY_AIMS_AT_SAM); if (e.flags & CHIRAL_ENEMY_AIMS) { Num(L, "aim_x", e.aim[0]); Num(L, "aim_y", e.aim[1]); Num(L, "aim_z", e.aim[2]); } return 1;
}
F(l_sam_health) { ChEntity e; if (ApiEntity(Of(L)->id, 0, &e) != 1 || !(e.flags & CHIRAL_ENT_HEALTH)) { lua_pushnil(L); return 1; } lua_pushnumber(L, e.health); lua_pushnumber(L, e.health_max); return 2; }
F(l_world) {
    static const char* const n[] = { "clear", "cloudy", "rain", "storm" }; ChWorld w = { sizeof(w) }; if (ApiWorld(Of(L)->id, &w) != 1) { lua_pushnil(L); return 1; } lua_createtable(L, 0, 8);
    if (w.flags & CHIRAL_WORLD_WEATHER) { Str(L, "weather", n[w.weather & 3]); Num(L, "rain", w.rain); Bool(L, "aurora", w.flags & CHIRAL_WORLD_AURORA); Bool(L, "sandstorm", w.flags & CHIRAL_WORLD_SANDSTORM); } if (w.flags & CHIRAL_WORLD_TIME) { Num(L, "hour", w.hour); Int(L, "day", w.day); } static const char* const th[] = { "none", "bt_notice", "bt_danger", "catcher", "people", "other" }; if (w.flags & CHIRAL_WORLD_THREAT) Str(L, "threat", th[w.threat >= 0 && w.threat < 6 ? w.threat : 5]); if (w.flags & CHIRAL_WORLD_SPEED) Num(L, "speed", w.speed); return 1;
}
static const struct { const char* n; uint32_t v; } kOrder[] = { {"available", 10}, {"active", 20}, {"failed", 30}, {"done", 40}, {"hidden", 90}, {"delivery", 100} };
static void PushOrder(lua_State* L, const ChOrder& o) { lua_createtable(L, 0, 6); Int(L, "number", o.number); if (o.display) Int(L, "display", o.display); const char* t = nullptr; for (auto& x : kOrder) if (x.v == o.state) t = x.n; if (t) Str(L, "state", t); else Int(L, "state", o.state); Int(L, "type", o.type); Int(L, "category", o.category); Uuid(L, o.uuid); }
F(l_orders) {
    const char* s = luaL_optstring(L, 1, "active"); uint32_t st = 0; bool k = !strcmp(s, "all"); for (auto& o : kOrder) if (!strcmp(o.n, s)) { st = o.v; k = true; } luaL_argcheck(L, k, 1, "use \"active\", \"available\", \"delivery\", \"done\", \"failed\", \"hidden\" or \"all\""); Spend(L, 2000); static ChOrder v[1024];
    return PushList(L, v, ApiOrders(Of(L)->id, st, v, 1024), 1024, PushOrder);
}
F(l_cargo) {   // cargo() = lo que lleva Sam; cargo(radio) = lo de alrededor
    bool mine = lua_isnoneornil(L, 1); double r = mine ? 0 : luaL_checknumber(L, 1), p[3]; luaL_argcheck(L, r >= 0, 1, "must be 0 or more"); Spend(L, 2000); static ChCargo v[512];
    return PushList(L, v, mundo::SamPos(p) ? ApiCargo(Of(L)->id, mine ? nullptr : p, r, v, 512) : -1, 512, [](lua_State* L, const ChCargo& c) { lua_createtable(L, 0, 13); Int(L, "id", (lua_Integer)c.id); Place3(L, c.pos); Num(L, "weight", c.weight); if (c.container >= 0) Num(L, "container", c.container); if (c.contents >= 0) Num(L, "contents", c.contents); if (c.order) Int(L, "order", c.order); Int(L, "carrier", c.carrier); { static const struct { int v; const char* n; } w[] = { {0, "none"}, {1, "sam"}, {4, "carrier"}, {5, "motorbike"}, {6, "truck"}, {15, "ground"}, {19, "backpack"} }; const char* n = "other"; for (auto& x : w) if (x.v == c.carrier) n = x.n; Str(L, "where", n); } Bool(L, "with_sam", c.with_sam == 1); Bool(L, "towed", c.with_sam == 2); });
}
static void PushStructure(lua_State* L, const ChStructure& s) {
    lua_createtable(L, 0, 8); lua_pushinteger(L, s.id); lua_setfield(L, -2, "id"); lua_pushstring(L, s.kind < _countof(enlinea::kKind) ? enlinea::kKind[s.kind] : "unknown"); lua_setfield(L, -2, "kind"); lua_pushstring(L, s.origin < 3 ? enlinea::kOrigin[s.origin] : "unknown"); lua_setfield(L, -2, "origin");
    lua_pushinteger(L, s.level); lua_setfield(L, -2, "level"); lua_pushnumber(L, s.pos[0]); lua_setfield(L, -2, "x"); lua_pushnumber(L, s.pos[1]); lua_setfield(L, -2, "y"); lua_pushnumber(L, s.pos[2]); lua_setfield(L, -2, "z");
    double p[3]; if (mundo::SamPos(p)) { lua_pushnumber(L, sam::Far(p, s.pos)); lua_setfield(L, -2, "distance"); }
}
F(l_online) { int o = enlinea::Online(); if (o == CHIRAL_ONLINE_UNKNOWN) lua_pushnil(L); else lua_pushboolean(L, o == CHIRAL_ONLINE_ON); return 1; }
F(l_structures) {   // hasta 256, las mas cercanas a Sam
    double r = luaL_checknumber(L, 1), p[3]; const char* o = luaL_optstring(L, 2, nullptr); uint32_t mask = 0; if (o) { for (int i = 0; i < 3; i++) if (!strcmp(o, enlinea::kOrigin[i])) mask = 1u << i; if (!mask) return luaL_argerror(L, 2, "use \"world\", \"player\" or \"other_player\""); } luaL_argcheck(L, r >= 0, 1, "must be 0 or more");
    static ChStructure s[256]; int n = mundo::SamPos(p) ? enlinea::Near(p, r, mask, s, 256) : -1; if (n < 0) { lua_pushnil(L); return 1; } int k = n < 256 ? n : 256; lua_createtable(L, k, 0); for (int i = 0; i < k; i++) { PushStructure(L, s[i]); lua_rawseti(L, -2, i + 1); } lua_pushinteger(L, n); return 2;
}
F(l_send) {   // send(a quien o nil, tema, texto) o send(a quien o nil, tema, numero, numero...)
    const char* to = lua_isnoneornil(L, 1) ? nullptr : luaL_checkstring(L, 1); const char* t = luaL_checkstring(L, 2); luaL_argcheck(L, mensajes::Topic(t), 2, "up to 96 letters, without spaces"); int n = lua_gettop(L) - 2, r;
    if (n == 1 && lua_type(L, 3) == LUA_TSTRING) { size_t z; const char* s = lua_tolstring(L, 3, &z); luaL_argcheck(L, z <= mensajes::MAXDATA, 3, "the text is too long"); r = ApiSend(Of(L)->id, to, t, CHIRAL_MSG_TEXT, s, (uint32_t)z); }
    else { double v[64]; luaL_argcheck(L, n <= 64, 3, "up to 64 numbers"); for (int i = 0; i < n; i++) v[i] = lua_isboolean(L, i + 3) ? lua_toboolean(L, i + 3) : luaL_checknumber(L, i + 3); r = ApiSend(Of(L)->id, to, t, CHIRAL_MSG_NUMBERS, v, (uint32_t)n * 8); } lua_pushboolean(L, r); return 1;
}
F(l_on_message) { const char* t = lua_isnoneornil(L, 1) ? nullptr : luaL_checkstring(L, 1); luaL_argcheck(L, !t || mensajes::Topic(t), 1, "up to 96 letters, without spaces"); std::string ev = t ? std::string("m:") + t : "m"; Ref* r = NewRef(L, 2, K_EVENT); r->ev = ev; return Keep(L, r, NewHandle()); }
static bool Waits(ChMod to) {   // es de Lua y su main.lua aun no ha corrido, o se va a recargar: sus mensajes le esperan
    bool w = false; AcquireSRWLockShared(&g_lock); for (Mod* x : g_all) if (x->id == to && x->state == 0) w = true; for (auto& j : g_jobs) if (j.m && j.m->id == to) w = true; ReleaseSRWLockShared(&g_lock); return w;
}
static void Message(const ChMessage& m, ChMod to) {
    std::vector<Mod*> all; AcquireSRWLockShared(&g_lock); all = g_all; ReleaseSRWLockShared(&g_lock); std::string one = std::string("m:") + m.topic;
    for (Mod* x : all) {
        if (to ? x->id != to : x->id == m.from) continue; std::vector<ChHandle> hs; for (auto& r : x->refs) if (r.second->kind == K_EVENT && (r.second->ev == one || r.second->ev == "m")) hs.push_back(r.first);
        for (ChHandle h : hs) { auto it = x->refs.find(h); if (it != x->refs.end()) Run(x, "message", it->second->ref, h, CALL, [&](lua_State* L) {
            lua_pushstring(L, m.from_id); lua_pushstring(L, m.topic); if (m.type != CHIRAL_MSG_NUMBERS) { lua_pushlstring(L, (const char*)m.data, m.data_size); return 3; }
            int n = (int)(m.data_size / 8); if (n > 64) n = 64; luaL_checkstack(L, n + 4, "message"); for (int i = 0; i < n; i++) { double d; memcpy(&d, (const char*)m.data + 8 * i, 8); if (d == floor(d) && fabs(d) < 9e15) lua_pushinteger(L, (lua_Integer)d); else lua_pushnumber(L, d); } return 2 + n; }); }
    }
}
F(l_sound_play) { const char* n = luaL_checkstring(L, 1); double p[3]; bool at = !lua_isnoneornil(L, 2); if (at) for (int i = 0; i < 3; i++) p[i] = luaL_checknumber(L, i + 2); uint32_t id = ApiSound(Of(L)->id, n, at ? p : nullptr); if (id) lua_pushinteger(L, id); else lua_pushnil(L); return 1; }
F(l_sound_stop) { uint32_t id = (uint32_t)luaL_optinteger(L, 1, 0); lua_pushboolean(L, ApiSoundStop(Of(L)->id, id, lua_isnoneornil(L, 2) ? 0 : Ms(L, 2))); return 1; }
F(l_on) { const char* e = luaL_checkstring(L, 1); luaL_checktype(L, 2, LUA_TFUNCTION); bool k = false; for (auto& x : g_events) if (x == e) k = true; if (!k) { static std::set<std::string> told; std::string w = std::string(ModId(Of(L)->id)) + "/" + std::string(e).substr(0, 40); if (told.size() < 200 && told.insert(w).second) Log(LV_WARN, "Mod %s: chiral.on(\"%.40s\"): this version of Chiral has no event with that name.", ModId(Of(L)->id), e); lua_pushnil(L); return 1; } Ref* r = NewRef(L, 2, K_EVENT); r->ev = e; return Keep(L, r, NewHandle()); }
// ---- leer el juego (solo leer) y compartir valores -------------------------------------------------------------------------------
static bool CopyRaw(uintptr_t p, void* o, size_t n) { __try { memcpy(o, (const void*)p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
static size_t Room(uintptr_t p, size_t n) {   // cuantos bytes se pueden leer desde p, hasta n; nunca toca una pagina de guarda
    if (p < 0x10000 || p >= 0x7FFFFFFF0000ull) return 0; size_t got = 0; MEMORY_BASIC_INFORMATION q;
    while (got < n && VirtualQuery((LPCVOID)(p + got), &q, sizeof(q)) && q.State == MEM_COMMIT && q.Protect && !(q.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_EXECUTE))) got = (uintptr_t)q.BaseAddress + q.RegionSize - p;
    return got < n ? got : n;
}
static void PushAt(lua_State* L, uintptr_t a) { if (a) lua_pushinteger(L, (lua_Integer)a); else lua_pushnil(L); }
F(l_game_base) { PushAt(L, GameBase()); return 1; }
F(l_symbol) { PushAt(L, ApiSymbol(luaL_checkstring(L, 1))); return 1; }
F(l_sig_resolve) { const char* n = luaL_checkstring(L, 1); uintptr_t a = 0; if (!strchr(n, ':') && strlen(n) < 200) { char t[260]; sprintf_s(t, "%s:%s", ModId(Of(L)->id), n); a = SigResolve(t); } PushAt(L, a ? a : SigResolve(n)); return 1; }
F(l_sam_entity) { PushAt(L, ApiSam()); return 1; }
F(l_read) {   // nil si no se puede leer; "ptr" tambien da nil si es cero
    static const char* const k[] = { "u8", "i8", "u16", "i16", "u32", "i32", "i64", "ptr", "f32", "f64", nullptr }; static const uint8_t z[] = { 1, 1, 2, 2, 4, 4, 8, 8, 4, 8 };
    int t = luaL_checkoption(L, 2, nullptr, k); if (lua_isnil(L, 1)) { lua_pushnil(L); return 1; } uintptr_t p = (uintptr_t)luaL_checkinteger(L, 1); Spend(L, 50); uint8_t b[8] = {}; if (Room(p, z[t]) < z[t] || !CopyRaw(p, b, z[t])) { lua_pushnil(L); return 1; }
    float f; double d; int64_t i; memcpy(&f, b, 4); memcpy(&d, b, 8); memcpy(&i, b, 8);
    switch (t) { case 0: i = b[0]; break; case 1: i = (int8_t)b[0]; break; case 2: i = (uint16_t)i; break; case 3: i = (int16_t)i; break; case 4: i = (uint32_t)i; break; case 5: i = (int32_t)i; break; case 7: PushAt(L, (uintptr_t)i); return 1; case 8: lua_pushnumber(L, f); return 1; case 9: lua_pushnumber(L, d); return 1; }
    lua_pushinteger(L, i); return 1;
}
F(l_read_text) {   // hasta el primer cero
    lua_Integer n = luaL_optinteger(L, 2, 256); luaL_argcheck(L, n >= 1 && n <= 4096, 2, "from 1 to 4096"); if (lua_isnil(L, 1)) { lua_pushnil(L); return 1; } uintptr_t p = (uintptr_t)luaL_checkinteger(L, 1); Spend(L, 100);
    static char b[4096]; size_t r = Room(p, (size_t)n); if (!r || !CopyRaw(p, b, r)) lua_pushnil(L); else lua_pushlstring(L, b, strnlen(b, r)); return 1;
}
F(l_publish) {
    const char* n = luaL_checkstring(L, 1); luaL_argcheck(L, *n && strlen(n) <= 96 && !strchr(n, '/'), 1, "a name without '/', up to 96 letters"); int t = lua_type(L, 2); size_t z = 0; if (t == LUA_TSTRING) lua_tolstring(L, 2, &z);
    luaL_argcheck(L, t == LUA_TNIL || t == LUA_TBOOLEAN || t == LUA_TNUMBER || t == LUA_TSTRING, 2, "a number, a text, true/false or nil"); luaL_argcheck(L, z <= 1000, 2, "a text of up to 1000 letters"); ChMod me = Of(L)->id; bool full = false;
    {   std::string k = SharedKey(ModId(me), n); auto it = g_pub.find(k);
        if (t == LUA_TNIL) { if (it != g_pub.end()) g_pub.erase(it); }
        else { int c = 0; if (it == g_pub.end()) for (auto& x : g_pub) c += x.second.by == me; full = c >= 200; if (!full) { Val& v = g_pub[k]; v = Val(); v.by = me; v.t = t; if (t == LUA_TBOOLEAN) v.i = lua_toboolean(L, 2); else if (t == LUA_TSTRING) v.s.assign(lua_tostring(L, 2), z); else if (lua_isinteger(L, 2)) { v.t = -1; v.i = lua_tointeger(L, 2); } else v.n = lua_tonumber(L, 2); } }
    }
    if (full) return luaL_error(L, "a mod can publish up to 200 values"); return 0;
}
F(l_lookup) {   // lo de un mod en Lua, su valor; lo de uno en C++ (publish), la direccion
    const char* n = luaL_checkstring(L, 1); const char* s = strchr(n, '/'); luaL_argcheck(L, s && s - n <= 48 && strlen(s + 1) <= 96, 1, "\"<mod id>/<name>\" expected"); const Val* v = nullptr; { auto it = g_pub.find(SharedKey(std::string(n, s - n), s + 1)); if (it != g_pub.end()) v = &it->second; }
    if (!v) PushAt(L, (uintptr_t)ApiLookup(n)); else if (v->t == LUA_TBOOLEAN) lua_pushboolean(L, v->i != 0); else if (v->t == LUA_TSTRING) lua_pushlstring(L, v->s.data(), v->s.size()); else if (v->t == -1) lua_pushinteger(L, v->i); else lua_pushnumber(L, v->n); return 1;
}
static std::vector<luaL_Reg> g_fn = { {"game_base", l_game_base}, {"symbol", l_symbol}, {"sig_resolve", l_sig_resolve}, {"sam_entity", l_sam_entity}, {"read", l_read}, {"read_text", l_read_text}, {"publish", l_publish}, {"lookup", l_lookup},
    {"game_version", l_game_version}, {"feature", l_feature}, {"requires", l_requires}, {"mod_version", l_mod_version}, {"log", l_log}, {"log_warn", l_log_warn}, {"log_error", l_log_error}, {"log_debug", l_log_debug}, {"state", l_state}, {"state_flags", l_state_flags}, {"state_raw", l_state_raw},
    {"sam_exists", l_sam_exists}, {"sam_position", l_sam_position}, {"sam_action", l_sam_action}, {"time", l_time}, {"frame", l_frame}, {"button", l_button}, {"key", l_key}, {"axis", l_axis}, {"device", l_device}, {"pads", l_pads}, {"game_focused", l_game_focused}, {"on_frame", l_on_frame}, {"on_input", l_on_input}, {"bind", l_bind},
    {"timer", l_timer}, {"run", l_run}, {"cancel", l_cancel}, {"notify", l_notify}, {"config_get", l_config_get}, {"config_set", l_config_set}, {"on", l_on},
    {"hide_button", l_hide_button}, {"hide_key", l_hide_key}, {"block_all", l_block_all}, {"blocked", l_blocked}, {"sam_teleport", l_sam_teleport}, {"online", l_online}, {"structures", l_structures}, {"send", l_send}, {"on_message", l_on_message}, {"sound_play", l_sound_play}, {"sound_stop", l_sound_stop},
    {"entities", l_entities}, {"entity", l_entity}, {"enemy", l_enemy}, {"sam_health", l_sam_health}, {"world", l_world}, {"orders", l_orders}, {"cargo", l_cargo},
    {"actor", l_actor}, {"actor_state", l_actor_state}, {"actor_place", l_actor_place}, {"actor_play", l_actor_play}, {"actor_show", l_actor_show},
    {"actor_walk_to", l_actor_walk_to}, {"camera", l_camera}, {"world_to_screen", l_world_to_screen}, {"ray", l_ray}, {"ground", l_ground}, {"sam_info", l_sam_info}, {"text", l_text}, {"data_get", l_data_get}, {"data_set", l_data_set}, {"mods", l_mods},
    {"bones", l_bones}, {"bone", l_bone}, {"actor_bones", l_actor_bones}, {"enemy_mark", l_enemy_mark} };

// ---- lo que cambia de las bibliotecas de Lua ---------------------------------------------------------------------------------
F(s_load) {   // solo texto: el codigo ya compilado se salta las comprobaciones de Lua
    size_t n; const char* s = luaL_checklstring(L, 1, &n); const char* name = luaL_optstring(L, 2, "=(load)"); if (n > 1 << 20) return luaL_error(L, "the text is too long"); bool env = !lua_isnone(L, 4);
    if (luaL_loadbufferx(L, s, n, name, "t")) { lua_pushnil(L); lua_insert(L, -2); return 2; } if (env) { lua_pushvalue(L, 4); if (!lua_setupvalue(L, -2, 1)) lua_pop(L, 1); } return 1;
}
F(s_gc) { const char* o = luaL_optstring(L, 1, "count"); if (!strcmp(o, "count")) lua_pushnumber(L, Of(L)->mem / 1024.0); else lua_pushinteger(L, 0); return 1; }
F(s_rep) { size_t n, m; luaL_checklstring(L, 1, &n); lua_Integer k = luaL_checkinteger(L, 2); luaL_optlstring(L, 3, "", &m); if (k > 0 && n + m && (lua_Unsigned)k > (1u << 20) / (n + m)) return luaL_error(L, "the resulting text is too long"); lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); lua_call(L, lua_gettop(L) - 1, 1); return 1; }
F(s_setmeta) { if (lua_istable(L, 2) && (lua_pushliteral(L, "__gc"), lua_rawget(L, 2)) != LUA_TNIL) return luaL_error(L, "__gc is not available"); lua_settop(L, 2); lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); lua_call(L, 2, 1); return 1; }
F(s_long) {   // table.insert, remove, move y concat: su bucle va dentro de C, donde el limite no mira
    luaL_checktype(L, 1, LUA_TTABLE); int n = lua_gettop(L); int w = (int)lua_tointeger(L, lua_upvalueindex(2)); if ((w == 1 && n < 3) || (w == 2 && n < 2)) { lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); lua_call(L, n, LUA_MULTRET); return lua_gettop(L); }   // al final de la tabla no hay bucle
    lua_Integer k = luaL_len(L, 1); if (w == 3) { lua_Integer a = luaL_checkinteger(L, 2), b = luaL_checkinteger(L, 3); k = b >= a ? (a <= 0 && b > 10000000 + a ? 10000001 : b - a) : 0; } if (k > 10000000 || k < 0) return luaL_error(L, "the table is too long");
    Spend(L, (int)(k / 4)); lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); lua_call(L, n, LUA_MULTRET); return lua_gettop(L);
}
F(s_xhandler) { if (Of(L)->dead) return 1; lua_pushvalue(L, lua_upvalueindex(1)); lua_insert(L, 1); lua_call(L, lua_gettop(L) - 1, 1); return 1; }   // tras el corte, el del mod no corre: ahi dentro Lua no cuenta instrucciones
static int FinishX(lua_State* L, int st, lua_KContext) { if (st != LUA_OK && st != LUA_YIELD) { lua_pushboolean(L, 0); lua_pushvalue(L, -2); return 2; } return lua_gettop(L) - 1; }
F(s_xpcall) { int n = lua_gettop(L); luaL_checktype(L, 2, LUA_TFUNCTION); lua_pushvalue(L, 2); lua_pushcclosure(L, s_xhandler, 1); lua_replace(L, 2); lua_pushboolean(L, 1); lua_pushvalue(L, 1); lua_remove(L, 1); /* h, args, true, f */ lua_rotate(L, 2, 2); /* h, true, f, args */ int st = lua_pcallk(L, n - 2, LUA_MULTRET, 1, 0, FinishX); return FinishX(L, st, 0); }
F(s_require) {
    Mod* m = Of(L); const char* n = luaL_checkstring(L, 1); char k[200]; size_t i = 0; bool part = false; for (; n[i] && i < 180; i++) { char c = n[i]; if (c == '.') { if (!part) break; part = false; k[i] = '/'; } else if (isalnum((unsigned char)c) || c == '_' || c == '-') { part = true; k[i] = (char)tolower((unsigned char)c); } else break; }
    if (n[i] || !part) return luaL_error(L, "'%s' is not a valid module name (like \"lib.util\")", n); k[i] = 0; lua_settop(L, 1); lua_getfield(L, LUA_REGISTRYINDEX, "chiral.loaded"); if (lua_getfield(L, 2, k) != LUA_TNIL) { if (lua_touserdata(L, -1) == (void*)&g_all) return luaL_error(L, "'%s' is loading itself", n); return 1; } lua_pop(L, 1);
    char f[220]; sprintf_s(f, "%s.lua", k); const std::string* s = nullptr; { auto it = m->files->find(f); if (it == m->files->end()) { sprintf_s(f, "%s/init.lua", k); it = m->files->find(f); } if (it != m->files->end()) s = &it->second; } if (!s) return luaL_error(L, "there is no '%s' in the folder of this mod", n);
    const char* cn = lua_pushfstring(L, "@Mods/%s/%s", m->folder.c_str(), f); if (luaL_loadbufferx(L, s->data(), s->size(), cn, "t")) return lua_error(L); lua_pushlightuserdata(L, (void*)&g_all); lua_setfield(L, 2, k); lua_pushvalue(L, 1);
    int st = lua_pcall(L, 1, 1, 0); if (st) { lua_pushnil(L); lua_setfield(L, 2, k); return lua_error(L); } if (lua_isnil(L, -1)) { lua_pop(L, 1); lua_pushboolean(L, 1); } lua_pushvalue(L, -1); lua_setfield(L, 2, k); return 1;
}
#undef F
static void Wrap(lua_State* L, const char* lib, const char* fn, lua_CFunction w, int extra = 0) { lua_getglobal(L, lib); lua_getfield(L, -1, fn); lua_pushinteger(L, extra); lua_pushcclosure(L, w, 2); lua_setfield(L, -2, fn); lua_pop(L, 1); }
static int Build(lua_State* L) {
    static const luaL_Reg libs[] = { {"_G", luaopen_base}, {"table", luaopen_table}, {"string", luaopen_string}, {"math", luaopen_math}, {"utf8", luaopen_utf8}, {"coroutine", luaopen_coroutine} }; for (auto& l : libs) { luaL_requiref(L, l.name, l.func, 1); lua_pop(L, 1); }
    for (const char* n : { "dofile", "loadfile", "warn" }) { lua_pushnil(L); lua_setglobal(L, n); } lua_getglobal(L, "string"); lua_pushnil(L); lua_setfield(L, -2, "dump"); lua_pop(L, 1);
    lua_register(L, "load", s_load); lua_register(L, "collectgarbage", s_gc); lua_register(L, "print", l_log); lua_register(L, "xpcall", s_xpcall); lua_register(L, "require", s_require); Wrap(L, "string", "rep", s_rep); Wrap(L, "_G", "setmetatable", s_setmeta); Wrap(L, "table", "insert", s_long, 1); Wrap(L, "table", "remove", s_long, 2); Wrap(L, "table", "move", s_long, 3); Wrap(L, "table", "concat", s_long);
    lua_pushliteral(L, ""); lua_getmetatable(L, -1); lua_pushliteral(L, "locked"); lua_setfield(L, -2, "__metatable"); lua_pop(L, 2); lua_newtable(L); lua_setfield(L, LUA_REGISTRYINDEX, "chiral.loaded");
    Mod* m = Of(L); lua_newtable(L); for (auto& f : g_fn) { lua_pushcfunction(L, f.func); lua_setfield(L, -2, f.name); } lua_pushstring(L, g_chiralVer); lua_setfield(L, -2, "version");
    lua_newtable(L); lua_pushstring(L, ModId(m->id)); lua_setfield(L, -2, "id"); lua_pushstring(L, m->name.c_str()); lua_setfield(L, -2, "name"); lua_pushstring(L, m->version.c_str()); lua_setfield(L, -2, "version"); lua_setfield(L, -2, "mod");
    lua_newtable(L); for (int i = 0; i < (int)_countof(mundo::kFlagName); i++) { char u[40]; strcpy_s(u, mundo::kFlagName[i]); _strupr_s(u); lua_pushinteger(L, (lua_Integer)1 << i); lua_setfield(L, -2, u); } lua_setfield(L, -2, "ST");
    lua_newtable(L); static const struct { const char* n; int v; } raw[] = { {"STATES_LOW", CHIRAL_RAW_STATES_LOW}, {"STATES_HIGH", CHIRAL_RAW_STATES_HIGH}, {"SCREEN", CHIRAL_RAW_SCREEN} }; for (auto& r : raw) { lua_pushinteger(L, r.v); lua_setfield(L, -2, r.n); } lua_setfield(L, -2, "RAW");
    lua_setglobal(L, "chiral"); return 0;
}
static bool Open(Mod* m) {   // estado nuevo, con su monton y las bibliotecas
    m->dead = nullptr; m->mem = 0; m->heap = HeapCreate(HEAP_NO_SERIALIZE, 0, 0); if (!m->heap) return false; m->L = lua_newstate(Alloc, m); if (!m->L) { Release(m); return false; } *(Mod**)lua_getextraspace(m->L) = m; lua_atpanic(m->L, Panic); lua_sethook(m->L, Hook, LUA_MASKCOUNT, 1000);
    return Run(m, "start", LUA_NOREF, 0, MAIN, [](lua_State* L) { Build(L); return -1; }) && m->L;
}
static bool Main(Mod* m) {
    std::string cn = "@Mods/" + m->folder + "/main.lua"; const std::string& s = (*m->files)["main.lua"]; const char* n = cn.c_str();
    return Run(m, "main.lua", LUA_NOREF, 0, MAIN, [&](lua_State* L) { if (luaL_loadbufferx(L, s.data(), s.size(), n, "t")) lua_error(L); return 0; });
}
static bool SelfTest() {   // antes de cargar ninguno: que los errores y el limite funcionan en este equipo
    Mod* m = new Mod; m->folder = "self-test"; if (!Open(m)) { if (m->L) Release(m); delete m; return false; } bool e = false; static const char t[] = "local ok, err = pcall(error, 'x') assert(not ok and err == 'x') assert(not io and not os and not debug and not package) local n = 0 for i = 1, 10 do n = n + i end assert(n == 55)";
    bool a = Run(m, "test", LUA_NOREF, 0, CALL, [&](lua_State* L) { if (luaL_loadbufferx(L, t, sizeof(t) - 1, "=test", "t")) lua_error(L); return 0; }); if (m->L) { lua_State* L = m->L; auto go = [&] { lua_settop(L, 0); m->left = 20000; m->until = fotograma::Now() + 3; e = luaL_loadbufferx(L, "while true do end", 17, "=test", "t") == LUA_OK && lua_pcall(L, 0, 0, 0) != LUA_OK && m->dead; }; if (!fotograma::Safe(0, "test", nullptr, go)) e = false; Release(m); }
    delete m; return a && e;
}
// Al empezar cada fotograma: un mod en espera, en su orden. Aqui se crea su estado y corre su main.lua.
static void SamEvent(const ChEvent& e) {
    if (e.kind == CHIRAL_EV_ACTOR) { static const char* const n[] = { "ready", "arrived", "blocked", "removed", "struck" }; Event("actor", [&](lua_State* L) { lua_pushinteger(L, (lua_Integer)e.actor); lua_pushstring(L, n[e.what >= CHIRAL_READY && e.what <= CHIRAL_STRUCK ? e.what - CHIRAL_READY : 0]); if (e.reason < 0 && e.reason >= CHIRAL_ACTOR_ERR_FAILED) lua_pushstring(L, actor::kErr[-e.reason]); else lua_pushnil(L); if (e.what != CHIRAL_STRUCK) return 3; PushAttack(L, e.attack); return 4; }, e.by); return; }
    if (e.kind == CHIRAL_EV_ATTACK) { Event("attack", [&](lua_State* L) { PushAttack(L, e.attack); return 1; }); return; }
    if (e.kind == CHIRAL_EV_ORDER) { Event("order", [&](lua_State* L) { PushOrder(L, e.order); const char* t = nullptr; for (auto& x : kOrder) if (x.v == e.state_before) t = x.n; if (t) lua_pushstring(L, t); else if (e.state_before) lua_pushinteger(L, e.state_before); else lua_pushnil(L); return 2; }); return; }
    if (e.kind == CHIRAL_EV_STATE) Event("state", [&](lua_State* L) { lua_pushinteger(L, (lua_Integer)e.flags); lua_pushinteger(L, (lua_Integer)e.flags_before); return 2; }); else if (e.kind == CHIRAL_EV_SAM) Event("sam_spawn", [&](lua_State* L) { lua_pushboolean(L, e.sam != 0); return 1; });
    else if (e.kind == CHIRAL_EV_ONLINE) Event("online", [&](lua_State* L) { if (e.online == CHIRAL_ONLINE_UNKNOWN) lua_pushnil(L); else lua_pushboolean(L, e.online == CHIRAL_ONLINE_ON); return 1; }); else if (e.kind == CHIRAL_EV_STRUCTURE) Event("structure", [&](lua_State* L) { PushStructure(L, e.structure); return 1; });
    else if (e.kind == CHIRAL_EV_ENTITY) Event("entity", [&](lua_State* L) { lua_pushstring(L, e.what == CHIRAL_APPEARED ? "appeared" : "gone"); PushEntity(L, e.entity); return 2; });
    else if (e.kind == CHIRAL_EV_HEALTH) Event("health", [&](lua_State* L) { static const char* const n[] = { "hurt", "healed", "fell", "died" }; lua_pushstring(L, n[(e.what - CHIRAL_HURT) & 3]); PushEntity(L, e.entity); if (e.health_before >= 0) lua_pushnumber(L, e.health_before); else lua_pushnil(L); return 3; });
    else if (e.kind == CHIRAL_EV_HIT) Event("hit", [&](lua_State* L) {
        PushEntity(L, e.entity); lua_createtable(L, 0, 14); const ChHit& h = e.hit; if (h.attacker) { Int(L, "attacker", (lua_Integer)h.attacker); Str(L, "attacker_kind", entidades::kKind[h.attacker_kind < entidades::KINDS ? h.attacker_kind : 4]); } if (h.weapon) Int(L, "weapon", (lua_Integer)h.weapon); Num(L, "amount", h.amount); if (e.health_before >= 0) Num(L, "health_before", e.health_before); if (h.mind_before >= 0) Num(L, "mind_before", h.mind_before); if (h.mind_after >= 0) Num(L, "mind_after", h.mind_after);
        static const struct { const char* n; uint32_t v; } b[] = { {"kill", 1}, {"non_lethal", 2}, {"head", 4}, {"blocked", 8}, {"critical", 16}, {"stealth", 32}, {"on_sam", 64}, {"by_sam", 128} }; for (auto& x : b) Bool(L, x.n, h.flags & x.v); AttackMore(L, e.attack); return 2; });
    else if (e.kind == CHIRAL_EV_SAVE) Event("save", [&](lua_State* L) { static const char* const n[] = { "saved", "save_failed", "loaded", "load_failed" }; lua_pushstring(L, n[(e.what - CHIRAL_SAVED) & 3]); return 1; });
    else if (e.kind == CHIRAL_EV_SAM_TELEPORTED) Event("sam_teleported", [&](lua_State* L) { for (double x : e.from) lua_pushnumber(L, x); for (double x : e.to) lua_pushnumber(L, x); if (e.by) lua_pushstring(L, ModId(e.by)); else lua_pushnil(L); return 7; });
}
static bool Wants(uint32_t kind) { const char* ev = kind == CHIRAL_EV_STRUCTURE ? "structure" : kind == CHIRAL_EV_ENTITY ? "entity" : kind == CHIRAL_EV_HEALTH ? "health" : kind == CHIRAL_EV_HIT ? "hit" : kind == CHIRAL_EV_ORDER ? "order" : kind == CHIRAL_EV_ATTACK ? "attack" : nullptr; if (!ev) return false; static std::vector<Mod*> all; AcquireSRWLockShared(&g_lock); all = g_all; ReleaseSRWLockShared(&g_lock); for (Mod* m : all) for (auto& x : m->refs) if (x.second->kind == K_EVENT && x.second->ev == ev) return true; return false; }
static void Pump(const ChFrame* f) {
    g_f = *f; { static std::vector<Mod*> all; AcquireSRWLockShared(&g_lock); all = g_all; ReleaseSRWLockShared(&g_lock); for (Mod* m : all) if (m->block && !ApiKeep(m->id, m->block)) m->block = 0; }   // block_all dura mientras el mod viva: si se para o falla, se suelta
    if (!g_pending) return; Job j = {}; AcquireSRWLockExclusive(&g_lock); if (!g_jobs.empty()) { j = g_jobs.front(); g_jobs.erase(g_jobs.begin()); } ReleaseSRWLockExclusive(&g_lock); if (!j.m) return; Mod* m = j.m;
    if (j.reload) { if (m->L) { std::vector<ChHandle> hs; for (auto& x : m->refs) if (x.second->kind == K_EVENT && x.second->ev == "unload") hs.push_back(x.first); for (ChHandle h : hs) { auto it = m->refs.find(h); if (it != m->refs.end()) Run(m, "unload", it->second->ref, h, CALL / 5, [](lua_State*) { return 0; }); } } Release(m); m->reloads++; }
    m->files = j.files; m->state = 1; if (!Open(m)) { if (m->state == 1) Stop(m, "Lua could not start"); }
    else if (!Main(m)) { if (m->state == 1) Stop(m, "its main.lua failed"); } else { if (j.reload) { Log(LV_INFO, "Mods\\%s: reloaded (%d).", m->folder.c_str(), m->reloads); ApiNotify(m->id, "Reloaded.", 1); } else Log(LV_INFO, "Mods\\%s: main.lua is running.", m->folder.c_str()); }
    InterlockedDecrement(&g_pending);
}
static void Queue(Mod* m, std::shared_ptr<Files> f, bool reload) { AcquireSRWLockExclusive(&g_lock); if (!reload) g_all.push_back(m); for (auto& j : g_jobs) if (j.m == m) { j.files = f; ReleaseSRWLockExclusive(&g_lock); return; } g_jobs.push_back({ m, f, reload }); InterlockedIncrement(&g_pending); ReleaseSRWLockExclusive(&g_lock); }

// ---- archivos (nunca en el hilo del juego) ---------------------------------------------------------------------------------------
struct Found { std::string key; std::wstring path; double stamp; };
static void Scan(const std::wstring& d, const std::string& rel, int deep, std::vector<Found>& out) {
    WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
    do { if (f.cFileName[0] == L'.' || (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue; std::string n = cargador::Low(cargador::Utf8(f.cFileName)); if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (deep < 8) Scan(d + L"\\" + f.cFileName, rel + n + "/", deep + 1, out); continue; }
        if (n.size() > 4 && !n.compare(n.size() - 4, 4, ".lua") && out.size() < 257) out.push_back({ rel + n, d + L"\\" + f.cFileName, (double)f.ftLastWriteTime.dwHighDateTime * 4294967296.0 + f.ftLastWriteTime.dwLowDateTime + f.nFileSizeLow }); } while (FindNextFileW(h, &f)); FindClose(h);
}
static std::shared_ptr<Files> ReadAll(const std::wstring& dir, const char* folder) {
    std::vector<Found> v; Scan(dir, "", 0, v); if (v.size() > 256) { Log(LV_WARN, "Mods\\%s: more than 256 .lua files.", folder); return nullptr; } auto r = std::make_shared<Files>(); size_t total = 0;
    for (auto& f : v) { std::string t; if (cargador::Read(f.path, t) != 1 || (total += t.size()) > 8u << 20) { Log(LV_WARN, "Mods\\%s: %s could not be read (up to 1 MB each and 8 MB in all, saved as UTF-8).", folder, f.key.c_str()); return nullptr; } if (!t.compare(0, 3, "\xEF\xBB\xBF")) t.erase(0, 3); (*r)[f.key] = t; } return r;
}
static void Watch(bool config(ChMod)) {   // con DevMode, cada medio segundo: si algo cambio y ya lleva una vuelta quieto, se recarga
    std::vector<Mod*> all; AcquireSRWLockShared(&g_lock); all = g_all; ReleaseSRWLockShared(&g_lock);
    for (Mod* m : all) { std::vector<Found> v; Scan(m->dir, "", 0, v); std::vector<double> s; for (auto& f : v) { s.push_back(f.stamp); for (char c : f.key) s.push_back(c); } if (m->stamp.empty()) { m->stamp = m->stampWas = s; } bool cfg = config(m->id) || m->cfg, calm = s == m->stampWas; m->stampWas = s; if (!cfg && (s == m->stamp || !calm)) continue; auto f = ReadAll(m->dir, m->folder.c_str()); if (!f && ++m->tries < 10) { m->cfg = cfg; continue; } m->tries = 0; m->cfg = false; m->stamp = s; if (f && f->count("main.lua")) Queue(m, f, true); }   // si otro programa lo tiene cogido, se prueba otra vez
}

} // namespace guion
void chiral_spend(lua_State* L, int n) { guion::Spend(L, n); }
