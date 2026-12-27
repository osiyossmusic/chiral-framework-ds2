// Hello Hotkey: the smallest useful mod for Chiral Framework. L1 + R1 on any pad, or Left Ctrl + K, shows what is going on in the game.
// Build it with build.bat and copy this folder (mod.ini and main.dll) to <game>\Chiral\Mods\HelloHotkey.
// SPDX-License-Identifier: MIT
#include <string>
#include "../../src/chiral.h"

static const ChiralApi* api; static ChMod self;

static void Later(void*) { api->notify(self, "And this came from a timer, 4 seconds later.", 3); }

static void Hello(const ChBindEvent*, void*) {   // runs in the game's own thread
    uint64_t f = api->state_flags();
    const char* what = f & CHIRAL_ST_RING_TERMINAL ? "you are in the ring terminal" : f & CHIRAL_ST_PAUSED ? "the game is paused" : f & CHIRAL_ST_WEAPON_WHEEL ? "the weapon wheel is open"
        : f & CHIRAL_ST_CUTSCENE ? "a cutscene is playing" : f & CHIRAL_ST_MOUNTED ? "you are riding something" : f & CHIRAL_ST_PLAYING ? "you are playing" : "you are in some menu";
    api->notify(self, (std::string("Hello! Right now ") + what + ".").c_str(), 3);
    api->timer(self, Later, nullptr, 4000, 0);
    api->log_text(self, CHIRAL_LOG_INFO, what);
}

extern "C" __declspec(dllexport) int ChiralMod_Load(const ChiralApi* a, ChMod me) {
    if (!CHIRAL_HAS(a, notify)) return 0;
    api = a; self = me;
    ChBind b = { sizeof(b) };
    b.id = "hello"; b.when = CHIRAL_WHEN_ALWAYS;
    b.pad = CHIRAL_BTN_L1 | CHIRAL_BTN_R1;
    b.keys[0] = 0x1D; b.keys[1] = 0x25;   // Left Ctrl, K
    return api->bind(self, &b, Hello, nullptr) != 0;
}
