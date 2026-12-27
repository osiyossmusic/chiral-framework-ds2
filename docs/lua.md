# Lua mods

A Lua mod is a folder in `Chiral\Mods` with `mod.ini` and `main.lua`. Chiral runs `main.lua` once when the game is ready. Everything goes through the global table `chiral`. Lua 5.4.

A wrong argument (a name that does not exist, a number out of range) is an error, written in `Chiral.log`: use `pcall` if it comes from outside. Something that is not possible now answers nil or false.

Set `DevMode = on` in `Chiral.ini` and the mod reloads each time you save a file.

```lua
chiral.bind("hello", "pad L1+DpadUp, key LeftCtrl+L", function() chiral.notify("Hello!") end)
```

## What is available
- Lua's `string`, `table`, `math`, `utf8`, `coroutine`, `print` (goes to `Chiral.log`) and `require` (files of your own folder: `require("lib.util")`).
- Not available: `io`, `os`, `package`, `debug`.
- `chiral.version` is the version of Chiral, and `chiral.mod` has the `id`, `name` and `version` of your mod.
- Limits: 64 MB of memory per mod; 200 lines per second in `Chiral.log`; each call, about 5 million instructions or 3 seconds; `main.lua`, 100 million or 10 seconds. An endless loop stops your mod, not the game. A function that fails 5 times in a row stops the mod.

## Functions

**General**
| Function | Result |
|---|---|
| `game_version()` | text |
| `feature(name)` | true if that part works in this game version: `"frame"`, `"states"`, `"sam"`, `"input"`, `"hide"`, `"events"`, `"teleport"`, `"messages"`, `"sounds"`, `"entities"`, `"health"`, `"hits"`, `"enemies"`, `"weather"`, `"orders"`, `"cargo"`, `"saves"`, `"actors"`, `"walk"`, `"camera"`, `"rays"`, `"texts"`, `"load"`, `"data"`, `"attacks"`, `"bones"`, `"marks"`... (see `chiral.h`) |
| `requires(id, version)` | true if `"Chiral"`, `"DS2"` (the game) or that mod is that version or newer. If not, the log says what to update. Mods load in the order of `Mods.txt`; a Lua mod counts even if its `main.lua` has not run yet |
| `mod_version(id)` | text, or nil |
| `log(...)`, `log_warn(...)`, `log_error(...)`, `log_debug(...)` | writes to `Chiral.log` |
| `notify(text, seconds)` | a line over the game, 1 to 10 seconds. A new one replaces the previous one of your mod |
| `mods()` | the mods that use Chiral. Each one: `id`, `name`, `version`, `state` (`"running"`, `"loading"`, `"stopped"`), `lua` |
| `time()`, `frame()` | seconds and frame number |
| `game_focused()` | true if the game window is in front |

**When things run.** Each returns a number for `cancel(number)`.
| Function | Runs |
|---|---|
| `on_frame(fn, priority)` | `fn(dt, time, number)` every frame |
| `run(fn)` | once, in the next frame |
| `timer(delay_ms, every_ms, fn)` | after the delay, and then every `every_ms` (0 = once) |
| `on("state", fn)` | `fn(flags, flags_before)` |
| `on("sam_spawn", fn)` | `fn(exists)`: there is a new Sam, or none |
| `on("sam_teleported", fn)` | `fn(x0, y0, z0, x, y, z, by)`; `by` = mod id, or nil for the game |
| `on("online", fn)` | `fn(on)`: true, false, or nil if unknown |
| `on("structure", fn)` | `fn(s)`: a structure of another player appeared on the map after it loaded, near or far. `s` as in `structures()` |
| `on("unload", fn)` | before a reload |

**Game state**
| Function | Result |
|---|---|
| `state(name, ...)` | true if any of them is on |
| `state_flags()` | all of them as a number (0 = none: the backpack, a hot spring, choosing gear... are not `playing` either): `flags & chiral.ST.PAUSED ~= 0`. The names in `chiral.ST` are those below, in capitals |
| `state_raw(n)` | the game's own values, one bit each, or nil. `n`: `chiral.RAW.STATES_LOW`, `STATES_HIGH` or `SCREEN` |

