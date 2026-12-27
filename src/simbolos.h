// SPDX-License-Identifier: LGPL-3.0-only
// Copyright (c) 2026 Osi & Yoss Music
// simbolos.h: copia a un archivo la tabla ExportedSymbols del motor (nombres de funciones y variables del juego).
// Solo con DevMode = on, solo lee, y cada lectura va protegida: si la memoria no es lo que se espera, se para y lo dice.
// La estructura es la de Horizon Forbidden West (estudiada en Cauldron, sin copiar codigo); en DS2 los tamanos coinciden
// (ExportedSymbolGroup 0x38 y ExportedSymbols 0x50, por su RTTI), pero esta copia es la que lo confirma.
//   Array de Decima: u32 count, u32 capacity, T* data.
//   ExportedSymbols: Array<ExportedSymbolGroup*> groups (+0) ...
//   ExportedSymbolGroup (0x38): vtable +0, u32 mask +8, const char* namespace +0x10, Array<ExportedSymbol> symbols +0x18.
//   ExportedSymbol (0xB0): u8 kind +0, namespace +0x10, name +0x18; definicion exportada +0x30 (direccion +0x30, nombre +0x38,
//   cabecera +0x40, fuente +0x48); definicion interna +0x70 (direccion +0x70).
#pragma once
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <unordered_map>

