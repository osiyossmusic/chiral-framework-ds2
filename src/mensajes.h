// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// mensajes.h (H13): mensajes de un mod a otro (send y on_message), tambien entre C++ y Lua. No tocan el juego.
// - send copia el contenido y vale desde cualquier hilo; se entrega al empezar el fotograma siguiente, en el hilo del juego y en el orden en que se mandaron.
// - Lo que un mod conteste desde dentro sale en el fotograma siguiente: dos mods que se contestan no pueden dejar el juego dando vueltas.
#pragma once
#include <string>
#include <vector>
#include "fotograma.h"

namespace mensajes {
struct Msg { ChMod from, to; uint32_t type; std::string topic, data; double t; };
struct Ear { ChHandle h; ChMod mod; std::string topic; bool all; ChMessageFn fn; void* user; volatile LONG on; };   // no se liberan
static SRWLOCK g_lock = SRWLOCK_INIT; static std::vector<Msg> g_q; static std::vector<Ear*> g_ears; static size_t g_bytes = 0; static void (*g_lua)(const ChMessage&, ChMod to) = nullptr; static const char* (*g_id)(ChMod) = nullptr; static bool (*g_waits)(ChMod) = nullptr;
enum { MAXDATA = 65536, MAXMOD = 500, MAXBYTES = 16 << 20 };

static bool Topic(const char* t) { size_t n = t ? strnlen(t, 97) : 0; if (!n || n > 96) return false; for (; *t; t++) if ((uint8_t)*t <= 0x20 || *t == 0x7F) return false; return true; }
// 1 = en la cola; 0 = no cabe
static int Send(ChMod from, ChMod to, const char* topic, uint32_t type, const void* data, uint32_t size) {
    Msg m = { from, to, type, topic, std::string(), fotograma::Now() }; m.data.resize(size); if (size && !mundo::Rd((uintptr_t)data, &m.data[0], size)) return 0;
    AcquireSRWLockExclusive(&g_lock); int n = 0; for (auto& x : g_q) n += x.from == from; bool ok = n < MAXMOD && g_bytes + size <= MAXBYTES; if (ok) { g_bytes += size; g_q.push_back(std::move(m)); } ReleaseSRWLockExclusive(&g_lock); return ok;
}
static void Listen(ChHandle h, ChMod mod, const char* topic, ChMessageFn fn, void* user) { Ear* e = new Ear{ h, mod, topic ? topic : "", !topic, fn, user, 1 }; AcquireSRWLockExclusive(&g_lock); g_ears.push_back(e); ReleaseSRWLockExclusive(&g_lock); }
static bool Cancel(ChMod mod, ChHandle h) { bool ok = false; AcquireSRWLockExclusive(&g_lock); for (size_t i = 0; i < g_ears.size(); i++) if (g_ears[i]->h == h && g_ears[i]->mod == mod) { InterlockedExchange(&g_ears[i]->on, 0); g_ears.erase(g_ears.begin() + i); ok = true; break; } ReleaseSRWLockExclusive(&g_lock); return ok; }
static void CancelMod(ChMod mod) {
    AcquireSRWLockExclusive(&g_lock); for (size_t i = 0; i < g_ears.size();) if (g_ears[i]->mod == mod) { InterlockedExchange(&g_ears[i]->on, 0); g_ears.erase(g_ears.begin() + i); } else i++;
    for (size_t i = 0; i < g_q.size();) if (g_q[i].from == mod || g_q[i].to == mod) { g_bytes -= g_q[i].data.size(); g_q.erase(g_q.begin() + i); } else i++; ReleaseSRWLockExclusive(&g_lock);
}
static void Step(uint64_t frame) {   // solo el hilo del juego
    static std::vector<Msg> q; static std::vector<Ear*> ears; q.clear(); double now = fotograma::Now();
    AcquireSRWLockExclusive(&g_lock); if (!g_q.empty()) { q.swap(g_q); g_bytes = 0; ears = g_ears; for (size_t i = 0; i < q.size();) if (q[i].to && (fotograma::Hold(q[i].to) == 1 || (g_waits && g_waits(q[i].to))) && now - q[i].t < 30) { g_bytes += q[i].data.size(); g_q.push_back(std::move(q[i])); q.erase(q.begin() + i); } else i++; } ReleaseSRWLockExclusive(&g_lock);   // si el otro aun esta cargando, espera por el
    for (auto& m : q) {
        ChMessage c = { sizeof(c), m.type, m.from, m.to, g_id(m.from), m.topic.c_str(), m.data.c_str(), (uint32_t)m.data.size(), 0, frame };
        for (Ear* e : ears) if (e->on && !fotograma::Hold(e->mod) && e->mod != (m.to ? 0 : m.from) && (!m.to || m.to == e->mod) && (e->all || e->topic == m.topic)) { ChMessage x = c; auto go = [&] { e->fn(&x, e->user); }; fotograma::Safe(e->mod, "message", &e->on, go); }
        if (g_lua) g_lua(c, m.to);
    }
}
} // namespace mensajes
