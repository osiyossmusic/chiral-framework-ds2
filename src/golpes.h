// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// golpes.h (H13): los golpes que reciben Sam y los demas, y a donde ataca cada enemigo. SOLO LECTURA: no cambia el dano ni la IA.
// - Golpes: el ultimo paso del juego (0x1336D0, hilo del juego) llama a la casilla 4 de EntityManagerGame (gestor, entidad, dano), que esta vacia, justo antes de repartir el dano. Se cambia ese
//   puntero (un dato, no codigo), como fotograma.h con la casilla 2, y solo la primera vez que alguien pide el aviso. No toca 0x129DE0 ni ningun sitio protegido.
// - Dano: +0x8 marcas (EDamageFlags), +0x20 aviso de ataque (AttackEventLink), +0x78 cantidad. Los punteros debiles apuntan a objeto+0x20.
// - Atacante: aviso +0x38 -> contexto (AttackEventContext); contexto +0x70 arma, +0x90 jugador que ataca (+0x48 su entidad), +0xB0 entidad que ataca. Es de donde lo saca el juego.
// - Enemigos: componente de la IA (+0x50) -> individuo (+0x4D00) -> cuerpo: +0x8 entidad, +0x340 punto que ataca, +0x418 bit 0 = lo hay. La alerta la da una consulta del juego.
#pragma once
#include <atomic>
#include "entidades.h"

