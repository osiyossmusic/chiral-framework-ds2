# Chiral Framework guide

Chiral Framework is a base for Death Stranding 2 mods on PC. On its own it changes nothing in the game. Tested with game version 1.10.89.0.

## Players

### Install
1. Close the game.
2. Copy `Chiral.asi` and the `Chiral` folder next to `DS2.exe`.
3. Chiral is started by the Ultimate ASI Loader. If you already have it (under any name), keep yours. If not, also copy the `d3d12.dll` from the `ASI Loader` folder.
4. Mods made for Chiral go in `Chiral\Mods`, one folder each. Some mods are a single `.asi` file and go next to `DS2.exe`.

### Remove
Delete `Chiral.asi` and the `Chiral` folder. Mods that need Chiral will stop working. Nothing of the game is modified on disk.

### Files in the Chiral folder
| File | What it is |
|---|---|
| `Chiral.ini` | Settings of Chiral. Delete it to get the defaults back. |
| `Mods.txt` | Turn a mod off: `ModId = off`. |
| `Binds.ini` | The shortcuts of every mod. Change them here, for example `open = pad L1+DpadUp, key LeftCtrl+K`. `off` disables one. |
| `Mods\<mod>\config.ini` | Settings of that mod. |
| `Data\<mod>.dat` | What a mod keeps between sessions. Delete it to make that mod forget. |
| `Report.txt` | A short summary: versions, mods, what is off and the last warnings. Paste it when you ask for help. Chiral puts no personal data in it. |
| `Chiral.log` | What happened in the last session. Send it when you report a problem. If you have opened the game again since then, send `Chiral-previous.log`; the ones before are `Chiral-previous-2.log` and `-3`. |

### If something goes wrong
- **After a game update:** Chiral looks for each function again. If one is missing, only what depends on it turns off, and `Chiral.log` says so. Mods may need an update.
- **The controls do not answer while a mod's menu is open:** hold Options + Create (Menu + View), or Esc, for 3 seconds. The game gets them back.
- **Something else:** in `Chiral.ini`, turn off `InputHide`, `Teleport`, `Events`, `Hooks`, `Sounds`, `Hits`, `Actors`, `Enemies`, `Weather`, `Cargo`, `Rays`, `Camera`, `Texts` and `Data` one by one. Without `InputHide`, mods get no mouse wheel and the game also sees the buttons of their shortcuts.
- **"That stays off this time":** the game closed within seconds of Chiral installing something, so Chiral skips it for one session. It also happens if you close the game at that very moment. The next start is normal.

## Mod authors

### Your first mod in ten minutes
1. Install Chiral (see above), start the game once and close it: that creates `Chiral.ini`. Create the folder `Chiral\Mods` if it is not there.
2. Download the SDK (the other file of the same page). Copy its folder `examples\HelloHotkeyLua` to `<game>\Chiral\Mods\MyMod`.
3. In `mod.ini`, change `id`, `name` and `author`.
4. In `<game>\Chiral\Chiral.ini`, set `DevMode = on`.
5. Start the game, load a save and press Left Ctrl + L, or L1 + D-pad up. (If you also have the example itself installed, both answer: turn it off in `Mods.txt`.) A line appears over the game.
6. Open `main.lua` with any text editor, change a text and save. It reloads by itself, without closing the game.
7. When you finish, set `DevMode = off`: while it is on, the log is much longer and also notes the controller buttons, mouse buttons and some special keys you press in the game, never letters or numbers.
8. If something does not work, look at the end of `Chiral\Chiral.log`: it says the file, the line and why.

**In C++:** copy the folder `examples\HelloHotkey` next to the other examples of the SDK, so that it finds `include\chiral.h`, and change `mod.ini` and `main.cpp`. Run its `build.bat` (it needs Visual Studio 2022 or its Build Tools, with "Desktop development with C++"). Then copy `mod.ini` and `main.dll` to `<game>\Chiral\Mods\MyMod`. With the game open the `.dll` cannot be replaced: close it first.