Names: `playing`, `paused`, `system_pause`, `ring_terminal`, `delivery_terminal`, `weapon_wheel`, `order_summary`, `sign`, `cutscene`, `photo_mode`, `loading`, `fast_travel`, `zone_change`, `ship`, `ship_entrance`, `heartman_room`, `fainted`, `dead`, `game_over`, `credits`, `memory`, `mounted`, `no_vehicles`, `boss_battle`, `higgs_duel`, `modal` (a mod's menu is open).

**Sam**
| Function | Result |
|---|---|
| `sam_exists()` | true or false |
| `sam_position()` | x, y, z, or nil |
| `sam_action()` | number, or nil |
| `sam_info()` | `weight` and `max_weight` (what he carries and can carry), `battery` and `max_battery`; each pair only when it is known. nil if none is |
| `sam_teleport(x, y, z, yaw, any_distance, ground)` | true, or false and why. On foot, while playing, once per second. `yaw` in radians or nil. More than 200 m needs `any_distance = true`. With `ground = true` he lands on the ground nearest below that place, and it fails if there is none |

**Online (read only)**
| Function | Result |
|---|---|
| `online()` | true if the game is logged in to its online service, false if not, nil if unknown |
| `structures(radius, origin)` | a list of the structures around Sam, nearest first (up to 256), and how many there are; nil if the map is not ready. `origin`: `"world"`, `"player"` (built by this player), `"other_player"`, or nil for all |

Each structure: `id`, `kind` (`"zipline"`, `"bridge"`, `"ladder"`...: the names of `CHIRAL_STRUCTURE_` in `chiral.h`, in small letters), `origin`, `level`, `x`, `y`, `z`, `distance`. Call it once per second at most, not on every frame. Chiral sends nothing online and does not tell who the other players are.

**Reading the game (only reading)**
| Function | Result |
|---|---|
| `sig_resolve(name)` | address of a signature of your `signatures.ini` (or of Chiral, or `"OtherMod:Name"`), or nil |
| `symbol("Group/Function")` | address of something the game names itself, or nil. Ready when `feature("symbols")` is true, a little after the start |
| `game_base()`, `sam_entity()` | where `DS2.exe` is; the object of Sam, or nil. Never keep `sam_entity()` between frames |
| `read(address, type)` | the value, or nil if it cannot be read. `type`: `"u8" "i8" "u16" "i16" "u32" "i32" "i64" "f32" "f64"`, or `"ptr"` (an address; nil if it is empty) |
| `read_text(address, max)` | text up to the first zero, 256 bytes at most if you do not say `max` (up to 4096) |

```lua
local sam = chiral.sam_entity()                 -- Entity: +0xE8 is its position (see the reference folder of the SDK)
local x = sam and chiral.read(sam + 0xE8, "f64")
```
A wrong address gives nil or a meaningless number, never a crash. To read a chain: `local a = chiral.read(p, "ptr"); local b = a and chiral.read(a + 0x48, "ptr")`. How to write `signatures.ini` is in [guide.md](guide.md).

**Between mods**
| Function | Result |
|---|---|
| `publish(name, value)` | shares a number, a text or true/false. Again to change it; nil removes it |
| `lookup("ModId/name")` | the value another Lua mod shares now, or nil. If a C++ mod shares it, its address |
| `send(id, topic, text)` or `send(id, topic, number, ...)` | sends a message to that mod, in Lua or C++ (`nil` = to every other mod). It arrives in the next frame. True if it was queued |
| `on_message(topic, fn)` | `fn(from, topic, ...)` for each message with that topic (`nil` = all). The rest is the text, or the numbers. Returns a number for `cancel` |

`publish` is for values others look at when they want; `send` is for things that happen. Start your topics with your mod's id, such as `"my-mod.jumped"`, and write them in your description so others can use them.

**The world, only looking**
| Function | Result |
|---|---|
| `entities(radius, kinds)` | who is around Sam, nearest first, and how many there are (the list holds up to 256). Without `kinds`: people, creatures and machines. `kinds` is a name or a list of names, such as `{ "bandit", "drone" }` |
| `entity(id)` | the same one again, or nil if it is gone. `entity(0)` is Sam. Keep the `id`, never the table |
| `enemy(id)` | `alert` (`"calm"`, `"caution"`, `"wary"`, `"evasion"`, `"combat"`), `at_sam`, and `aim_x`, `aim_y`, `aim_z` if it is attacking a point. nil if it has no AI that Chiral can read (BTs, for now) |
| `sam_health()` | health and its maximum |
| `world()` | `weather` (`"clear"`, `"cloudy"`, `"rain"`, `"storm"`), `rain` (0 to 1), `aurora`, `sandstorm`, `hour` (0 to 24), `day`, `threat`: `"none"`, `"bt_notice"` (BTs near), `"bt_danger"`, `"catcher"`, `"people"` (enemies looking for Sam or fighting), `"other"` (machines, for example). It is what the music of the game says: not which enemy. `speed`: how fast the world goes, 1 = normal, less = a slow motion |
| `bones(id)` | a list with where each bone of its body is now (`0` = Sam): `name`, `parent` (its place in the list, or nil), `x`, `y`, `z`. nil if they cannot be read: far away, or another kind of body |
| `bone(id, name)` | `x, y, z` of only that one, or nil. The name must be exactly as `bones` gives it, and each kind of body has its own. Cheaper than the whole list |
| `enemy_mark(id)` | puts the scanner's icon over an enemy, as if Sam had scanned it (`bandit`, `mech_soldier`, `deng`, `drone` and `baggage_dog`). true = it has it, false = the game does not take it now (too far, dead, or not in the world yet: ask again later), nil = off, not while playing, or more than 16 in this frame |
| `orders(state)` | the orders in that state: `"active"` (the default), `"available"`, `"delivery"`, `"done"`, `"failed"`, `"hidden"` or `"all"` (all but the hidden ones). The game keeps hundreds of inner orders as active: the ones the player sees have `display`. Each one: `number`, `display`, `state`, `type`, `category`, `uuid` |
| `cargo(radius)` | the cargo around Sam; without `radius`, only what goes with Sam: on him (`with_sam`) and on the floating carrier tied to him (`towed`). Each one: `id`, `x`, `y`, `z`, `distance`, `weight`, `container` and `contents` (condition, 0 to 1), `order`, `where` (`"sam"`, `"backpack"`, `"ground"`, `"carrier"`, `"motorbike"`, `"truck"`, `"none"`, `"other"`), `carrier` (the same, as the game's number), `with_sam` (on his back, in his hands or worn: their weights add up to `sam_info().weight`), `towed` |

An entity has `id`, `kind`, `team` (`"enemy"`, `"friend"`, `"wildlife"`, `"player"`, `"other"`, `"none"`), `faction`, `x`, `y`, `z`, `distance`, `yaw`, `dead`, `down`, `asleep` (the game has put it aside to save work, not a person who sleeps: its health and its AI may not be there until it wakes up), `uuid`, `same_uuid`, and `health` and `health_max` when they are known. They all answer nil when it is not possible now. Do not call them on every frame: once or twice per second is plenty (`entity(id)`, for a few, can be on every frame).

Names of `kind` that are there without asking: `bandit`, `catcher`, `gazer`, `jellyfish`, `capturable_animal`, `higgs`, `mech_soldier`, `deng`, `drone`, `baggage_dog`, `mech_bike`, `mech_octopus`, `chiral_creature_rat`, `chiral_creature_snake`, `chiral_creature_spider`, `chiral_creature_bat`, `hunter`, `capsule_catcher`, `neil`, `support_hunter`, `red_samurai`, `chiral_creature_gold_rat`, `rescued_npc`. The others: `player`, `bandit_cp`, `baggage`, `ladder`, `bridge`, `field_rope`, `trace_point`, `signboard`, `vehicle_motorbike`, `vehicle_truck`, `vehicle_speed_car`, `vehicle_coffin`, `baggage_system_warehouse`, `fixed_gun`, `collectible`, `mission_delivered_storage`, `baggage_system_terminal_shelf`, `private_room_storage`, `area_change_storage`, `player_backup`, `shell_launcher`, `catcher_dummy`, `construction`, `ghost_mech_cp`, `weapon`, `throwable`, `hologram`, `monorail`, `ew_mine`, `backpack`, `octopus_mech_tar_wall`, `magellan`, `gods_hand`, `gimmick`, `annihilation_strand_marker`, `firing_target`, `smoke`, `dps_measurer`, `catcher_floating_rock`, `disable_bulletmark_entity`, `odradek_body`. `gazer` and `catcher` are BTs.

**Experimental:** health of anyone but Sam, `down`, `asleep`, hits, `enemy`, weather, `threat`, orders, cargo, `sam_info`, the camera, `ray` and `ground`, texts over places and characters, `same_uuid`, attacks, bones, `enemy_mark`, the speed of the world and characters. They stay, but what they read can be wrong in some case.

| `on(...)` | The function gets |
|---|---|
| `"entity"` | `"appeared"` or `"gone"`, and the entity. People, creatures and machines within 300 m. Ask `entities()` once for those already there |
| `"health"` | `"hurt"`, `"healed"`, `"fell"` or `"died"`, the entity, and its health before (nil if not known). `"fell"` is a person knocked down, never a machine. A destroyed machine tells `"died"` once, when its health gets to 0. It does not say who did it: remember the last `"hit"` on that `id` |
| `"hit"` | who was hit (an entity), and the hit: `attacker` (an id, nil = not known or Sam: see `by_sam`; the support fire of the ship comes with no attacker and with the ship's id as `weapon`), `attacker_kind`, `weapon`, `amount`, `health_before`, `mind_before`, `mind_after`, `on_sam`, `by_sam`, `head`, `blocked`, `critical`, `stealth`, `kill`, `non_lethal`. Damage from falling is not a hit: use `"health"`. Touches of the same blow that ask for nothing and take nothing are told once; each one that does damage is told. Aiming at somebody is not a hit. One that has taken nothing yet is told up to 0.1 s later, because the game can take some frames to lower the health, so it can come after a later hit that took something. `amount` is often 0, for bullets too: never use it as the damage. The loss is `health_before` minus the entity's health. Fists may take no health at all: to know that somebody was knocked down, use `"health"` with `"fell"`. Cargo and objects only count when the hit asks for 0.5 or more: less is wear, and the game sends it many times per second. When they are known, also `type`, `reaction`, `part` (the game's number of the part of the body), `point_x`, `point_y`, `point_z` (where it touched) and `dir_x`, `dir_y`, `dir_z` (where it pushes). It does not say if it was a shot, an explosion or a blow |
| `"attack"` | every shot, explosion and blow when it starts, whether it hits or not: `kind` (`"shot"`, `"blast"`, `"blow"`), `attacker`, `attacker_kind`, `weapon`, `by_sam` (no `attacker` and no `by_sam` = nobody: like the support fire of the ship), `type` (the game's number: `reference\attacks.txt` in the SDK has the names), `reaction` (what this type of attack would do to Sam if it reached him; it does not mean it did: `"none"`, `"flinch"`, `"small"`, `"shockwave"`, `"stagger"`, `"stagger_long"`, `"down"`, `"blown"`, `"blown_far"`, `"by_impact"`, `"blown_on_foot"`, `"other"`, or nil if it is not known), `x`, `y`, `z` (where it comes from, or its middle), and `dir_x`, `dir_y`, `dir_z` when it is known; a shot has `speed`; the others `radius` and `end_x`, `end_y`, `end_z`. It has no target: to know if a shot goes at Sam, see how close its line passes to him, or wait for `"hit"` with `on_sam`. Each bullet is one; a blow is told once. Up to 64 in each frame. In a fight there can be many: do little in it |
| `"order"` | the order, and the state it had before (nil = it was not there). Told within a second |
| `"actor"` | about characters of your mod: its number, `"ready"`, `"arrived"`, `"blocked"`, `"removed"` or `"struck"`, why it was removed, and the attack: `function(number, what, why, attack)`. With `"struck"`, `why` is nil and `attack` is as in `"attack"`, with `point_x`... and `dir_x`... |
| `"save"` | `"saved"`, `"save_failed"`, `"loaded"` or `"load_failed"` |

**Characters**
| Function | Result |
|---|---|
| `actor(model, x, y, z, yaw, untested, feels)` | puts a character there and returns its number, or nil and why not. Models: `"tomorrow"` (dress) and `"tomorrow_hooded"` (jacket). It is ready one or two seconds later. With `feels = true`, your mod gets `"struck"` when a shot, an explosion or a blow of the game reaches it: it takes no damage and does not react by itself, and enemies do not look for it. Its body counts from 0.3 to 1.5 m above its feet (a shot at the head is not felt), and Sam's attacks (`by_sam`), shock waves, smoke and gas strike it too: look at `reaction`. `untested` is only for trying models (nil) |
| `actor_state(number)` | `state` (`"loading"`, `"placing"`, `"ready"`, `"removed"`), `reason`, `x`, `y`, `z`, `yaw`, `animation`, `animations`, `visible`, `walk` (`"still"`, `"walking"`, `"arrived"`, `"blocked"`), `speed` |
| `actor_walk_to(number, x, y, z, yaw, speed, no_snap, through)` | it goes there on foot, in a straight line and on the ground, and turns to `yaw` at the end if you give it. `speed` is the most it can do, in meters per second (0.5 to 5.55; nil = what the distance needs). Ask again as often as you like to follow something. It goes around Sam and the floating carrier tied to him, stops next to them (that is `"arrived"` too), and steps aside if they come at it (`walk` says `"walking"` meanwhile); `through = true` turns that off. If it is far (40 m), the way is blocked, or it is more than 2 m away and has not moved 1 m in 3 seconds, it appears there, and that is `"arrived"` too; with `no_snap = true` it stays and tells `"blocked"` (if you keep asking, it tries again and tells `"blocked"` again every few seconds: move it yourself with `actor_place`) |
| `actor_place(number, x, y, z, yaw)` | puts it there at once |
| `actor_play(number, animation, loop)` | plays one of its animations, from 0 (idle) to `animations - 1`. Without `loop`, once, and then back to 0 |
| `actor_show(number, visible)` | hides it or shows it |
| `actor_bones(number)` | where each of its bones is now, as `bones(id)` |
| `cancel(number)` | removes it |

`actor_walk_to`, `actor_place`, `actor_play` and `actor_show` return true, or false and why.

It is a body without AI: it walks and runs where you say, but it has no collision, does not look for a way around things and does not fight. Not more than 60 m from Sam when you ask, up to 4 for each mod and 8 in all. Chiral removes it by itself in cutscenes, loading, the ship and story moments, and it is never saved: when its state is `"removed"`, call `cancel` and create it again when you want. The animations of `tomorrow`: 0 = idle, 1 to 4 = gestures. The first time the game can stop for some seconds. `CompanionDemo` is a complete example.

**Camera, ground and walls**
| Function | Result |
|---|---|
| `camera()` | `x`, `y`, `z`; `forward`, `right` and `up`, each with `x`, `y`, `z`; `fov_x` and `fov_y` in radians; `aspect`. nil when it is not known |
| `world_to_screen(x, y, z)` | where that point is seen: 0, 0 = top left, 1, 1 = bottom right. nil if it is not on the screen |
| `ground(x, y, z, up, down)` | the height of the ground there, looking from `up` meters above (2) to `down` meters below (50). false if there is none, nil if it cannot be asked now |
| `ray(x0, y0, z0, x1, y1, z1)` | what is in the way: `x`, `y`, `z`, `distance`, `normal`, `entity` (when it is one). false if nothing, nil if it cannot be asked now. Up to 200 m. It ignores Sam. It sees what stops a person walking, not what stops a bullet or the view. Outside the part of the world that is loaded it is false |

`ground` and `ray` share 64 questions per frame for each mod; after that they give nil.

**Texts that stay**
```lua
chiral.text(1, "Timer: 30", { corner = "top_right" })            -- 1 to 16: which one of yours
chiral.text(1, "Timer: 29")                                      -- the same place, another text
chiral.text(2, "Here", { world = { x, y, z }, max_distance = 80 })
chiral.text(3, "Ana", { actor = her, color = 0xF5B700 })
chiral.text(1)                                                   -- without a text, it goes away; chiral.text() removes all
```
Where: `x` and `y` (0 to 1), `corner` (`"top_left"`, `"top_right"`, `"bottom_left"`, `"bottom_right"`), `world` or `actor`. Also `color` (0xRRGGBB), `scale` (0.75 to 2), `height` (meters above the point), `max_distance` (50), `seconds` and `when` (as in shortcuts; without it, while playing or in a mod's menu). Up to 4 lines and 200 letters. It returns true, or false if there is no room: 64 texts among all mods, and only 8 of them over places or characters. They hide by themselves in photo mode, cutscenes and loading.

**Sounds of the game**
| Function | Result |
|---|---|
| `sound_play(name, x, y, z)` | plays it there, or where the player listens without `x, y, z`. Returns its number, or nil if it did not play. Names: `reference\sounds.txt` in the SDK |
| `sound_stop(number, fade_ms)` | stops one that your mod started; without number, all of them. Careful: `sound_play` gives nil when it could not play, and nil also means all of them |

Many sounds are loaded only in some places or moments: if it returns nil, it is not there now. The ones of the menus (`sd_ui_...`) are nearly always there. Names ending in `_lp` repeat until you stop them.

**Input**
| Function | Result |
|---|---|
| `button(name)`, `key(name)` | held, just pressed, just released |
| `axis(name)` | `"lx" "ly" "rx" "ry"` from -1 to 1, `"l2" "r2"` from 0 to 1 |
| `device()`, `pads()` | last device used; pads connected |
| `on_input(fn, kind)` | `fn(kind, name, down, device, time)`. `kind`: `"button"`, `"key"`, `"all"` (both) or `"wheel"`, where `name` is the turn (120 = one step, positive = away from you) |
| `bind(id, buttons, fn, when, hide)` | a shortcut the player can change in `Binds.ini`: `fn(device, time)` |
| `hide_button(name, {with=, when=, wait_ms=})` | the game stops seeing that button. `with`: only while those are held |
| `hide_key(name, when)` | the same for a key or mouse button |
| `block_all(true or false)` | the game gets no input: for menus. Returns true if it is blocked. After the player takes the controls back, it returns false for 3 seconds, and for as long as you keep asking without a pause of one second |
| `blocked()` | false once the player has taken the controls back |

- **`buttons`:** `"pad L1+R1, key LeftCtrl+K"`, then, if wanted and after another comma (`"pad L1, x2"`), `x2` (twice quickly), `hold 500` (held half a second) or `release` (when let go).
- **`when`:** a state name, a list `{"playing", "paused"}`, or `"always"`. Without it: `"playing"`.
- **`hide`:** `true` (the buttons, and the last key of the shortcut) or the buttons of the shortcut the game must not see, such as `"DpadLeft"`.
- **Buttons:** `DpadUp DpadDown DpadLeft DpadRight Cross Circle Square Triangle L1 R1 L2 R2 L3 R3 Options Create Touchpad PS Mute`. Xbox names also work: `A B X Y LB RB LT RT LS RS Menu View Guide`.
- **Keys** go by their place on the keyboard: letters, digits, `F1` to `F12`, `Space Enter Esc Tab Backspace LeftCtrl RightCtrl LeftShift RightShift LeftAlt RightAlt Up Down Left Right LeftOf1 Num0`..., and `MouseLeft MouseRight MouseMiddle MouseX1 MouseX2`.

**Settings** (saved in the mod's `config.ini`)
| Function | Result |
|---|---|
| `config_get(name, default)` | the value, of the same type as the default. `"Section.name"` also works |
| `config_set(name, value)` | true if it was accepted |

**Data of your mod** (saved in `Chiral\Data`, not for the player to edit)
| Function | Result |
|---|---|
| `data_set(key, value)` | keeps a number, a text, true/false or a table of them; nil deletes it. True if it was accepted. Up to 64 KB for each key, 256 keys and 1 MB in all |
| `data_get(key, default)` | what you kept, also in another session |

It does not follow the player's saved games: what you keep stays when an older game is loaded.