namespace golpes {
struct Dirs { uintptr_t slot, mgr, final, link[2], ctx[2], comp, ind, info, infoVt; bool attacker, mind, aim; }; static Dirs d = {};   // 0 = esa firma falta. final debe dar lo mismo que mgr
typedef void(__fastcall* HitFn)(void*, void*, void*);
static std::atomic<HitFn> g_orig{ nullptr }; static volatile LONG g_state = 0, g_want = 0, g_lost = 0, g_fault = 0; static volatile LONG g_n[7] = {};   // llamadas del juego, desde otro hilo, sin entidad conocida, apuntados, roces, repetidos y punterias: van al registro con DevMode
 static bool g_off = false;   // g_state: 0 sin poner, 1 puesto, -1 no se pudo
static bool HasHits() { return entidades::Has() && !g_off && d.slot && d.final && d.final == d.mgr && g_state >= 0; }
static bool g_noEnemies = false; static bool HasEnemies() { return !g_noEnemies && entidades::Has() && d.comp && d.ind && d.aim; }
static bool Here() { return fotograma::g_tid && GetCurrentThreadId() == fotograma::g_tid; }
static bool InGame(uintptr_t p) { return p >= entidades::g_lo && p < entidades::g_hi; }
static bool Alive(uintptr_t e, ChEntity& o) { uint64_t id = 0; return e && mundo::R(e + 0x320, id) && entidades::One(id, o) && o.entity == e; }   // sigue en la lista del juego
static float Mind(uintptr_t sam) { uintptr_t p = 0, q = 0; float a = 0, b = 0; return d.mind && mundo::R(sam + 0x56C8, p) && p && mundo::R(p + 0x2D0, q) && q && mundo::R(q + 0x104, a) && mundo::R(q + 0x108, b) && isfinite(a) && isfinite(b) && b > 0 && a <= b * 1.01f ? (a > 0 ? a : 0) : -1; }

struct Hit { ChEntity e; float before; ChHit h; uint32_t atk[2]; float tough; double t; ChAttack a; };   // atk: numero y tipo del ataque (contexto +0x128, y +0x12C de 16 bits, EDSAttackId). tough, solo para el registro: resistencia del enemigo antes del golpe. t: cuando se recogio
// Apuntar no es pegar: mientras alguien apunta, o alumbra con la linterna del arma, el juego manda un ataque de este tipo en cada fotograma, siempre con numero nuevo y sin dano (visto el 23-dic-2026: 163 de 200 avisos).
// Son valores del enum del juego, no direcciones; analisis/exportar_firmas.py comprueba que sigan siendo estos en cada version.
enum { ATK_AIM = 571 /* AimTarget */, ATK_LIGHT = 572 /* TacticalLightTarget */ };
   static float Tough(uintptr_t e) { uintptr_t c = entidades::Component(e, entidades::g_dmgType), l = 0, vt = 0; uint8_t v = 0; float a = 0; return c && mundo::R(c + 0x168, l) && l && mundo::R(l, vt) && entidades::IsLife(vt) && mundo::R(l + 0x50, v) && (v & 1) && mundo::R(l + 0x5C, a) && isfinite(a) ? a : -1; }
    static std::vector<Hit> g_new; static SRWLOCK g_lk = SRWLOCK_INIT;   // el juego reparte casi todos los golpes desde otros hilos (visto el 22-dic-2026): se apuntan alli, y se avisa en el hilo del juego
static bool Weak(uintptr_t at, uintptr_t& obj) { uintptr_t v = 0; obj = 0; if (!mundo::R(at, v) || v < 0x10020) return false; obj = v - 0x20; return true; }
static bool Is(uintptr_t o, const uintptr_t* cls) { uintptr_t vt = 0; return mundo::R(o, vt) && vt && (vt == cls[0] || vt == cls[1]); }
static bool Body(const ChEntity& o) { return !o.kind || (o.kind < 64 && (entidades::kAlive >> o.kind & 1)); }   // alguien, no una cosa
// Quien lleva un arma: el arma +0x338 (debil) o su padre, +0x80. En las patadas, el arma es el propio soldado. Visto en el juego con Tomorrow v134 a v143
static bool Holder(uintptr_t x, uintptr_t& e, ChEntity& o) { e = x; if (Alive(e, o) && Body(o)) return true; if (Weak(x + 0x338, e) && Alive(e, o) && Body(o)) return true; if (mundo::R(x + 0x80, e) && Alive(e, o) && Body(o)) return true; e = 0; return false; }
struct Doer { uint64_t weapon; uintptr_t entity; ChEntity who; };   // entity 0 = no se sabe quien
static Doer Who(uintptr_t c) {   // de un contexto ya comprobado. Si algo no cuadra, no se sabe: nunca se adivina
    Doer r = {}; uintptr_t w = 0, x = 0, e = 0; if (Weak(c + 0x70, w) && Alive(w, r.who)) r.weapon = r.who.id; else w = 0; if (Weak(c + 0x90, x) && mundo::R(x + 0x48, e) && Alive(e, r.who)) r.entity = e;   // en el orden del juego (0x1338E1): primero el jugador
    else if (Weak(c + 0xB0, x) && Alive(x, r.who)) { if (!Body(r.who) && w && Holder(w, e, r.who)) r.entity = e; else if (Alive(x, r.who)) r.entity = x; } else if (w && Holder(w, e, r.who)) r.entity = e; return r;
}
static void Who(uintptr_t dmg, ChHit& h, uint32_t* atk) {
    uintptr_t l = 0, c = 0; if (!d.attacker || !Weak(dmg + 0x20, l) || !Is(l, d.link) || !Weak(l + 0x38, c) || !Is(c, d.ctx)) return; mundo::R(c + 0x128, atk[0]); uint16_t kind = 0; if (mundo::R(c + 0x12C, kind)) atk[1] = kind;
    Doer r = Who(c); h.weapon = r.weapon; if (!r.entity) return; h.attacker = r.who.id; h.attacker_kind = r.who.kind; if (r.entity == mundo::Sam()) h.flags |= CHIRAL_HIT_BY_SAM;
}
// Donde y hacia donde: el aviso de dano +0x98 (double) y +0xB0 = 1 si vale; +0x50 la direccion, de un metro; +0x68 la parte del cuerpo
static void Where(uintptr_t dmg, ChAttack& a) {
    uint8_t ok = 0; double p[3]; float v[3]; int part = -1; a.part = -1; if (mundo::R(dmg + 0xB0, ok) && ok == 1 && mundo::Rd(dmg + 0x98, p, 24) && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2]) && (p[0] != 0 || p[1] != 0)) { memcpy(a.point, p, 24); a.flags |= CHIRAL_ATTACK_POINT; }
    if (mundo::Rd(dmg + 0x50, v, 12)) { double s = (double)v[0] * v[0] + (double)v[1] * v[1] + (double)v[2] * v[2]; if (s > 0.9 && s < 1.1) { memcpy(a.dir, v, 12); a.flags |= CHIRAL_ATTACK_DIR; } } if (mundo::R(dmg + 0x68, part) && part >= 0 && part < 256) a.part = part;
}
// Que le hace a Sam cada tipo de ataque, segun su ficha (DSAttackParameter: +0x20 su tipo, +0xC0 PlayerReactionType, un byte; los tres siguientes son relleno sin valor). La lista del juego: +0x20 cuantas, +0x28 punteros. Se lee una vez.
static uintptr_t g_table = 0; static int8_t g_react[1024]; static int g_reactN = 0;
static void Reactions() {   // solo el hilo del juego
    static double next = 0; double now = fotograma::Now(); if (g_reactN || !g_table || now < next) return; next = now + 2; uintptr_t o = 0, l = 0; int n = 0; if (!mundo::R(g_table, o) || !o || !mundo::R(o + 0x20, n) || n < 100 || n > 4096 || !mundo::R(o + 0x28, l) || !l) return;
    memset(g_react, -1, sizeof(g_react)); int k = 0; for (int i = 0; i < n; i++) { uintptr_t p = 0; uint16_t t = 0; uint8_t v = 0; if (mundo::R(l + 8 * (uintptr_t)i, p) && p && mundo::R(p + 0x20, t) && t < 1024 && mundo::R(p + 0xC0, v) && v <= 14) { g_react[t] = (int8_t)v; k++; } } if (k < n / 2) { g_table = 0; sam::g_say(CHIRAL_LOG_WARN, "Attacks: the game's table is not as expected: what each one does to Sam is not told."); return; } g_reactN = k;
}
static int Reaction(uint32_t type) { return g_reactN && type && type < 1024 ? g_react[type] : -1; }
static uint32_t Flags(uint32_t g) { return (g & (2 | 16 | 32) ? CHIRAL_HIT_KILL : 0) | (g & 8 ? CHIRAL_HIT_NON_LETHAL : 0) | (g & 2048 ? CHIRAL_HIT_HEAD : 0) | (g & 16384 ? CHIRAL_HIT_BLOCKED : 0) | (g & 32768 ? CHIRAL_HIT_CRITICAL : 0) | (g & 8192 ? CHIRAL_HIT_STEALTH : 0); }
static void Note(uintptr_t e, uintptr_t dmg) {
    Hit n = {}; uint32_t g = 0; uint64_t id = 0; mundo::R(dmg + 8, g); if (!mundo::R(dmg + 0x78, n.h.amount) || !isfinite(n.h.amount)) n.h.amount = 0; mundo::R(e + 0x320, id); int kind = (int)(id >> 56);
    if (n.h.amount < 0.5f && kind && !(kind < 64 && (entidades::kAlive >> kind & 1))) { InterlockedIncrement(&g_n[4]); return; }   // roces y desgaste (las botas, 0,04 en cada fotograma; visto el 23-dic-2026) de la carga y otros objetos: no son golpes. Lo primero, que esto corre en los hilos del juego
    ChEntity o; if (!Alive(e, o)) { InterlockedIncrement(&g_n[2]); return; } n.e = o; n.before = o.flags & CHIRAL_ENT_HEALTH ? o.health : -1; n.h.flags = Flags(g); n.h.game_flags = g; Who(dmg, n.h, n.atk); Where(dmg, n.a); if (n.h.amount < 0.5f && (n.atk[1] == ATK_AIM || n.atk[1] == ATK_LIGHT)) { InterlockedIncrement(&g_n[6]); return; } n.tough = kind ? Tough(e) : -1; bool sam = e == mundo::Sam(); if (sam) n.h.flags |= CHIRAL_HIT_ON_SAM; n.h.mind_before = sam ? Mind(e) : -1; n.h.mind_after = -1;
    AcquireSRWLockExclusive(&g_lk); bool fits = g_new.size() < 256; if (fits) g_new.push_back(n); ReleaseSRWLockExclusive(&g_lk); InterlockedIncrement(fits ? &g_n[3] : &g_lost);
}
static bool Safe(uintptr_t e, uintptr_t dmg) { __try { Note(e, dmg); return true; } __except (EXCEPTION_EXECUTE_HANDLER) {} return false; }
static void __fastcall Slot(void* m, void* e, void* dmg) {   // solo apunta; nunca llama a un mod desde aqui
    if (g_want) { InterlockedIncrement(&g_n[0]); if (!Here()) InterlockedIncrement(&g_n[1]); }
    if (g_want && !Safe((uintptr_t)e, (uintptr_t)dmg)) { InterlockedExchange(&g_want, 0); InterlockedExchange(&g_state, -1); InterlockedExchange(&g_fault, 1); }
    g_orig.load(std::memory_order_acquire)(m, e, dmg);
}
static const char* Install() {
    InterlockedExchange(&g_state, -1); uintptr_t was = 0; uint8_t code[3] = {}; if (!mundo::R(d.slot, was)) return "its table cannot be read"; if (!InGame(was) || !mundo::Rd(was, code, 3) || code[0] != 0xC2 || code[1] || code[2]) return "another mod or a game update changed it";
    g_new.reserve(256);   // con el sitio ya pedido, dentro de la cerradura no hay nada que pueda fallar
    DWORD old = 0, x = 0; if (!VirtualProtect((void*)d.slot, 8, PAGE_READWRITE, &old)) return "Windows did not allow it"; g_orig.store((HitFn)was, std::memory_order_release);
    void* got = InterlockedCompareExchangePointer((void* volatile*)d.slot, (void*)Slot, (void*)was); VirtualProtect((void*)d.slot, 8, old, &x); if (got != (void*)was) return "another mod changed it at the same time"; InterlockedExchange(&g_state, 1); return nullptr;
}
// Un golpe cuerpo a cuerpo llega en cada fotograma mientras dura el contacto (de 3 a 12 veces; visto el 23-dic-2026), sin pedir dano, y solo el primero quita consciencia. Se avisa una vez, y otra solo si trae algo nuevo.
static const double kSame = 0.2, kLate = 0.1; struct Touch { uint64_t target, attacker, weapon; uint32_t flags, atk; double t; };   // atk: el numero del ataque. Cada bala trae el suyo, y en una rafaga la vida se lee a veces antes de bajar: sin el, se perdian disparos con dano (visto el 23-dic-2026)
static bool Repeat(std::vector<Touch>& l, const ChEvent& e, uint32_t atk, double now) {
    for (size_t i = 0; i < l.size();) if (now - l[i].t > kSame + kLate) { l[i] = l.back(); l.pop_back(); } else i++;
    bool lost = (e.hit.mind_before >= 0 && e.hit.mind_after >= 0 && e.hit.mind_after < e.hit.mind_before - 0.01f) || (e.health_before >= 0 && (e.entity.flags & CHIRAL_ENT_HEALTH) && e.entity.health < e.health_before - 0.01f), real = e.hit.amount >= 0.5f || lost || !e.entity.entity;
    for (auto& x : l) if (x.target == e.entity.id && x.attacker == e.hit.attacker && x.weapon == e.hit.weapon && x.atk == atk && now - x.t <= kSame && !((x.flags ^ e.hit.flags) & CHIRAL_HIT_BY_SAM)) { bool more = (e.hit.flags & ~x.flags) != 0; if (now > x.t) x.t = now; x.flags |= e.hit.flags; return !real && !more; }
    if (l.size() < 256) l.push_back({ e.entity.id, e.hit.attacker, e.hit.weapon, e.hit.flags, atk, now }); return false;
}
static bool Known(const std::vector<Touch>& l, const Hit& h) { for (auto& x : l) if (h.atk[0] && x.atk == h.atk[0] && x.target == h.e.id && x.attacker == h.h.attacker && x.weapon == h.h.weapon && h.t - x.t <= kSame) return true; return false; }   // otro toque de un golpe ya avisado
// Cada fotograma. El aviso sale en el fotograma siguiente al golpe, con la vida ya bajada. A veces baja un poco despues (4 de 37 balas, hasta 0,1 s; visto el 23-dic-2026): si aun no ha quitado nada, se espera hasta kLate.
// Cada bajada se le apunta al golpe mas antiguo que la espera, y los siguientes empiezan desde ahi: ninguna se cuenta dos veces ni se pierde.
static bool Less(float a, float b) { return a >= 0 && b >= 0 && a < b - 0.01f; }
static void Step(const ChFrame* f) {
    static std::vector<Hit> wait, fresh; const double now = fotograma::Now(); bool want = enlinea::Wanted(CHIRAL_EV_HIT); if (!want) { InterlockedExchange(&g_want, 0); wait.clear(); AcquireSRWLockExclusive(&g_lk); g_new.clear(); ReleaseSRWLockExclusive(&g_lk); return; }
    if (!g_state && HasHits() && mundo::Sam() && (mundo::Flags() & CHIRAL_ST_PLAYING)) {   // no antes: si el juego se cierra al arrancar por otra causa, no se apaga esto
         const char* bad = sam::g_crumb && !sam::g_crumb("hits") ? "the game closed right after turning it on last time" : Install(); if (bad) { InterlockedExchange(&g_state, -1); sam::g_say(CHIRAL_LOG_WARN, "Hits: not available (%s).", bad); } else sam::g_say(CHIRAL_LOG_INFO, "Hits: ready (one pointer changed, no game code)."); }
    Reactions(); static bool told = false; if (g_fault && !told) { told = true; sam::g_say(CHIRAL_LOG_ERROR, "Hits: reading one failed. They are off until the game restarts."); }
    InterlockedExchange(&g_want, g_state == 1); fresh.clear(); fresh.reserve(256); AcquireSRWLockExclusive(&g_lk); fresh.swap(g_new); ReleaseSRWLockExclusive(&g_lk); const size_t old = wait.size(); for (auto& h : fresh) { h.t = now; wait.push_back(h); } LONG lost = InterlockedExchange(&g_lost, 0); if (lost) { static int k = 0; if (k++ < 20) sam::g_say(CHIRAL_LOG_WARN, "Hits: %ld in one frame did not fit.", lost); }
    static std::vector<Touch> touch; static std::vector<Hit> keep; keep.clear();
    for (size_t i = 0; i < wait.size(); i++) {
        auto& h = wait[i]; if (i >= old) { keep.push_back(h); continue; }   // el de ahora mismo: en el fotograma siguiente
        ChEvent e = { sizeof(e), CHIRAL_EV_HIT, f->number }; if (!entidades::One(h.e.id, e.entity)) { e.entity = h.e; e.entity.entity = 0; }   // el golpe se la llevo: como estaba justo antes
        const bool here = e.entity.entity != 0, sam = here && (h.h.flags & CHIRAL_HIT_ON_SAM); float life = e.entity.flags & CHIRAL_ENT_HEALTH ? e.entity.health : -1, mind = sam ? Mind(e.entity.entity) : -1;   // lo que hay ahora, y lo que habia antes del siguiente golpe al mismo
        const bool known = h.h.amount < 0.5f && Known(touch, h);   // si detras hay un golpe nuevo que aun no vio la bajada, es de ese
        if (here) for (size_t j = i + 1; j < wait.size(); j++) { auto& x = wait[j]; if (x.e.id != h.e.id) continue; if (Less(x.before, h.before) || Less(x.h.mind_before, h.h.mind_before)) { if (x.before >= 0) life = x.before; if (x.h.mind_before >= 0) mind = x.h.mind_before; break; } if (known && !Known(touch, x)) { life = h.before; mind = h.h.mind_before; break; } }
        const bool took = Less(life, h.before) || Less(mind, h.h.mind_before); if (here && !took && (h.before > 0 || h.h.mind_before > 0) && now - h.t < kLate && keep.size() < 512) { keep.push_back(h); continue; }
        auto After = [&](Hit& x) { if (x.e.id != h.e.id) return; if (Less(life, x.before) && Less(life, h.before) && x.before <= h.before + 0.01f) x.before = life; if (Less(mind, x.h.mind_before) && Less(mind, h.h.mind_before) && x.h.mind_before <= h.h.mind_before + 0.01f) x.h.mind_before = mind; };
        if (here && took) { for (size_t j = i + 1; j < wait.size(); j++) After(wait[j]); for (auto& x : keep) After(x); }   // esta bajada ya tiene dueno, tambien para los que siguen esperando
        e.health_before = h.before; e.hit = h.h; e.hit.mind_after = mind; e.attack = h.a; e.attack.type = h.atk[1]; e.attack.reaction = Reaction(h.atk[1]); e.attack.attacker = h.h.attacker; e.attack.attacker_kind = h.h.attacker_kind; e.attack.weapon = h.h.weapon; if (h.h.flags & CHIRAL_HIT_BY_SAM) e.attack.flags |= CHIRAL_ATTACK_BY_SAM; if (here && life >= 0) e.entity.health = h.before >= 0 && life > h.before ? h.before : life;   // si se curo mientras tanto, el golpe no quito nada
        if (Repeat(touch, e, h.atk[0], h.t)) { InterlockedIncrement(&g_n[5]); continue; }
        static int k = 0; if (k++ < 200) sam::g_say(CHIRAL_LOG_DEBUG, "Hit on %s %llX by %llX with %llX: asked %.1f, health %.1f -> %.1f, mind %.1f -> %.1f, flags 0x%X, game flags 0x%X, attack %u type %u part %d%s, toughness %.1f -> %.1f.", entidades::kKind[e.entity.kind], e.entity.id, h.h.attacker, h.h.weapon, h.h.amount, h.before, e.entity.flags & CHIRAL_ENT_HEALTH ? e.entity.health : -1, h.h.mind_before, e.hit.mind_after, h.h.flags, h.h.game_flags, h.atk[0], h.atk[1], h.a.part, h.a.flags & CHIRAL_ATTACK_POINT ? "" : " (no point)", h.tough, e.entity.entity && e.entity.kind ? Tough(e.entity.entity) : -1); sam::Tell(e);
    }
    wait.swap(keep);
}