### What to know first
A mod can be written in Lua ([lua.md](lua.md)) or in C++ (any language that can call C). The contract is `chiral.h`: every function is explained there. The examples are the best start:

| Example | Language | Shows |
|---|---|---|
| `HelloHotkeyLua` | Lua | shortcut, states, notice, timer, settings |
| `HelloHotkey` | C++ | the same as a native mod, without the settings |
| `PhotoCounter` | C++ | a signature of its own, a shared hook, data kept between sessions |
| `LooseAsi` | C++ | a single `.asi` that uses Chiral |
| `CompanionDemo` | Lua | a character that walks with Sam with her name over her head, who is around, enemies, hits, weather, orders, cargo, sounds, messages |
| `ModalDemo` | Lua | a menu that holds the controls, hidden buttons, wheel, events, moving Sam |

### A mod folder
```
Chiral\Mods\MyMod\
  mod.ini          required
  main.lua         and / or
  main.dll         64 bits, built with /MT, exports ChiralMod_Load
  signatures.ini   optional: the places of the game this mod needs
```
```ini
; mod.ini
id = MyMod
name = My Mod
version = 1.0.0
author = You
requires_chiral = 1.0
requires_game = 1.10.89.0
```
`id` and `version` are required. Both `requires_` lines are optional and mean "this version or newer". Versions are numbers separated by dots.

`id` uses letters, digits, `_` and `-`, and never changes: settings and shortcuts are stored under it.

A single `.asi` can also use Chiral. From a thread of yours, never in `DllMain`:
```cpp
#define CHIRAL_LOOSE_ASI
#include "chiral.h"
ChMod self; const ChiralApi* api = Chiral_Find("MyMod", &self, 60000);   // waits up to a minute; NULL = no Chiral
```

### Your own signatures
The game's code moves with every update. Instead of a fixed address, describe the bytes around the place and Chiral finds it, before your mod loads. One line each in `signatures.ini`:
```ini
# Name = kind ; what to look for ; options
Photo.Taken  = code ; 48 89 5c 24 08 57 48 83 ec 20 48 8b 05 ?? ?? ?? ?? 48 8d 54 24 38 48 8b f9 c6 44 24 38 2a 48 8b 18 48 8d 8b c0 19 00 00 e8 ?? ?? ?? ?? 83 f8 ff 74 13 48 98 48 8d 0c 40 48 8b 83 c0 19 00 00 48 8b 14 c8 eb 02 33 d2 80 7a 7d 00 74 ; rva=0x158EF80
Some.Global  = rip ; 48 8b 0d ?? ?? ?? ?? 48 8d 55 d0 4d 89 7b c8 48 89 7c 24 30 ; at=3
Some.Class   = class ; .?AVDSPlayerEntity@@
```
| Kind | Gives |
|---|---|
| `code` | the address where the pattern starts. |
| `rip` | the address an instruction points to, usually a global variable. `at` = position in the pattern of the 4 bytes with the distance. `extra` = bytes of the instruction after those 4, if any. |
| `class` | the table of virtual functions of a class, by its RTTI name. A class with several bases has several tables: `sub` = the byte offset of that base inside the object (0 = the main one). |

