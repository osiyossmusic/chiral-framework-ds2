// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// mundo.h: lo que pasa en el juego, solo leyendo memoria (H2): estados, nave, pantalla, Sam y su accion.
// Las direcciones salen de las firmas (nada fijo). Cada lectura va protegida y se valida por la tabla virtual de su clase:
// si algo no cuadra, "no se sabe" (0), nunca un dato inventado. Vale desde cualquier hilo: no guarda nada entre llamadas.
#pragma once
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "chiral.h"

namespace mundo {

static bool Rd(uintptr_t p, void* out, size_t n) { if (p < 0x10000) return false; __try { memcpy(out, (const void*)p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
template <class T> static bool R(uintptr_t p, T& v) { return Rd(p, &v, sizeof(T)); }

// Direcciones absolutas; 0 = esa firma falta y lo que depende de ella queda apagado.
struct Dirs { uintptr_t game, gameVt, ship, shipVt, hud, players, playersVt, samVt; bool action; };
static Dirs d = {};
static bool HasStates() { return d.game && d.gameVt; }
static bool HasShip() { return d.ship && d.shipVt; }
static bool HasScreen() { return d.hud != 0; }
static bool HasSam() { return d.players && d.playersVt && d.samVt; }
static bool HasAction() { return HasSam() && d.action; }

static bool GameObj(uintptr_t& gs) { uintptr_t vt = 0; return HasStates() && R(d.game, gs) && gs && R(gs, vt) && vt == d.gameVt; }

// Sam = [[[PlayerManagerGame]+0x48]+0x48]: el jugador local y su entidad. Se comprueba su clase y que apunte de vuelta al jugador.
static uintptr_t Sam() {
    uintptr_t pm = 0, vt = 0, pl = 0, e = 0, back = 0;
    if (!HasSam() || !R(d.players, pm) || !pm || !R(pm, vt) || vt != d.playersVt || !R(pm + 0x48, pl) || !pl || !R(pl + 0x48, e) || !e) return 0;
    return R(e, vt) && vt == d.samVt && R(e + 0x338, back) && back == pl ? e : 0;
}
static bool SamPos(double* p) { uintptr_t e = Sam(); double t[3]; if (!e || !Rd(e + 0xE8, t, 24) || !isfinite(t[0]) || !isfinite(t[1]) || !isfinite(t[2])) return false; memcpy(p, t, 24); return true; }
static int Action() { uintptr_t e = HasAction() ? Sam() : 0, p = 0; int a = -1; return e && R(e + 0x5658, p) && p && R(p + 0x7548, a) && a >= 0 && a <= 64 ? a : -1; }

// La velocidad del mundo (DSTimeScaleController +0x40): 1 normal; menos, camara lenta del juego. -1 = no se sabe
static uintptr_t g_speed = 0; static float SpeedRaw() { uintptr_t c = 0; float s = -1; return g_speed && R(g_speed, c) && c && R(c + 0x40, s) && s >= 0 && s <= 4 ? s : -1; } static float Speed() { float s = SpeedRaw(); return s < 0 ? 1 : s; }

static bool Raw(int which, uint64_t* out) {
    uintptr_t o = 0; uint64_t v = 0; *out = 0;
    switch (which) {
    case CHIRAL_RAW_STATES_LOW: case CHIRAL_RAW_STATES_HIGH: case CHIRAL_RAW_STATES_LOW_NEXT: case CHIRAL_RAW_STATES_HIGH_NEXT:
        if (!GameObj(o) || !R(o + 0x160 + 8 * (uintptr_t)(which - CHIRAL_RAW_STATES_LOW), v)) return false; break;
    case CHIRAL_RAW_SCREEN: { uintptr_t m = 0; if (!HasScreen() || !R(d.hud, o) || !o || !R(o + 0x80, m) || !m || !R(m + 0x10, v)) return false; break; }
    case CHIRAL_RAW_SHIP: {   // operacion 4 de la lista = DSPrivateRoomOperationState; +0x60 = la de ahora, +0x68 = la siguiente (0xFFFF = ninguna)
        uintptr_t arr = 0, op = 0, vt = 0; int n = 0; uint32_t cur = 0, next = 0;
        if (!HasShip() || !R(d.ship, o) || !o || !R(o + 0x30, n) || n <= 4 || !R(o + 0x38, arr) || !arr || !R(arr + 0x20, op) || !op || !R(op, vt) || vt != d.shipVt || !R(op + 0x60, cur) || !R(op + 0x68, next)) return false;
        v = cur | (uint64_t)next << 32; break; }
    default: return false;
    }
    *out = v; return true;
}

// Los numeros son los de EDSGameStateForScript. Bajos: 0 a 63. Altos: 64 en adelante.
#define ST_B(n) (1ull << (n))
struct Map { uint64_t low, high, flag; };
static const Map kMap[] = {
    { ST_B(2), 0, CHIRAL_ST_PAUSED }, { ST_B(30), 0, CHIRAL_ST_SYSTEM_PAUSE }, { ST_B(5), 0, CHIRAL_ST_RING_TERMINAL },
    { ST_B(0) | ST_B(1), ST_B(83 - 64), CHIRAL_ST_DELIVERY_TERMINAL }, { ST_B(8), 0, CHIRAL_ST_WEAPON_WHEEL }, { ST_B(12), 0, CHIRAL_ST_ORDER_SUMMARY },
    { ST_B(45), 0, CHIRAL_ST_SIGN }, { ST_B(6) | ST_B(7) | ST_B(19) | ST_B(20) | ST_B(21), 0, CHIRAL_ST_CUTSCENE },
    { 0, ST_B(77 - 64), CHIRAL_ST_PHOTO_MODE }, { ST_B(24) | ST_B(40), 0, CHIRAL_ST_LOADING }, { ST_B(13), 0, CHIRAL_ST_FAST_TRAVEL },
    { ST_B(31), 0, CHIRAL_ST_ZONE_CHANGE }, { ST_B(3) | ST_B(38), 0, CHIRAL_ST_SHIP }, { ST_B(32), 0, CHIRAL_ST_SHIP_ENTRANCE },
    { ST_B(25), 0, CHIRAL_ST_HEARTMAN_ROOM }, { ST_B(15) | ST_B(42), 0, CHIRAL_ST_FAINTED }, { ST_B(41), 0, CHIRAL_ST_DEAD },
    { ST_B(14), 0, CHIRAL_ST_GAME_OVER }, { ST_B(51), 0, CHIRAL_ST_CREDITS }, { 0, ST_B(72 - 64), CHIRAL_ST_MEMORY },
    { 0, ST_B(79 - 64), CHIRAL_ST_NO_VEHICLES }, { ST_B(16), 0, CHIRAL_ST_BOSS_BATTLE }, { ST_B(34), 0, CHIRAL_ST_HIGGS_DUEL },
};
// Las que no quitan el control normal de Sam: con cualquier otra encendida no hay CHIRAL_ST_PLAYING.
static const uint64_t kFree = CHIRAL_ST_MOUNTED | CHIRAL_ST_NO_VEHICLES | CHIRAL_ST_BOSS_BATTLE | CHIRAL_ST_HIGGS_DUEL;

// Tampoco es juego libre, aunque no tengan aviso propio: la mochila, el combate con la marea, tras vencer a un jefe, la aniquilacion, recolocar la carga, reformas, aguas termales, preparar el equipo, cancelar un pedido y pasar el tiempo.
// Casi todos son los del juego para prohibir el modo foto (0xBF605B); el 17 sale solo unos 5 s antes de la cinematica del jefe. La radio (29), no: puede sonar andando.
static const uint64_t kBusy = ST_B(4) | ST_B(9) | ST_B(11) | ST_B(17) | ST_B(18) | ST_B(23) | ST_B(26) | ST_B(27) | ST_B(28) | ST_B(36) | ST_B(39);
static const uint64_t kNoActor = ST_B(17) | ST_B(18) | ST_B(27) | ST_B(28);
static bool Low(uint64_t& lo) { uint64_t next; if (!Raw(CHIRAL_RAW_STATES_LOW, &lo) || !Raw(CHIRAL_RAW_STATES_LOW_NEXT, &next)) return false; lo |= next; return true; }   // tambien lo ya pedido para el fotograma siguiente (una carga, una cinematica)
static bool NoActor() { uint64_t lo; return !Low(lo) || (lo & kNoActor); }   // sin poder leer los estados, tampoco

static uint64_t Flags() {
    uint64_t lo, hi, next, v, f = 0;
    if (!Low(lo) || !Raw(CHIRAL_RAW_STATES_HIGH, &hi) || !Raw(CHIRAL_RAW_STATES_HIGH_NEXT, &next)) return 0;
    hi |= next;   // el modo foto se anuncia un fotograma antes en +0x178
    for (auto& m : kMap) if ((lo & m.low) || (hi & m.high)) f |= m.flag;
    if (Raw(CHIRAL_RAW_SHIP, &v) && v != 0x0000FFFF0000FFFFull) f |= CHIRAL_ST_SHIP;
    if (Raw(CHIRAL_RAW_SCREEN, &v) && v < ST_B(60) && (v & ST_B(41))) f |= CHIRAL_ST_MEMORY;   // contexto 41, GhostFuyoFuyo
    int a = Action(); if (a == 3 || a == 6 || a == 14 || a == 15 || a == 29) f |= CHIRAL_ST_MOUNTED;
    if (!(f & ~kFree) && !(lo & kBusy) && Sam()) f |= CHIRAL_ST_PLAYING;
    return f;
}
static const char* const kFlagName[] = { "playing", "paused", "system_pause", "ring_terminal", "delivery_terminal", "weapon_wheel", "order_summary", "sign", "cutscene",
    "photo_mode", "loading", "fast_travel", "zone_change", "ship", "ship_entrance", "heartman_room", "fainted", "dead", "game_over", "credits", "memory", "mounted",
    "no_vehicles", "boss_battle", "higgs_duel", "modal" };
static void FlagText(uint64_t f, char* out, size_t n) { out[0] = 0; for (int i = 0; i < (int)_countof(kFlagName); i++) if (f >> i & 1) { if (out[0]) strcat_s(out, n, " "); strcat_s(out, n, kFlagName[i]); } if (!out[0]) strcpy_s(out, n, "(none)"); }

} // namespace mundo
