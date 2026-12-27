// Photo Counter: how to hook a function of the game with a signature of your own. Each photo taken in photo mode is counted, also between sessions.
// Build it with build.bat and copy this folder (mod.ini, signatures.ini and main.dll) to <game>\Chiral\Mods\PhotoCounter.
// SPDX-License-Identifier: MIT
#include <windows.h>
#include <cstdio>
#include "../../src/chiral.h"

static const ChiralApi* api; static ChMod self; static volatile LONG photos, waiting;

typedef void (__fastcall* TakenFn)(void* menu);
static TakenFn original;                            // Chiral fills it in: one variable per hook, never a copy of it

static void Tell(void*) {                           // in the game's own thread. Notices are hidden in photo mode, so it waits until the player leaves it
    if (api->state_flags() & CHIRAL_ST_PHOTO_MODE) { api->timer(self, Tell, nullptr, 500, 0); return; }
    InterlockedExchange(&waiting, 0);
    char t[80]; sprintf_s(t, "Photos taken: %ld", photos);
    api->notify(self, t, 3); api->log_text(self, CHIRAL_LOG_INFO, t);
}
static void __fastcall Taken(void* menu) {          // our detour: the same arguments as the original
    original(menu);                                 // always call it, and always through the variable
    LONG n = InterlockedIncrement(&photos); api->data_set(self, "photos", &n, sizeof(n));
    if (!InterlockedExchange(&waiting, 1)) api->timer(self, Tell, nullptr, 1500, 0);   // one notice for all of them
}

extern "C" __declspec(dllexport) int ChiralMod_Load(const ChiralApi* a, ChMod me) {
    if (!CHIRAL_HAS(a, data_set)) return 0;
    api = a; self = me; LONG n; if (api->data_get(self, "photos", &n, sizeof(n)) == sizeof(n)) photos = n;   // kept in Chiral\Data\photocounter.dat
    ChHook h = { sizeof(h) };
    h.target = "PhotoCounter:Photo.Taken";          // from signatures.ini
    h.detour = (void*)Taken; h.original = (void**)&original;
    int error; return api->hook_install(self, &h, &error) != 0;   // refused: Chiral.log says why, and the mod does not load
}
