// Loose Asi: a mod that is a single .asi file and uses Chiral if it is installed. Build it with build.bat and copy LooseAsi.asi next to DS2.exe.
// SPDX-License-Identifier: MIT
#define CHIRAL_LOOSE_ASI                            // adds Chiral_Find()
#include "../../src/chiral.h"

static DWORD WINAPI Start(LPVOID) {
    ChMod self; const ChiralApi* api = Chiral_Find("LooseAsi", &self, 60000);   // waits up to a minute for Chiral
    if (!api) return 0;                             // no Chiral: here your mod could go on without it, or tell the player it is needed
    api->declare(self, "1.0.0");
    if (!api->require(self, "Chiral", "1.0")) return 0;
    api->log_text(self, CHIRAL_LOG_INFO, "Hello from a loose .asi.");
    api->notify(self, "Hello from a loose .asi.", 4);
    return 0;
}
BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); if (HANDLE t = CreateThread(nullptr, 0, Start, nullptr, 0, nullptr)) CloseHandle(t); }   // never wait here
    return TRUE;
}