- **Pattern:** bytes in hexadecimal, `??` for the ones that change (distances and addresses). At least 6 fixed bytes; 20 to 40 is usual, more if the game has similar functions. It must appear only once in the game: if not, the signature is off and the log says so.
- **`rva`** (only `code`) is optional: where it was when you wrote it, from the start of `DS2.exe`. It helps when another mod has already changed that code.
- **Use:** `api->sig_resolve("MyMod:Photo.Taken")`, or that name as the `target` of a hook. In Lua, `chiral.sig_resolve("Photo.Taken")`. It answers 0 (nil in Lua) if it was not found: check it.
- **Names** have no spaces, `:` or `/`. Up to 200 per mod.
- **Fixing a mod after a game update** without its author: a file in `Chiral\Signatures\user\` with the full name, such as `MyMod:Photo.Taken = code ; ...`, wins.

The game also names thousands of its functions itself: `api->symbol("Group/Function")`. They are ready some seconds after the start, usually later than `ChiralMod_Load`: wait until `feature("symbols")` is 1. For a hook, a signature is better. The `reference` folder of the SDK lists them, and also the classes of the game with their fields.

### Which thread, and how often
| What | Where | How often |
|---|---|---|
| `log`, `run`, `timer`, `bind`, `on_...`, `cancel`, `send`, `notify`, `config_...`, `publish`, `lookup` | any thread | when you want |
| `state_flags`, `sam_position`, `input_state`, `key_state` | any thread | every frame |
| `camera`, `world_to_screen`, `sam_info`, `data_get`, `data_set`, `mods_list`, `text_set` | any thread | every frame, for a few |
| `entity_info`, `actor_state`, `actor_place`, `actor_walk_to`, `ray`, `ground` | the game's | every frame, for a few |
| `actor_create`, `actor_play`, `actor_show`, `sound_play`, `sound_stop`, `sam_teleport` | the game's | when something happens |
| `entity_bones`, `actor_bones` | the game's | every frame, for a few |
| `enemy_mark` | the game's | when something happens |
| `entities_near`, `structures_near`, `enemy_info`, `world_info`, `orders_list`, `cargo_near` | the game's | once or twice per second |

**Places** are in meters and `z` is the height. **Turns** are in radians: 0 looks towards +x, and pi/2 towards +y.

### Stable and experimental
What is in `chiral.h` never changes or goes away. These parts are **experimental**: they stay, but what they read can be wrong in some case, and they can be off after a game update. Check `feature()`, and do not let your mod depend only on them: the health of anyone but Sam, `CHIRAL_ENT_DOWN`, `CHIRAL_ENT_ASLEEP` and `FELL`, hits (above all who and with what), `enemy_info`, weather, the threat, orders, cargo, `sam_info`, the camera, `ray` and `ground`, texts over places and characters, `CHIRAL_ENT_SAME_UUID`, attacks, bones, `enemy_mark`, the speed of the world and characters.

### Rules worth knowing
- **Check before using.** `CHIRAL_HAS(api, function)` says whether the installed Chiral has a function; `feature("name")` says whether it works in this game version.
- **The game's thread.** `on_frame`, `on_input`, `on_event`, `bind`, `run` and `timer` call you there. Never wait or read files there. `sam_teleport` only works there.
- **Order in each frame:** input, shortcuts, `run`, timers, then `on_frame` by priority.
- **If your function crashes,** Chiral stops calling that function, writes it to the log and the rest goes on. Your own hooks keep running with whatever values they had: if a crash could leave the game in a bad state (Sam hidden, damage off), catch it yourself first and clean up.
- **Never keep `sam_entity()`** between frames. Ask again, or listen to `CHIRAL_EV_SAM`.

### Holding the controls for a menu (C++)
```cpp
if (!(api->input_cover() & CHIRAL_COVER_SONY)) { /* the game is not read through Chiral yet: open it anyway, but the pad also moves the game */ }
ChHandle block = api->input_block(self, CHIRAL_BLOCK_PAD | CHIRAL_BLOCK_KEYS | CHIRAL_BLOCK_MOUSE, 0);
// on every frame while the menu is on screen:
if (!api->input_keep(self, block)) CloseMenu();   // the player took the controls back
// when it closes:
api->cancel(self, block);
```

### Hooking a function of the game (C++)
```cpp
typedef void (__fastcall* Fn)(void*, float);
static Fn original;                                   // one variable per hook
static void __fastcall Mine(void* a, float b) { original(a, b); }   // always call through the variable

