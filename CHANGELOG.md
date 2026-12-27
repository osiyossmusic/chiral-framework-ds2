# Changelog

## 1.0.0

First public release. Tested with Death Stranding 2: On the Beach (PC, Steam) 1.10.89.0.

**For players**
- One place for the mods made with Chiral: `Chiral\Mods`, one folder each.
- Every shortcut in one file, `Chiral\Binds.ini`, for PlayStation and Xbox controllers, keyboard and mouse.
- `Chiral\Report.txt`: one short file to paste when something fails.
- If a mod's menu keeps the controls, hold Options + Create (Menu + View), or Esc, for 3 seconds.
- After a game update, Chiral looks for every function again. If one is missing, only what depends on it turns off, and the log says so. A big update may need a new version of Chiral.

**For mod authors**
- Mods in Lua, reloaded while the game runs with `DevMode = on`, or in C++ with one header.
- Game states, input, shortcuts, notices, timers, events, settings and data kept between sessions.
- Hooks that several mods can share, and signatures of your own.
- Enemies, animals and machines, hits, deaths, saves, loads, weather, orders and cargo.
- Camera, ground, texts on screen, the game's sounds and messages between mods.
- Online information, read only.
- Characters that walk and run where your mod says: two models for now, without collision or AI.
- Experimental: every attack as it starts, the place of each bone and the scanner's icon over an enemy.

**Known limits**
- Physical Xbox controllers are not tested yet. A DualShock 4 presented as an Xbox 360 controller works.
- Attacks are tested with machines, not yet with human enemies.
- The rest is in [Limits today](docs/guide.md#limits-today).