namespace simbolos {

// Antes de leer, VirtualQuery: solo memoria comprometida, sin PAGE_GUARD ni NOACCESS (una pagina de guarda de la pila de otro
// hilo no se toca nunca). La ultima region se recuerda. El __try queda como segunda red. Solo lo usa un hilo.
static uintptr_t g_rb = 0, g_re = 0;   // region legible recordada
static bool Readable(uintptr_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    if (p >= g_rb && p + n <= g_re) return true;
    MEMORY_BASIC_INFORMATION m;
    for (uintptr_t a = p; a < p + n; ) {
        if (!VirtualQuery((LPCVOID)a, &m, sizeof(m)) || m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !m.Protect) return false;
        uintptr_t e = (uintptr_t)m.BaseAddress + m.RegionSize; if (a == p) { g_rb = (uintptr_t)m.BaseAddress; g_re = e; } else g_re = e; a = e;
    }
    return true;
}
static bool RdRaw(uintptr_t p, void* out, size_t n) { __try { memcpy(out, (const void*)p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; } }
static bool Rd(uintptr_t p, void* out, size_t n) { return Readable(p, n) && RdRaw(p, out, n); }
template <class T> static bool R(uintptr_t p, T& v) { return Rd(p, &v, sizeof(T)); }
// Texto corto y legible; si no lo es, devuelve false.
static bool StrRaw(uintptr_t p, char* out, size_t n, bool* cut) {
    size_t i = 0;
    __try {
        for (; i + 1 < n; i++) { char c = ((const char*)p)[i]; if (!c) break; if ((unsigned char)c < 32 || (unsigned char)c > 126) { out[0] = 0; return false; } out[i] = c; }
    } __except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; return false; }
    out[i] = 0; *cut = i + 1 >= n; return true;
}
// Texto legible; si no cabe se corta y acaba en "~". Devuelve false si no es texto o no se puede leer.
static bool Str(uintptr_t p, char* out, size_t n) {
    out[0] = 0; if (!p) return true;
    if (!Readable(p, 1)) return false;
    size_t room = (size_t)(g_re - p);   // Readable deja recordada la region que contiene p: no se lee mas alla de su final
    if (n > room + 1) n = room + 1;
    bool cut = false; if (!StrRaw(p, out, n, &cut)) return false;
    if (cut && n > 2) out[n - 2] = '~';
    return true;
}

struct Arr { uint32_t count, cap; uintptr_t data; };
static bool ArrOk(const Arr& a, uint32_t max) { return a.count <= a.cap && a.cap <= max && (a.count == 0 || a.data >= 0x10000); }

static const char* const kKind[] = { "atom", "enum", "class", "struct", "typedef", "function", "variable", "container", "reference", "pointer", "source" };

// Cuantos grupos tiene la tabla en g, o -1 si g no parece la tabla.
static int Groups(uintptr_t g, uintptr_t base, uintptr_t size) {
    Arr a; if (!R(g, a) || !ArrOk(a, 20000)) return -1;
    if (!a.count) return 0;
    uintptr_t first; uintptr_t vt;
    if (!R(a.data, first) || !R(first, vt) || vt < base || vt >= base + size) return -1;   // cada grupo empieza con su tabla virtual, dentro del juego
    return (int)a.count;
}

struct Totals { int groups = 0, symbols = 0, functions = 0, variables = 0, bad = 0; long long steps = 0; };
// Corte unico: muchas lecturas malas (mas que buenas) o demasiadas vueltas = la estructura no es la esperada.
static bool Enough(const Totals& t) { return (t.bad > 2000 && t.bad > t.symbols) || t.steps > 2000000; }

// Suma de simbolos de todos los grupos, para ver si la tabla ya no cambia. -1 si algo no se lee.
static long long Count(uintptr_t g) {
    Arr a; if (!R(g, a) || !ArrOk(a, 20000)) return -1; long long n = 0;
    for (uint32_t i = 0; i < a.count; i++) { uintptr_t grp; Arr s; if (!R(a.data + i * 8, grp) || !R(grp + 0x18, s) || !ArrOk(s, 100000)) return -1; n += s.count; }
    return n;
}

// Un nombre con su direccion, para symbol().
struct Entry { uintptr_t addr; bool empty; volatile LONG said; };
typedef std::unordered_map<std::string, Entry> Index;
// Funcion vacia en esta version del juego: empieza por "ret" o "ret 0".
static bool Empty(uintptr_t a) { uint8_t c[3] = {}; return Rd(a, c, 3) && (c[0] == 0xC3 || (c[0] == 0xC2 && !c[1] && !c[2])); }

// Escribe la tabla en f (si lo hay) y apunta en ix las funciones y variables del juego (si lo hay). Devuelve false si a mitad se ve que la estructura no es la esperada (lo anota en el archivo).
static bool Write(FILE* f, uintptr_t g, uintptr_t base, uintptr_t size, Totals& t, Index* ix = nullptr) {
    Arr groups; if (!R(g, groups) || !ArrOk(groups, 20000)) return false;
    if (f) fprintf(f, "# kind\tnamespace\tname\taddress (game+0x... or absolute)\theader\tsource\n");
    for (uint32_t i = 0; i < groups.count; i++) {
        if (Enough(t)) { if (f) fprintf(f, "# too many unreadable entries: layout differs, stopped\n"); return false; }
        uintptr_t grp, vt; t.steps++;
        if (!R(groups.data + i * 8, grp) || !R(grp, vt) || vt < base || vt >= base + size) { if (f) fprintf(f, "# group %u: not a group (its virtual table is not in the game), skipped\n", i); t.bad++; continue; }
        char gns[128]; uintptr_t gnsp = 0; R(grp + 0x10, gnsp); Str(gnsp, gns, sizeof(gns));
        Arr syms; if (!R(grp + 0x18, syms) || !ArrOk(syms, 100000)) { if (f) fprintf(f, "# group %u at %p: unexpected layout, skipped\n", i, (void*)grp); t.bad++; continue; }
        t.groups++;
        for (uint32_t k = 0; k < syms.count; k++) {
            if (Enough(t)) { if (f) fprintf(f, "# too many unreadable entries: layout differs, stopped\n"); return false; }
            t.steps++; uintptr_t s = syms.data + (uintptr_t)k * 0xB0;
            uint8_t kind; uintptr_t nsp, nmp, addr, dnp, hp, sp;
            if (!R(s, kind) || !R(s + 0x10, nsp) || !R(s + 0x18, nmp) || !R(s + 0x30, addr) || !R(s + 0x38, dnp) || !R(s + 0x40, hp) || !R(s + 0x48, sp)) { t.bad++; if (k == 0) break; continue; }
            char ns[128], nm[160], dn[160], hf[260], sf[260];
            bool ok = Str(nsp, ns, sizeof(ns)) & Str(nmp, nm, sizeof(nm)) & Str(dnp, dn, sizeof(dn)) & Str(hp, hf, sizeof(hf)) & Str(sp, sf, sizeof(sf));
            if (!ok || kind > 10) { t.bad++; if (k == 0) break; continue; }   // si falla el primero, el grupo entero se salta
            const char* name = dn[0] ? dn : nm;
            if (ix && (kind == 5 || kind == 6) && addr >= base && addr < base + size && ix->size() < 100000) ix->emplace(std::string(ns[0] ? ns : gns) + "/" + name, Entry{ addr, kind == 5 && Empty(addr), 0 });   // repetido: vale el primero
            char where[40];
            if (addr >= base && addr < base + size) sprintf_s(where, "game+0x%llX", (unsigned long long)(addr - base));
            else sprintf_s(where, "%p", (void*)addr);
            if (f) fprintf(f, "%s\t%s\t%s\t%s\t%s\t%s\n", kKind[kind], ns[0] ? ns : gns, name, addr ? where : "-", hf, sf);
            t.symbols++; if (kind == 5) t.functions++; if (kind == 6) t.variables++;
        }
    }
    return true;
}

} // namespace simbolos