// Por que no se lee la vida o la IA de una maquina que esta cerca: al registro, una vez por cada una y veinte como mucho
static void Diag() {
    static double next = 0; static int k[2] = {}; static std::map<uint64_t, int> seen[2]; double now = fotograma::Now(), sp[3]; if (k[0] + k[1] >= 30 || now < next || !mundo::SamPos(sp)) return; next = now + 1;
    for (auto& s : entidades::g_seen) {
        ChEntity o; if (s.second.e.kind < 32 || s.second.e.kind > 38 || !entidades::One(s.first, o) || (o.flags & (CHIRAL_ENT_HEALTH | CHIRAL_ENT_ASLEEP))) continue; int lejos = sam::Far(o.pos, sp) >= 80; if (++seen[lejos][s.first] != 3 || k[lejos] >= (lejos ? 10 : 20)) continue; k[lejos]++;   // tres segundos sin vida: de cerca y de lejos, por si el juego las simplifica con la distancia
        uintptr_t c = entidades::Component(o.entity, entidades::g_dmgType), l = 0, vt = 0, a = 0, x = 0, iv = 0; uint8_t v = 0; int n = 0, ai = 0; if (c) mundo::R(c + 0x168, l); if (l) { mundo::R(l, vt); mundo::R(l + 0x28, v); } uint64_t f = 0; mundo::R(o.entity + 0x98, f);
        if (mundo::R(o.entity + 0xA0, n) && n > 0 && n <= 512 && mundo::R(o.entity + 0xA8, a) && a) for (int i = 0; i < n; i++) { uintptr_t q = 0, w = 0; if (mundo::R(a + 8 * (uintptr_t)i, q) && q && mundo::R(q, w) && w == d.comp) { ai = 1; if (mundo::R(q + 0x50, x) && x) mundo::R(x, iv); } }
        sam::g_say(CHIRAL_LOG_DEBUG, "No health for %s %llX at %.0f m: flags %llX, %d components, damage %s, life class %llX valid %d, AI %s class %llX.", entidades::kKind[o.kind], (unsigned long long)o.id, sam::Far(o.pos, sp), (unsigned long long)f, n, c ? "yes" : "no", InGame(vt) ? (unsigned long long)(vt - entidades::g_lo) : 0ull, v & 1, ai ? "yes" : "no", InGame(iv) ? (unsigned long long)(iv - entidades::g_lo) : 0ull);
    }
}
static int CallInfo(uintptr_t fn, uintptr_t o, uint64_t id, uintptr_t& r) { __try { r = ((uintptr_t(__fastcall*)(uintptr_t, uint64_t*))fn)(o, &id); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) {} return 0; }
static int Alert(uint64_t id) {   // la ficha del enemigo, por su numero: casilla 0 del servicio. Tomorrow la engancha y deja pasar esta llamada
    static bool bad = false; uintptr_t o = 0, vt = 0, fn = 0, r = 0; int p = -1, k = (int)(id >> 56); if (!(k == 1 || k == 2 || (k >= 32 && k <= 38) || k == 49)) return CHIRAL_ALERT_UNKNOWN;   // la ficha de los otros tipos es de otra clase, sin alerta (0x18A1680)
    if (bad || !d.info || !d.infoVt || !mundo::R(d.info, o) || !o || !mundo::R(o, vt) || vt != d.infoVt || !mundo::R(vt, fn) || !InGame(fn)) return CHIRAL_ALERT_UNKNOWN;
    if (!CallInfo(fn, o, id, r)) { bad = true; sam::g_say(CHIRAL_LOG_ERROR, "Enemies: the game's function failed. Their alert is off until the game restarts."); return CHIRAL_ALERT_UNKNOWN; } return r && mundo::R(r + 0xC0, p) && p >= 0 && p <= 4 ? p : CHIRAL_ALERT_UNKNOWN;
}
static bool On(const double* aim, const double* feet) { double x = aim[0] - feet[0], y = aim[1] - feet[1], z = aim[2] - feet[2]; return x * x + y * y < 1.5 * 1.5 && z > -0.7 && z < 2.6; }
static int Enemy(uint64_t id, ChEnemy* out) {   // 1 = tiene quien decida por el; 0 = no, o ya no esta
    ChEntity e; double sp[3]; if (!Here() || !HasEnemies() || !mundo::SamPos(sp)) return -1; if (!entidades::One(id, e) || e.kind == CHIRAL_KIND_PLAYER) return 0; int n = 0; uintptr_t a = 0, ind = 0, b = 0, own = 0; if (!mundo::R(e.entity + 0xA0, n) || n <= 0 || n > 512 || !mundo::R(e.entity + 0xA8, a) || !a) return 0;
    for (int i = 0; i < n && !ind; i++) { uintptr_t c = 0, vt = 0, x = 0; if (mundo::R(a + 8 * (uintptr_t)i, c) && c && mundo::R(c, vt) && vt == d.comp && mundo::R(c + 0x50, x) && x && mundo::R(x, vt) && vt == d.ind) ind = x; } if (!ind) return 0;
    ChEnemy o = {}; o.alert = Alert(id); uint8_t h = 0, k = 0; double p[3], q[3];   // la IA escribe desde otros hilos: dos lecturas iguales, o nada
    if (mundo::R(ind + 0x4D00, b) && b && mundo::R(b + 8, own) && own == e.entity && mundo::R(b + 0x418, h) && (h & 1) && mundo::Rd(b + 0x340, p, 24) && mundo::Rd(b + 0x340, q, 24) && mundo::R(b + 0x418, k) && (k & 1) && !memcmp(p, q, 24) && isfinite(p[0]) && isfinite(p[1]) && isfinite(p[2])) { memcpy(o.aim, p, 24); o.flags = CHIRAL_ENEMY_AIMS | (On(p, sp) ? CHIRAL_ENEMY_AIMS_AT_SAM : 0); }
    *out = o; return 1;
}
} // namespace golpes