ChHook h = { sizeof(h) };
h.target = "MyMod:Some.Signature";                    // from your signatures.ini (or use h.address)
h.detour = (void*)Mine; h.original = (void**)&original;
int error; ChHandle hook = api->hook_install(self, &h, &error);
```
Several mods can hook the same function this way and none breaks another. Install hooks in `ChiralMod_Load`, not while playing. Some places are refused (`CHIRAL_HOOK_PROTECTED`): other mods check that code byte by byte. Chiral cannot catch a crash inside your detour. The arguments must be exactly those of the original. `PhotoCounter` is a complete example.

### People, enemies, weather, orders and cargo: only looking
- **Who is around:** `entities_near` and `entity_info`. **Keep the `id`, not the pointer:** the pointer is only for this frame.
- **Enemies:** `enemy_info` tells how alert it is and the point it attacks. The game keeps a point, not a target. Chiral does not change who they attack.
- **Events:** `CHIRAL_EV_ENTITY`, `CHIRAL_EV_HEALTH`, `CHIRAL_EV_HIT` and `CHIRAL_EV_SAVE`, with `on_event`. Nobody listening, no cost. Ask `entities_near` once for those already there: `APPEARED` can have been told before you started to listen. To know what a hit took, compare `health_before` with `entity.health`: what the game asks for is often another number. For who did it, look at `CHIRAL_HIT_BY_SAM` first: Sam's id is 0, the same as "not known".
- **Attacks:** `CHIRAL_EV_ATTACK` tells every shot, explosion and blow when it starts, whether it hits or not: who, with what, from where, where to, and what this type of attack would do to Sam if it reached him (`reaction`; it does not mean it did). `CHIRAL_EV_HIT` brings an `attack` too, with what is known there: its type, and often the point, the direction and the part of the body, but not if it was a shot, an explosion or a blow (`kind` is 0). Some things to know:
  - An attack has no target. To know if a shot goes at Sam, see how close its line (`pos` and `dir`) passes to him, or wait for a hit with `CHIRAL_HIT_ON_SAM`.
  - Each bullet is one attack. All the ones the game does are told, near Sam or not.
  - A blow is told once, although it lasts many frames. Aiming at somebody is not an attack. An explosion can have several: the shock wave is one of them and does no damage (look at `reaction`). Smoke and gas are attacks too, with `CHIRAL_REACTION_NONE`.
  - Up to 64 are told in each frame. The rest are lost, and the log says how many with `DevMode = on`.
  - Missiles that fly by themselves are told when they explode, not when they leave.
  - Ask for it when your mod loads, not in the middle of a fight: the first time, putting its hooks stops the game for about 0.15 s. Asked early, that happens as the loading ends.
  - `attacker` 0 is Sam (`CHIRAL_ATTACK_BY_SAM`), or nobody: fire without a body behind it, like the support fire of the ship (type 566). In a story fight that can be most of the shots.
  - `part` is the game's own number, with no names yet. It comes with bullets and shots; for many blows it is -1.
  - It only tells. Chiral does not stop or change an attack.
- **Bones:** `entity_bones` and `actor_bones` give where each bone is now: to put a text over a head, or to know how a machine stands. Look at the names once (each kind of body has its own) and keep the number of the one you want: a `max` above it is enough afterwards. They can be missing far from Sam. Heads seen so far: `MTP_Head_a` (Sam, the characters of the mods and `mech_soldier`), `JNT_C_B_020_Head` (`baggage_dog`) and `JNT_C_B_008_Head` (`deng`).
- **The scanner's icon:** `enemy_mark` puts it over an enemy, as if Sam had scanned it. 0 means that the game does not take it now: too far, dead, or kept nearby but not in the world yet. Ask again later, not in every frame.
- **Slow motion:** `world_info` gives `speed`: below 1, the game goes slower (0.05 with the weapon wheel open, for example). Multiply your own movements by it.
- **Orders:** the game keeps hundreds of inner orders as active. The ones the player sees have a number in `display`.
- **World:** `world_info` (weather and time), `orders_list` and `cargo_near` (`with_sam` tells what is on Sam, `CHIRAL_CARGO_ON_SAM`, from what is on the floating carrier tied to him, `CHIRAL_CARGO_TOWED`). Hits below 0.5 to cargo and objects are wear and are not told, and touches of the same blow that take nothing are told once. A hit that has taken nothing yet is told up to 0.1 s later, because the game can take some frames to lower the health, so it can come after a later hit that took something; aiming at somebody is not a hit. The amount asked is often 0, for bullets too: the loss is `health_before` minus the entity's health. A machine with no health left has `CHIRAL_ENT_DEAD` and tells `CHIRAL_DIED` once. A person knocked down is `CHIRAL_EV_HEALTH` with `CHIRAL_FELL`. With `CHIRAL_ENT_ASLEEP`, the game has put that machine or enemy aside: its health and its AI may not be there. `id`, `kind` and the rest are explained in `chiral.h`.
- **The same one on two PCs:** with `CHIRAL_ENT_SAME_UUID`, `uuid` comes from the place where it appears, so it should be the same on every PC with the same version of the game. `id` is not.
- With the session online, some cargo may come from other players. Chiral does not tell which, and gives no names.

### Characters
`actor_create` puts a character in the world: a body without AI that your mod sends somewhere (`actor_walk_to`), puts in a place (`actor_place`), animates (`actor_play`) and removes (`cancel`).
- **Its life:** `LOADING` (the model), `PLACING`, `READY` (now you can move it) and `REMOVED`. Chiral removes it by itself in cutscenes, loading, the ship and story moments. Then `cancel` it, and create it again when Sam is free. It is never saved.
- **The first time,** the game can stop for some seconds (9 have been seen) while it prepares the model: tell the player with `notify` half a second before. Later there is still a short hitch each time, about 50 ms. The model stays loaded until the game closes, also after `cancel`: do not create characters that you will not use.
- **If a loading screen never ends** with a mod that creates characters, set `Actors = off` in `Chiral.ini`, start the game again and report it.
- **Walking:** `actor_walk_to` picks the speed, walks or runs with the game's own animations, keeps it on the ground and stops it at walls. It goes in a straight line: it does not look for a way around, except for Sam and the floating carrier tied to him: it stops next to them, which also counts as arrived, and steps aside if they come at it (`CHIRAL_WALK_THROUGH` turns that off). It has no collision, so Sam can still run through it. If the way is blocked, it makes no progress for 3 seconds (1 m, when more than 2 m away), or it is more than 40 m away, it appears there and that also counts as arrived; with `CHIRAL_WALK_NO_SNAP` it stays and is told as blocked. To follow somebody, ask again a few times per second. `CHIRAL_EV_ACTOR` tells when it is ready, arrives, is blocked or is removed.
- **Feeling attacks:** the attacks of the game go through a character. With `CHIRAL_ACTOR_FEELS_ATTACKS` in `ChActor.flags`, your mod gets `CHIRAL_STRUCK` when one reaches its body, with the point and the direction. It is worked out by Chiral from the attack and the place of the character, so it is close, not exact: a bullet can take a few frames, and what is behind a wall does not count (with `Rays = off` in `Chiral.ini`, walls stop nothing). Its body counts from 0.3 to 1.5 m above its feet: a shot at the head is not felt. Sam's own attacks strike it too (`CHIRAL_ATTACK_BY_SAM`), and so do shock waves, smoke and gas: look at `reaction`. These models have no falling animation. It takes no damage and does not react by itself: that is up to your mod. Enemies do not look for it.
- **Seen in the game so far, for what is new here:** attacks, hits with their attack and the scanner's icon with machines (`mech_soldier`, `deng`, `baggage_dog`, and the icon on a `drone` too); `CHIRAL_STRUCK` with Sam's own shots, blows and explosions. Not seen yet: an enemy's attack reaching a character, and these with human enemies (`bandit`). They use the same path: please report.
- **Answers:** `actor_walk_to`, `actor_place`, `actor_play` and `actor_show` give `CHIRAL_ACTOR_OK` or a negative reason. Compare: `if (r == CHIRAL_ACTOR_OK)`.
- **Limits:** 4 for each mod and 8 in all (the player can lower it with `MaxActors`), not more than 60 m from Sam when you ask for something. It has no collision. `actor_place` uses the height you give: `ground` finds it.

| Model | Animations |
|---|---|
| `tomorrow` (dress), `tomorrow_hooded` (jacket) | 0 = idle, 1 to 4 = gestures |


- Clothes cannot be changed on one that exists; other clothes are another model.
- For a co-op mod: it can stand for the other player. The network part is yours; Chiral never sends anything.

### Camera, ground, walls and texts
- **`camera` and `world_to_screen`:** where the player looks, and where a place is seen. Places on the screen go from 0, 0 (top left) to 1, 1.
- **`ray` and `ground`:** what is in the way, and the height of the ground. 64 per frame for each mod, up to 200 m. They only see what the game has loaded near Sam.
- **`text_set`:** up to 16 texts of your mod that stay (64 among all mods, and only 8 of them over places or characters): at a point of the screen, in a corner, over a place or over a character. The same number again changes it; NULL removes it. For something that only passes, `notify`.

### Data of your own
`data_set` and `data_get` keep any bytes under a key, in `Chiral\Data`. Chiral writes them on its own thread, one or two seconds later. It does not follow the saved games of the player. For what the player should be able to change, use `config_...`.

### Finding a signature
1. Open `DS2.exe` in a disassembler (Ghidra is free) and go to the function: `reference\functions.txt` of the SDK gives many by name.
2. Copy the first 24 to 40 bytes. Put `??` where an instruction carries a distance or an address: the 4 bytes after `e8`, `e9`, `48 8b 05`, `48 8d 0d` and similar.
3. Write it in `signatures.ini` with `DevMode = on` and start the game: `Chiral.log` says where it was found, or that it appears more than once. In that case, make it longer.

### Sounds
`sound_play(self, "name", pos)` plays a sound of the game. `reference\sounds.txt` of the SDK lists the names. It answers 0 if that sound is not loaded now: many are only in some places. One with a place stays there, it does not follow anything; a mod has 31 places at once, and one more takes the oldest. Names ending in `_lp` repeat until `sound_stop`; `sound_stop(self, 0, 0)` stops all of your mod.

### Talking to other mods
`send` and `on_message` work between C++ and Lua mods. Tell others what your mod does, and they can add to it without touching your code:
```cpp
static void OnMsg(const ChMessage* m, void*) {          // in the game's thread
    double p[3];
    if (m->type != CHIRAL_MSG_NUMBERS || m->data_size != sizeof(p)) return;   // another mod wrote it: check it
    memcpy(p, m->data, sizeof(p));                      // m->data is only valid here
}
api->on_message(self, "my-mod.jumped", OnMsg, NULL);
double at[3] = { x, y, z };
api->send(self, NULL, "my-mod.jumped", CHIRAL_MSG_NUMBERS, at, sizeof(at));   // NULL = to everyone
```
Topics start with the id of the mod that owns them. A reply goes out in the next frame.

### Online: only looking
`online_state()` tells if the game is logged in, `structures_near()` lists the structures around a place and who built them (the game's world, this player or another player), and `on_event` with `CHIRAL_EV_ONLINE` or `CHIRAL_EV_STRUCTURE` tells the changes.
```cpp
ChStructure s[32]; double p[3];
if (api->sam_position(p)) { int n = api->structures_near(self, p, 200, 1u << CHIRAL_ORIGIN_OTHER_PLAYER, s, 32); /* n can be more than 32; -1 = not now */ }
```
Chiral sends nothing, changes nothing online and does not tell who the other players are. Please do not use it to send or fake likes, structures or deliveries: it hurts other players and can put accounts at risk.

### Limits today
- Pads that are neither Sony nor Xbox type (or emulated as one) are not read.
- Sticks and mouse movement can only be held with `input_block`, not hidden one by one.
- There are no functions yet to create enemies, cargo or vehicles, to tell enemies what to do, to change the clothes of a character or make it fight, to draw your own windows (only texts and notices), to replace files of the game or to keep data inside a saved game. With hooks and addresses a C++ mod can do part of it on its own.
- Lua mods can read the game's memory, but not write it, call its functions or hook them. Mods are never unloaded while the game runs; Lua mods can be reloaded.
