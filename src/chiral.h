/* chiral.h - public header of Chiral Framework, the modding framework for Death Stranding 2 (PC).
 * SPDX-License-Identifier: MIT
 * Copyright (c) 2026 Osi & Yoss Music
 *
 * How to use it: docs\\guide.md and docs\\lua.md. New functions are only ever appended at the end of ChiralApi.
 *
 * Rules that never change:
 *  - ChiralApi starts with `size` and `abi`. A mod checks `api->size` before calling a function added after the one it
 *    was built with: CHIRAL_HAS(api, fn).
 *  - No C++ types, exceptions or memory ownership cross this boundary. Text is UTF-8; buffers belong to the caller.
 *  - Everything a mod registers returns a ChHandle owned by that mod. Mods are never unloaded while the game runs.
 *  - Every text the framework returns (game_version, mod_version) stays valid for the whole process.
 */
#ifndef CHIRAL_H
#define CHIRAL_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

#define CHIRAL_ABI 1u                               /* bumped only if the rules above ever change (never planned) */
#define CHIRAL_VERSION_MAJOR 1
#define CHIRAL_VERSION_MINOR 0                      /* betas: b1 = 0.1.0, b2 = 0.2.0, b3 = 0.3.0, b6 = 0.6.0, b9 = 0.9.0; 1.0.0 is the first public release */
#define CHIRAL_VERSION_PATCH 0

typedef uint64_t ChHandle;                          /* 0 = none */
typedef uint32_t ChMod;                             /* id the framework gives each mod */

enum { CHIRAL_LOG_ERROR = 0, CHIRAL_LOG_WARN = 1, CHIRAL_LOG_INFO = 2, CHIRAL_LOG_DEBUG = 3 };

/* What is going on in the game: bits of state_flags(). */
#define CHIRAL_ST_PLAYING           (1ull << 0)     /* free play: Sam is there and nothing below up to MEMORY is on. Act only with this one */
#define CHIRAL_ST_PAUSED            (1ull << 1)
#define CHIRAL_ST_SYSTEM_PAUSE      (1ull << 2)
#define CHIRAL_ST_RING_TERMINAL     (1ull << 3)     /* cuff links menu */
#define CHIRAL_ST_DELIVERY_TERMINAL (1ull << 4)
#define CHIRAL_ST_WEAPON_WHEEL      (1ull << 5)
#define CHIRAL_ST_ORDER_SUMMARY     (1ull << 6)
#define CHIRAL_ST_SIGN              (1ull << 7)     /* sign editor */
#define CHIRAL_ST_CUTSCENE          (1ull << 8)
#define CHIRAL_ST_PHOTO_MODE        (1ull << 9)
#define CHIRAL_ST_LOADING           (1ull << 10)
#define CHIRAL_ST_FAST_TRAVEL       (1ull << 11)
#define CHIRAL_ST_ZONE_CHANGE       (1ull << 12)
#define CHIRAL_ST_SHIP              (1ull << 13)    /* private room of the DHV Magellan */
#define CHIRAL_ST_SHIP_ENTRANCE     (1ull << 14)
#define CHIRAL_ST_HEARTMAN_ROOM     (1ull << 15)
#define CHIRAL_ST_FAINTED           (1ull << 16)
#define CHIRAL_ST_DEAD              (1ull << 17)
#define CHIRAL_ST_GAME_OVER         (1ull << 18)
#define CHIRAL_ST_CREDITS           (1ull << 19)
#define CHIRAL_ST_MEMORY            (1ull << 20)    /* first person memory, where Sam floats */
/* These can be on together with PLAYING: */
#define CHIRAL_ST_MOUNTED           (1ull << 21)    /* vehicle, coffin (also the one of Sam's Dooms), zipline, monorail,
                                                       floating carrier or using a structure */
#define CHIRAL_ST_NO_VEHICLES       (1ull << 22)    /* story mission where the game forbids vehicles */
#define CHIRAL_ST_BOSS_BATTLE       (1ull << 23)
#define CHIRAL_ST_HIGGS_DUEL        (1ull << 24)    /* one on one fight with the fighting game camera */
#define CHIRAL_ST_MODAL             (1ull << 25)    /* 1.0.0: a mod holds the input with input_block() (its menu is open). PLAYING is off meanwhile */

/* Raw values for state_raw(), as the game keeps them. Bit n of the states is value n of the game's EDSGameStateForScript. */
enum {
    CHIRAL_RAW_STATES_LOW = 0,                      /* states 0 to 63 */
    CHIRAL_RAW_STATES_HIGH = 1,                     /* states 64 and up (bit 0 = 64) */
    CHIRAL_RAW_STATES_LOW_NEXT = 2,                 /* requested, on from the next game update */
    CHIRAL_RAW_STATES_HIGH_NEXT = 3,
    CHIRAL_RAW_SCREEN = 4,                          /* screen contexts, one bit each */
    CHIRAL_RAW_SHIP = 5                             /* private room: current operation (low 32 bits) and next one (high); 0xFFFF = none */
};

typedef struct ChFrame {
    uint32_t size;                                  /* sizeof(ChFrame) as built by the framework; new fields go at the end */
    uint32_t reserved;
    uint64_t number;                                /* 1, 2, 3 ... */
    double time;                                    /* seconds since the first frame (real time, pauses included) */
    double delta;                                   /* seconds since the previous frame */
} ChFrame;
typedef void (*ChFrameFn)(const ChFrame* frame, void* user);

/* H3: input, read only (the game still receives everything). Pad buttons: bits of ChInput.buttons, and the code of a CHIRAL_IN_BUTTON event. */
#define CHIRAL_BTN_DPAD_UP    (1u << 0)
#define CHIRAL_BTN_DPAD_DOWN  (1u << 1)
#define CHIRAL_BTN_DPAD_LEFT  (1u << 2)
#define CHIRAL_BTN_DPAD_RIGHT (1u << 3)
#define CHIRAL_BTN_CROSS      (1u << 4)             /* Xbox A */
#define CHIRAL_BTN_CIRCLE     (1u << 5)             /* Xbox B */
#define CHIRAL_BTN_SQUARE     (1u << 6)             /* Xbox X */
#define CHIRAL_BTN_TRIANGLE   (1u << 7)             /* Xbox Y */
#define CHIRAL_BTN_L1         (1u << 8)             /* LB */
#define CHIRAL_BTN_R1         (1u << 9)             /* RB */
#define CHIRAL_BTN_L2         (1u << 10)            /* LT: on when pressed almost half way, off when nearly released */
#define CHIRAL_BTN_R2         (1u << 11)            /* RT */
#define CHIRAL_BTN_L3         (1u << 12)
#define CHIRAL_BTN_R3         (1u << 13)
#define CHIRAL_BTN_OPTIONS    (1u << 14)            /* Menu / Start */
#define CHIRAL_BTN_CREATE     (1u << 15)            /* Share, View / Back */
#define CHIRAL_BTN_TOUCHPAD   (1u << 16)            /* touchpad click; never on Xbox pads */
#define CHIRAL_BTN_PS         (1u << 17)            /* PS / Guide; may be missing on Xbox pads */
#define CHIRAL_BTN_MUTE       (1u << 18)            /* DualSense only, and not in its basic Bluetooth mode */

enum { CHIRAL_DEV_NONE = 0, CHIRAL_DEV_KEYBOARD = 1, CHIRAL_DEV_MOUSE = 2, CHIRAL_DEV_DUALSENSE = 3, CHIRAL_DEV_DUALSHOCK4 = 4, CHIRAL_DEV_XBOX = 5 };

/* Keys go by their scancode: the place on the keyboard, not the letter, so they do not change with the language. 0x01 to 0x7F, and
 * 0xE001 to 0xE07F for extended keys (0x29 = left of 1, 0x39 = space, 0xE01D = right Ctrl, 0xE048 = up arrow). Mouse buttons share the same space.
 * Limits: Enter and numpad Enter always go together, and numpad digits need Num Lock. */
#define CHIRAL_MOUSE_LEFT   0x101u
#define CHIRAL_MOUSE_RIGHT  0x102u
#define CHIRAL_MOUSE_MIDDLE 0x103u
#define CHIRAL_MOUSE_X1     0x104u
#define CHIRAL_MOUSE_X2     0x105u
#define CHIRAL_KEY_DOWN     1                       /* bits of key_state() */
#define CHIRAL_KEY_PRESSED  2                       /* went down since the previous frame, even if it is up again */
#define CHIRAL_KEY_RELEASED 4

typedef struct ChInput {
    uint32_t size;                                  /* in: sizeof(ChInput) of the mod; out: bytes filled. Start with ChInput in = { sizeof(in) }; */
    uint32_t device;                                /* CHIRAL_DEV_*, the last one used: which button pictures to show */
    uint64_t frame;                                 /* ChFrame.number these values belong to */
    uint32_t buttons;                               /* held now, all pads together */
    uint32_t pressed;                               /* went down since the previous frame, even if up again */
    uint32_t released;                              /* went up since the previous frame */
    uint32_t pads;                                  /* pads connected (a pad and its emulated copy count as two) */
    float lx, ly, rx, ry;                           /* sticks, -1 to 1; right and up are positive; no dead zone */
    float l2, r2;                                   /* triggers, 0 to 1 */
} ChInput;                                          /* new fields go at the end */

enum { CHIRAL_IN_BUTTON = 1, CHIRAL_IN_KEY = 2, CHIRAL_IN_WHEEL = 4 };   /* kinds of event, and the mask of on_input() */
typedef struct ChInputEvent {
    uint32_t size;
    uint32_t kind;                                  /* CHIRAL_IN_BUTTON: code = one CHIRAL_BTN_* bit. CHIRAL_IN_KEY: code = key or mouse button.
                                                       CHIRAL_IN_WHEEL (1.0.0): code = (uint32_t)(int32_t)turn, 120 = one step, positive = away from you */
    uint32_t code;
    uint32_t down;                                  /* 1 = pressed, 0 = released */
    uint32_t device;                                /* CHIRAL_DEV_* */
    uint32_t reserved;
    double time;                                    /* when it happened, on the clock of ChFrame.time: for double taps and holds */
} ChInputEvent;
typedef void (*ChInputFn)(const ChInputEvent* ev, void* user);

/* H4: things to do later, shortcuts and notices. */
typedef void (*ChRunFn)(void* user);
#define CHIRAL_WHEN_ALWAYS     (~0ull)              /* ChBind.when: anywhere, menus and title screen included */
#define CHIRAL_BIND_HIDE_KEYS  2u                   /* 1.0.0: the game does not see a key of `keys` pressed while the others are held (the last one of LeftCtrl+K). A shortcut of one key: never, while `when` is on.
                                                       It follows what the player leaves in Binds.ini */
#define CHIRAL_BIND_ON_RELEASE 1u                   /* a short press (under 400 ms), told when let go: to tell a tap from a hold. Not together with hold_ms */
typedef struct ChBind {                             /* start with ChBind b = { sizeof(b) }; */
    uint32_t size;
    uint32_t flags;                                 /* CHIRAL_BIND_* */
    const char* id;                                 /* its name in Chiral\Binds.ini, e.g. "open" (letters, digits, '.', '-', '_', up to 48); one per mod; copied */
    uint64_t when;                                  /* CHIRAL_ST_* mask: works while any of these is on. 0 = CHIRAL_ST_PLAYING */
    uint32_t pad;                                   /* CHIRAL_BTN_* that must be held together, in any order; 0 = none */
    uint32_t taps;                                  /* 0 or 1 = once, 2 = twice, 3 = three times, under 400 ms apart */
    uint32_t hold_ms;                               /* 0 = at once; else after holding this long (up to 10000), once */
    uint32_t hide;                                  /* 1.0.0 (before: reserved, 0). Buttons of pad the game must not see while the others are held; hide = pad: never while
                                                       `when` is on. 0 = the game sees them all. Only what the player left in Binds.ini is hidden. For keys, CHIRAL_BIND_HIDE_KEYS */
    uint32_t keys[4];                               /* keys or mouse buttons held together, 0 after the last. Another way to do the same as pad */
} ChBind;                                           /* new fields go at the end */
typedef struct ChBindEvent {
    uint32_t size;
    uint32_t device;                                /* CHIRAL_DEV_* used */
    const char* id;
    double time;                                    /* on the clock of ChFrame.time */
} ChBindEvent;
typedef void (*ChBindFn)(const ChBindEvent* ev, void* user);

/* H6: what the game must not see. Chiral and its mods still see everything. */
typedef struct ChHide {                             /* start with ChHide h = { sizeof(h) }; */
    uint32_t size;
    uint32_t flags;                                 /* 0 */
    uint64_t when;                                  /* CHIRAL_ST_* mask, or CHIRAL_WHEN_ALWAYS; 0 = CHIRAL_ST_PLAYING */
    uint32_t pad;                                   /* CHIRAL_BTN_* hidden from the game (L2 and R2, also how far they are pressed) */
    uint32_t with;                                  /* only while all of these are held; 0 = always */
    uint32_t wait_ms;                               /* with != 0: if the hidden button arrives first, the game gets it this much later, in case the others follow. 0 = 120; up to 250 */
    uint32_t keys[4];                               /* keys or mouse buttons hidden while `when` is on, 0 after the last (`with` does not count for them) */
    uint32_t reserved;                              /* 0 */
} ChHide;
#define CHIRAL_BLOCK_PAD    1u                      /* input_block: every button, stick and trigger */
#define CHIRAL_BLOCK_KEYS   2u
#define CHIRAL_BLOCK_MOUSE  4u                      /* buttons, wheel and movement */
#define CHIRAL_COVER_SONY   1u                      /* bits of input_cover() */
#define CHIRAL_COVER_XINPUT 2u
#define CHIRAL_COVER_WGI    4u                      /* Xbox pads while playing */
#define CHIRAL_COVER_KEYS   8u                      /* keyboard and mouse */

/* H11: the online side of the game. READ ONLY: Chiral sends nothing, changes nothing online and does not tell who the other players are. Please keep your mods like that too. */
enum { CHIRAL_ONLINE_UNKNOWN = 0, CHIRAL_ONLINE_OFF = 1, CHIRAL_ONLINE_ON = 2 };
enum { CHIRAL_ORIGIN_WORLD = 0, CHIRAL_ORIGIN_PLAYER = 1, CHIRAL_ORIGIN_OTHER_PLAYER = 2 };   /* part of the game's map, built by this player, or shared by another player */
/* ChStructure.kind: the game's own numbers (EDSConstructionPointCategory) */
enum { CHIRAL_STRUCTURE_DELIVERY_BASE = 0, CHIRAL_STRUCTURE_PREPPER_SHELTER, CHIRAL_STRUCTURE_SAFE_HOUSE, CHIRAL_STRUCTURE_POSTBOX, CHIRAL_STRUCTURE_WATCHTOWER, CHIRAL_STRUCTURE_CATAPULT, CHIRAL_STRUCTURE_GENERATOR,
       CHIRAL_STRUCTURE_TIMEFALL_SHELTER, CHIRAL_STRUCTURE_ENEMY_POST, CHIRAL_STRUCTURE_ZIPLINE, CHIRAL_STRUCTURE_LADDER, CHIRAL_STRUCTURE_CLIMBING_ANCHOR, CHIRAL_STRUCTURE_BRIDGE, CHIRAL_STRUCTURE_ROAD,
       CHIRAL_STRUCTURE_CATAPULT_SHELL, CHIRAL_STRUCTURE_CHIRAL_BRIDGE, CHIRAL_STRUCTURE_JUMP_RAMP, CHIRAL_STRUCTURE_MINE, CHIRAL_STRUCTURE_MINING_STATION, CHIRAL_STRUCTURE_CHIRAL_JAMMER, CHIRAL_STRUCTURE_FAST_TRAVEL_STATION,
       CHIRAL_STRUCTURE_ELECTRIC_WALL, CHIRAL_STRUCTURE_SHIELD, CHIRAL_STRUCTURE_FIXED_GUN, CHIRAL_STRUCTURE_TURRET_TERMINAL, CHIRAL_STRUCTURE_MONORAIL, CHIRAL_STRUCTURE_BORING_MACHINE, CHIRAL_STRUCTURE_MINING_SHELF,
       CHIRAL_STRUCTURE_SEARCHLIGHT, CHIRAL_STRUCTURE_WEAPON_FACTORY, CHIRAL_STRUCTURE_MECH_FACTORY, CHIRAL_STRUCTURE_FACTORY_TERMINAL, CHIRAL_STRUCTURE_WATER_GUN, CHIRAL_STRUCTURE_CHIRAL_SHOCK_CANNON, CHIRAL_STRUCTURE_COMPACT_LIGHT };
typedef struct ChStructure {                        /* never changes */
    int32_t id;                                     /* the game's number for it while this map is loaded; do not save it */
    uint8_t kind;                                   /* CHIRAL_STRUCTURE_* */
    uint8_t origin;                                 /* CHIRAL_ORIGIN_* */
    uint16_t reserved;
    int32_t level;                                  /* as the game keeps it */
    uint32_t reserved2;
    double pos[3];                                  /* meters, like sam_position() */
    uint64_t reserved3[3];
} ChStructure;

/* H13: what is around: people, creatures, machines, vehicles, cargo... READ ONLY. ChEntity.kind: the game's own numbers (EDSContentType) */
enum { CHIRAL_KIND_PLAYER = 0, CHIRAL_KIND_BANDIT = 1, CHIRAL_KIND_BANDIT_CP = 2, CHIRAL_KIND_BAGGAGE = 3, CHIRAL_KIND_CATCHER = 5, CHIRAL_KIND_GAZER = 6, CHIRAL_KIND_LADDER = 8, CHIRAL_KIND_BRIDGE = 9,
       CHIRAL_KIND_FIELD_ROPE = 10, CHIRAL_KIND_TRACE_POINT = 11, CHIRAL_KIND_SIGNBOARD = 12, CHIRAL_KIND_VEHICLE_MOTORBIKE = 13, CHIRAL_KIND_VEHICLE_TRUCK = 14, CHIRAL_KIND_VEHICLE_SPEED_CAR = 15,
       CHIRAL_KIND_VEHICLE_COFFIN = 16, CHIRAL_KIND_BAGGAGE_SYSTEM_WAREHOUSE = 17, CHIRAL_KIND_FIXED_GUN = 18, CHIRAL_KIND_COLLECTIBLE = 19, CHIRAL_KIND_MISSION_DELIVERED_STORAGE = 20,
       CHIRAL_KIND_BAGGAGE_SYSTEM_TERMINAL_SHELF = 21, CHIRAL_KIND_PRIVATE_ROOM_STORAGE = 22, CHIRAL_KIND_AREA_CHANGE_STORAGE = 23, CHIRAL_KIND_PLAYER_BACKUP = 24, CHIRAL_KIND_JELLYFISH = 25,
       CHIRAL_KIND_SHELL_LAUNCHER = 26, CHIRAL_KIND_CATCHER_DUMMY = 28, CHIRAL_KIND_CAPTURABLE_ANIMAL = 29, CHIRAL_KIND_HIGGS = 30, CHIRAL_KIND_CONSTRUCTION = 31, CHIRAL_KIND_GHOST_MECH_CP = 32,
       CHIRAL_KIND_MECH_SOLDIER = 33, CHIRAL_KIND_DENG = 34, CHIRAL_KIND_DRONE = 35, CHIRAL_KIND_BAGGAGE_DOG = 36, CHIRAL_KIND_MECH_BIKE = 37, CHIRAL_KIND_MECH_OCTOPUS = 38, CHIRAL_KIND_CHIRAL_CREATURE_RAT = 39,
       CHIRAL_KIND_CHIRAL_CREATURE_SNAKE = 40, CHIRAL_KIND_CHIRAL_CREATURE_SPIDER = 41, CHIRAL_KIND_CHIRAL_CREATURE_BAT = 42, CHIRAL_KIND_HUNTER = 43, CHIRAL_KIND_CAPSULE_CATCHER = 44, CHIRAL_KIND_WEAPON = 45,
       CHIRAL_KIND_THROWABLE = 46, CHIRAL_KIND_HOLOGRAM = 47, CHIRAL_KIND_MONORAIL = 48, CHIRAL_KIND_NEIL = 49, CHIRAL_KIND_SUPPORT_HUNTER = 50, CHIRAL_KIND_EW_MINE = 51, CHIRAL_KIND_BACKPACK = 52,
       CHIRAL_KIND_RED_SAMURAI = 53, CHIRAL_KIND_CHIRAL_CREATURE_GOLD_RAT = 54, CHIRAL_KIND_OCTOPUS_MECH_TAR_WALL = 55, CHIRAL_KIND_RESCUED_NPC = 56, CHIRAL_KIND_MAGELLAN = 57, CHIRAL_KIND_GODS_HAND = 58,
       CHIRAL_KIND_GIMMICK = 59, CHIRAL_KIND_ANNIHILATION_STRAND_MARKER = 60, CHIRAL_KIND_FIRING_TARGET = 61, CHIRAL_KIND_SMOKE = 62, CHIRAL_KIND_DPS_MEASURER = 63, CHIRAL_KIND_CATCHER_FLOATING_ROCK = 64,
       CHIRAL_KIND_DISABLE_BULLETMARK_ENTITY = 65, CHIRAL_KIND_ODRADEK_BODY = 68 };   /* 58 and up: the game keeps no list of them, so Chiral does not find them, nor tell about them */
/* for entities_near(): kinds_low = CHIRAL_KIND_LOW(a) | CHIRAL_KIND_LOW(b)..., kinds_high = CHIRAL_KIND_HIGH(a) | CHIRAL_KIND_HIGH(b)... */
#define CHIRAL_KIND_LOW(k)  ((k) < 64 ? 1ull << ((k) & 63) : 0ull)
#define CHIRAL_KIND_HIGH(k) ((k) < 64 ? 0ull : 1ull << ((k) & 63))
enum { CHIRAL_TEAM_NONE = 0, CHIRAL_TEAM_ENEMY = 1, CHIRAL_TEAM_FRIEND = 2, CHIRAL_TEAM_WILDLIFE = 3, CHIRAL_TEAM_PLAYER = 4, CHIRAL_TEAM_OTHER = 5 };   /* read from faction, seen from Sam. OTHER: neutral, or one Chiral does not know */
enum { CHIRAL_ENT_HEALTH = 1, CHIRAL_ENT_DEAD = 2, CHIRAL_ENT_DOWN = 4, CHIRAL_ENT_SAME_UUID = 8, CHIRAL_ENT_ASLEEP = 16 };
/* EXPERIMENTAL in 1.0 (they stay, but what they read can be wrong in some case; look at feature() and do not depend only on them): the health of anyone but Sam, DOWN, FELL, ASLEEP, SAME_UUID, hits, enemy_info(),
 * world_info(), orders_list(), cargo_near(), sam_info(), the characters and how they walk, camera(), world_to_screen(), ray(), ground(), and texts on WORLD or ACTOR. */
typedef struct ChEntity {                           /* never changes */
    uint64_t id;                                    /* the game's number for it. Good while this map is loaded: keep this, not the pointer */
    uintptr_t entity;                               /* only for this frame; 0 = it is not in the game any more */
    uint8_t uuid[16];                               /* with CHIRAL_ENT_SAME_UUID, worked out from the place it appears at: it should be the same in every game and on every PC with the same
                                                       game version. Without it, it is random */
    double pos[3];                                  /* its feet, in meters */
    float yaw;                                      /* radians, 0 = towards +x */
    float health, health_max;                       /* with CHIRAL_ENT_HEALTH; if not, 0. In the game's own units: they are not the same for Sam and for the others */
    uint8_t kind;                                   /* CHIRAL_KIND_* */
    uint8_t team;                                   /* CHIRAL_TEAM_* */
    uint16_t flags;                                 /* CHIRAL_ENT_*. DEAD: also a machine with no health left. DOWN: a person on the ground or knocked out. ASLEEP: the game has put it aside to save work (not a person who sleeps, and not only far away): it does nothing, and its health and its AI may not be there until it wakes up */
    char faction[24];                               /* the game's own name: "Bandit", "Mech", "FriendlyBT"... or empty */
    uint64_t reserved[4];
} ChEntity;

typedef struct ChWorld {                            /* start with ChWorld w = { sizeof(w) }; */
    uint32_t size;
    uint32_t flags;                                 /* CHIRAL_WORLD_* */
    int32_t weather;                                /* CHIRAL_WEATHER_*, where Sam is */
    int32_t day;
    float rain;                                     /* timefall: 0 = none, 1 = the strongest */
    float hour;                                     /* time of day, 0 to 24: 13.5 = 13:30 */
    int32_t threat;                                 /* CHIRAL_THREAT_*: what the music of the game says is going on. It is one for the whole place: it does not tell which BT or enemy */
    float speed;                                    /* how fast the world goes: 1 = normal, less = a slow motion of the game. Multiply by it what you move by yourself */
} ChWorld;                                          /* new fields go at the end */
enum { CHIRAL_WORLD_WEATHER = 1, CHIRAL_WORLD_TIME = 2, CHIRAL_WORLD_AURORA = 4, CHIRAL_WORLD_SANDSTORM = 8, CHIRAL_WORLD_THREAT = 16, CHIRAL_WORLD_SPEED = 32 };   /* WEATHER, TIME, THREAT and SPEED: those fields are valid */
enum { CHIRAL_THREAT_NONE = 0, CHIRAL_THREAT_BT_NOTICE = 1, CHIRAL_THREAT_BT_DANGER = 2, CHIRAL_THREAT_BT_CATCHER = 3, CHIRAL_THREAT_PEOPLE = 4, CHIRAL_THREAT_OTHER = 5 };
enum { CHIRAL_WEATHER_CLEAR = 0, CHIRAL_WEATHER_CLOUDY = 1, CHIRAL_WEATHER_RAIN = 2, CHIRAL_WEATHER_STORM = 3 };

typedef struct ChOrder {                            /* never changes */
    uint32_t number;                                /* the game's number for the order */
    uint32_t display;                               /* the one the player sees. 0 = none: the game keeps hundreds of inner ones as active; for the player's own, take the ones with a number here */
    uint16_t state;                                 /* CHIRAL_ORDER_*, or another number of the game */
    uint8_t type;                                   /* 1 = main, 2 = sub, 12 = VR */
    uint8_t category;
    uint32_t reserved;
    uint8_t uuid[16];                               /* the same on every PC; zeros = unknown */
    uint64_t reserved2[2];
} ChOrder;
enum { CHIRAL_ORDER_AVAILABLE = 10, CHIRAL_ORDER_ACTIVE = 20, CHIRAL_ORDER_FAILED = 30, CHIRAL_ORDER_DONE = 40, CHIRAL_ORDER_HIDDEN = 90, CHIRAL_ORDER_DELIVERY = 100 };

enum { CHIRAL_CARGO_ELSEWHERE = 0, CHIRAL_CARGO_ON_SAM = 1, CHIRAL_CARGO_TOWED = 2 };   /* ChCargo.with_sam. ON_SAM: his back, his hands or worn; these add up to ChSam.weight. TOWED: on a floating carrier tied to him. It can be wrong for a moment while the player moves cargo around */
typedef struct ChCargo {                            /* never changes */
    uint64_t id;                                    /* good while this map is loaded */
    double pos[3];
    float weight;                                   /* kg */
    float container, contents;                      /* condition, 0 to 1; -1 = unknown */
    uint32_t order;                                 /* number of its order, 0 = none */
    uint8_t carrier;                                /* the game's own number: CHIRAL_CARRIER_*, or another one; 0 = none */
    uint8_t with_sam;                               /* CHIRAL_CARGO_*: compare it, do not use it as a yes or no */
    uint16_t reserved;
    uint32_t reserved2;
    uint64_t reserved3[2];
} ChCargo;
enum { CHIRAL_CARRIER_NONE = 0, CHIRAL_CARRIER_SAM = 1, CHIRAL_CARRIER_CARRIER = 4, CHIRAL_CARRIER_MOTORBIKE = 5, CHIRAL_CARRIER_TRUCK = 6, CHIRAL_CARRIER_GROUND = 15, CHIRAL_CARRIER_BACKPACK = 19 };

/* H14: Sam's load, the camera, rays, texts on the screen and the other mods */
typedef struct ChSam {                              /* start with ChSam s = { sizeof(s) }; His health: entity_info() with id 0 */
    uint32_t size;
    uint32_t flags;                                 /* CHIRAL_SAM_*: what could be read */
    float weight, max_weight;                       /* what he carries and what he can carry, as the game counts them (kg). Over the maximum he is overloaded */
    float battery, max_battery;                     /* of his gear, in the game's own units */
} ChSam;                                            /* new fields go at the end */
enum { CHIRAL_SAM_WEIGHT = 1, CHIRAL_SAM_BATTERY = 2 };
typedef struct ChCamera {                           /* start with ChCamera c = { sizeof(c) }; */
    uint32_t size;
    uint32_t reserved;
    double pos[3];
    float right[3], forward[3], up[3];              /* directions, one meter long */
    float fov_x, fov_y;                             /* the whole angle, in radians */
    float aspect;                                   /* width / height */
} ChCamera;                                         /* new fields go at the end */
typedef struct ChRayHit {                           /* start with ChRayHit h = { sizeof(h) }; */
    uint32_t size;
    uint32_t reserved;
    double pos[3];                                  /* where it hits */
    float normal[3];                                /* which way that surface looks: z near 1 = ground, near 0 = a wall */
    float distance;                                 /* meters from the start */
    uint64_t entity;                                /* id for entity_info() if it is one of the game's; 0 = ground, scenery, or not known */
} ChRayHit;                                         /* new fields go at the end */
enum { CHIRAL_TEXT_CORNER = 0, CHIRAL_TEXT_SCREEN = 1, CHIRAL_TEXT_WORLD = 2, CHIRAL_TEXT_ACTOR = 3 };   /* ChText.anchor */
enum { CHIRAL_CORNER_TOP_LEFT = 0, CHIRAL_CORNER_TOP_RIGHT = 1, CHIRAL_CORNER_BOTTOM_LEFT = 2, CHIRAL_CORNER_BOTTOM_RIGHT = 3 };
typedef struct ChText {                             /* start with ChText t = { sizeof(t) }; zeros = white, normal size, in the top left corner, no time limit, only while playing or in the menu of a mod */
    uint32_t size;
    uint32_t anchor;                                /* CHIRAL_TEXT_*. SCREEN: the point x, y. CORNER: in a corner, under the ones already there. WORLD: over the place pos. ACTOR: over a character of yours */
    uint32_t corner;                                /* CHIRAL_CORNER_* */
    uint32_t color;                                 /* 0xRRGGBB; 0 = white (for black, 0x010101) */
    float x, y;                                     /* SCREEN: from 0, 0 (top left) to 1, 1 (bottom right): the middle of the text */
    float scale;                                    /* 0.75 to 2; 0 = 1 */
    float height;                                   /* WORLD and ACTOR: how many meters over the point; ACTOR with 0 = over the head */
    float max_distance;                             /* WORLD and ACTOR: not seen from farther than this. 0 = 50, up to 300 */
    float seconds;                                  /* it goes away by itself; 0 = when you remove it */
    double pos[3];                                  /* WORLD */
    ChHandle actor;                                 /* ACTOR */
    uint64_t when;                                  /* CHIRAL_ST_* mask: only seen while any of these is on; 0 = PLAYING or MODAL */
} ChText;                                           /* new fields go at the end */
enum { CHIRAL_MOD_LOADING = 0, CHIRAL_MOD_RUNNING = 1, CHIRAL_MOD_STOPPED = -1 };
typedef struct ChModInfo {                          /* its size never changes */
    char id[56];
    char version[40];                               /* "" = it has not said */
    char name[64];                                  /* "" = only the id */
    int32_t state;                                  /* CHIRAL_MOD_* */
    uint32_t lua;                                   /* 1 = written in Lua */
    uint64_t reserved[4];                           /* 0 for now */
} ChModInfo;

/* H13: characters */
/* The error codes. OK = 1, like in the rest of Chiral: never test actor_place() and the others with a plain if (), compare with CHIRAL_ACTOR_OK */
enum { CHIRAL_ACTOR_OK = 1, CHIRAL_ACTOR_ERR_OFF = -1, CHIRAL_ACTOR_ERR_THREAD = -2, CHIRAL_ACTOR_ERR_ARG = -3, CHIRAL_ACTOR_ERR_MODEL = -4, CHIRAL_ACTOR_ERR_NOT_TESTED = -5, CHIRAL_ACTOR_ERR_STATE = -6,
       CHIRAL_ACTOR_ERR_FAR = -7, CHIRAL_ACTOR_ERR_LIMIT = -8, CHIRAL_ACTOR_ERR_NOT_READY = -9, CHIRAL_ACTOR_ERR_GONE = -10, CHIRAL_ACTOR_ERR_FAILED = -11 };
enum { CHIRAL_ACTOR_ALLOW_UNTESTED = 1, CHIRAL_ACTOR_FEELS_ATTACKS = 2 };   /* FEELS_ATTACKS: the game's attacks go through a character without noticing it; with this, your mod gets CHIRAL_STRUCK when a shot, an explosion or a blow reaches its body
                                                           (standing: 0.3 to 1.5 m high). Sam's own attacks, shock waves, smoke and gas count too: look at BY_SAM and reaction. It takes no damage and does not react: play an animation, or what you want. Enemies do not look for it. ALLOW_UNTESTED: ChActor.flags: accept a model nobody has seen working in the game yet. Only with DevMode = on in Chiral.ini */
enum { CHIRAL_ACTOR_LOADING = 1, CHIRAL_ACTOR_PLACING = 2, CHIRAL_ACTOR_READY = 3, CHIRAL_ACTOR_REMOVED = 4 };
enum { CHIRAL_WALK_STILL = 0, CHIRAL_WALK_WALKING = 1, CHIRAL_WALK_ARRIVED = 2, CHIRAL_WALK_BLOCKED = 3 };   /* ChActorState.walk */
enum { CHIRAL_WALK_NO_SNAP = 1, CHIRAL_WALK_THROUGH = 2 };   /* actor_walk_to() */
typedef struct ChActor {                               /* start with ChActor a = { sizeof(a) }; */
    uint32_t size;
    uint32_t flags;                                    /* CHIRAL_ACTOR_FEELS_ATTACKS, or 0 */
    const char* model;                                 /* "tomorrow" (dress, barefoot), "tomorrow_hooded" (jacket, hood, shorts); not tested yet: "fragile", "porter" (a porter in a long coat), "soldier" (with a gas mask). Other clothes are other models: they cannot be changed on one that exists */
    double pos[3];                                     /* the feet, in meters; not more than 60 m from Sam. Chiral does not look for the ground */
    double yaw;                                        /* radians, 0 = towards +x */
} ChActor;
typedef struct ChActorState {                          /* start with ChActorState s = { sizeof(s) }; */
    uint32_t size;
    int32_t state;                                     /* CHIRAL_ACTOR_LOADING ... REMOVED */
    int32_t reason;                                    /* if REMOVED: CHIRAL_ACTOR_ERR_STATE (cutscene, loading, ship...), ERR_GONE (the game took it away) or ERR_FAILED. If not, 0 */
    int32_t animation, animations;                     /* the one playing (-1 = unknown) and how many there are (0 = it stands still) */
    int32_t visible;
    double pos[3], yaw;                                /* where it is now, also while it walks */
    uintptr_t entity;                                  /* the game's Entity, only for this frame; 0 if there is none */
    int32_t walk;                                      /* CHIRAL_WALK_* */
    float speed;                                       /* meters per second it is going at */
} ChActorState;
/* A body without AI, collision or faction. It goes to a place by itself with actor_walk_to(), or your mod moves it with actor_place(). People go through it. It never stays in a save: Chiral removes it by itself in
 * cutscenes, loading, fast travel, the ship, faints and other story moments, and when Sam changes. Then its state is REMOVED: cancel() it and create it again when you want.
 * cancel(self, actor) removes it, and so does a mod that fails (from any thread, in the next frame). Everything else, only on the game's thread. Up to 4 at once for each mod and 8 among
 * all of them (MaxActors in Chiral.ini can lower it). With the menu of a mod open (CHIRAL_ST_MODAL) it can be asked for: it appears when the menu closes. */

/* H7: changes, told once each, at the start of the frame. */
enum { CHIRAL_EV_STATE = 1, CHIRAL_EV_SAM = 2, CHIRAL_EV_SAM_TELEPORTED = 4, CHIRAL_EV_ONLINE = 8, CHIRAL_EV_STRUCTURE = 16, CHIRAL_EV_ENTITY = 32, CHIRAL_EV_HEALTH = 64, CHIRAL_EV_SAVE = 128, CHIRAL_EV_HIT = 256, CHIRAL_EV_ACTOR = 512,
       CHIRAL_EV_ORDER = 1024, CHIRAL_EV_ATTACK = 2048 };
enum { CHIRAL_APPEARED = 1, CHIRAL_GONE = 2, CHIRAL_HURT = 3, CHIRAL_HEALED = 4, CHIRAL_FELL = 5, CHIRAL_DIED = 6, CHIRAL_SAVED = 7, CHIRAL_SAVE_FAILED = 8, CHIRAL_LOADED = 9, CHIRAL_LOAD_FAILED = 10,
       CHIRAL_READY = 11, CHIRAL_ARRIVED = 12, CHIRAL_BLOCKED = 13, CHIRAL_REMOVED = 14, CHIRAL_STRUCK = 15 };   /* ChEvent.what. The last five are about a character: do not mix them with its state (CHIRAL_ACTOR_READY, CHIRAL_ACTOR_REMOVED) */
enum { CHIRAL_HIT_KILL = 1, CHIRAL_HIT_NON_LETHAL = 2, CHIRAL_HIT_HEAD = 4, CHIRAL_HIT_BLOCKED = 8, CHIRAL_HIT_CRITICAL = 16, CHIRAL_HIT_STEALTH = 32, CHIRAL_HIT_ON_SAM = 64, CHIRAL_HIT_BY_SAM = 128 };
typedef struct ChHit {                              /* never changes. Chiral only tells: it does not change the damage. Touches of the same blow (same target, attacker and weapon, less than 0.2 s after the last one) that ask for nothing and take nothing are told once, however long they last. Each one that does damage is told. Aiming at somebody is not a hit. It is told in the next frame, or up to 0.1 s later while it has taken nothing yet (the game can take some frames). Fists ask for 0 and may take no health: a person knocked down is HEALTH with FELL. If the target is already gone, ChEvent.entity is as it was before the hit, with entity = 0 */
    uint64_t attacker;                              /* id of who did it, as the game itself keeps it, or of who carries the weapon; 0 = not known, or Sam (his id is 0: look at CHIRAL_HIT_BY_SAM). Chiral never guesses */
    uint64_t weapon;                                /* id of what touched the target (weapon, bullet, vehicle...), or 0 */
    uint32_t flags;                                 /* CHIRAL_HIT_* */
    uint32_t game_flags;                            /* the game's own (EDamageFlags) */
    float amount;                                   /* what the game asked for. It is often 0, for bullets too, and the real loss is another: use health_before - entity.health. For cargo and objects, less than 0.5 is wear, many times per second, and is not told */
    float mind_before, mind_after;                  /* Sam's consciousness: some enemies only lower this one. -1 = not Sam */
    uint32_t attacker_kind;                         /* CHIRAL_KIND_*. Only if attacker is not 0: if not, it means nothing */
    uint64_t reserved[2];
} ChHit;

/* Who an enemy goes for. READ ONLY. */
enum { CHIRAL_ENEMY_AIMS = 1, CHIRAL_ENEMY_AIMS_AT_SAM = 2 };
enum { CHIRAL_ALERT_UNKNOWN = -1, CHIRAL_ALERT_CALM = 0, CHIRAL_ALERT_CAUTION = 1, CHIRAL_ALERT_WARY = 2, CHIRAL_ALERT_EVASION = 3, CHIRAL_ALERT_COMBAT = 4 };
typedef struct ChEnemy {                            /* never changes */
    int32_t alert;                                  /* CHIRAL_ALERT_* */
    uint32_t flags;                                 /* AIMS: aim[] is valid. AIMS_AT_SAM: that point is on Sam. The game keeps a point, not a target: compare it with your own characters */
    double aim[3];                                  /* the point its AI told its body to attack */
    uint64_t reserved[4];
} ChEnemy;

/* Where each bone of a body is. READ ONLY. */
typedef struct ChBone {                             /* never changes */
    char name[52];                                  /* the game's own name. They change from one kind to another: look at them all once, and keep the number */
    int32_t parent;                                 /* its place in the list; -1 = none */
    double pos[3];                                  /* in the world, like every position */
} ChBone;

/* Attacks: every shot, explosion and blow of the game, whether it hits somebody or not. READ ONLY: Chiral does not change them. */
enum { CHIRAL_ATTACK_SHOT = 1, CHIRAL_ATTACK_BLAST = 2, CHIRAL_ATTACK_BLOW = 3 };                     /* ChAttack.kind */
enum { CHIRAL_ATTACK_BY_SAM = 1, CHIRAL_ATTACK_POINT = 2, CHIRAL_ATTACK_DIR = 4 };                    /* ChAttack.flags. POINT: point is valid. DIR: dir is valid */
/* What the type of an attack does to Sam. SHOCKWAVE: only shakes him. NONE: smoke, gas, what is left after an explosion... it does not touch him */
enum { CHIRAL_REACTION_UNKNOWN = -1, CHIRAL_REACTION_NONE = 0, CHIRAL_REACTION_FLINCH = 1, CHIRAL_REACTION_SMALL = 2, CHIRAL_REACTION_SHOCKWAVE = 5, CHIRAL_REACTION_STAGGER = 6, CHIRAL_REACTION_STAGGER_LONG = 7, CHIRAL_REACTION_DOWN = 8,
       CHIRAL_REACTION_BLOWN = 9, CHIRAL_REACTION_BLOWN_FAR = 10, CHIRAL_REACTION_BY_IMPACT = 11, CHIRAL_REACTION_BLOWN_ON_FOOT = 12 };   /* ChAttack.reaction */
typedef struct ChAttack {                           /* never changes */
    uint32_t kind;                                  /* CHIRAL_ATTACK_*; 0 in CHIRAL_EV_HIT: there it is not known */
    uint32_t flags;                                 /* CHIRAL_ATTACK_BY_SAM, POINT, DIR */
    uint32_t type;                                  /* the game's own number (reference\attacks.txt in the SDK has the names); 0 = not known */
    int32_t reaction;                               /* CHIRAL_REACTION_*: what this type of attack does to Sam, from the game's own table */
    uint64_t attacker, weapon;                      /* ids for entity_info(); 0 = not known, or Sam (look at BY_SAM) */
    uint32_t attacker_kind;                         /* CHIRAL_KIND_*, only if attacker is not 0 */
    int32_t part;                                   /* HIT: the game's number of the part of the body; -1 = not known */
    double pos[3], end[3];                          /* SHOT: where it comes from. BLAST: its middle. BLOW: the two ends of what swings (the same point for a kick) */
    double point[3];                                /* where it touches (of a BLAST, its middle): only in CHIRAL_EV_HIT and CHIRAL_STRUCK */
    float dir[3];                                   /* where it goes or pushes, one meter long */
    float speed;                                    /* SHOT: meters per second */
    float radius;                                   /* BLAST and BLOW: how far it reaches around pos and end */
    uint32_t reserved[3];
} ChAttack;

typedef struct ChEvent {
    uint32_t size;
    uint32_t kind;                                  /* one CHIRAL_EV_* */
    uint64_t frame;
    uint64_t flags, flags_before;                   /* STATE: state_flags() now and before */
    uintptr_t sam;                                  /* SAM: the new entity, 0 = gone. Forget what you kept about the old one */
    double from[3], to[3];                          /* SAM_TELEPORTED: he moved 5 m or more between two frames */
    ChMod by;                                       /* SAM_TELEPORTED: the mod that called sam_teleport(); 0 = the game, or a mod outside Chiral */
    uint32_t reserved;
    int32_t online, online_before;                  /* ONLINE: CHIRAL_ONLINE_* now and before */
    ChStructure structure;                          /* STRUCTURE: another player's structure appeared on the map, at any distance. The ones that were already there when the map
                                                       loaded are not told: ask structures_near() */
    uint32_t what;                                  /* ENTITY: APPEARED or GONE. HEALTH: HURT, HEALED, FELL or DIED. SAVE: SAVED, SAVE_FAILED, LOADED or LOAD_FAILED. ACTOR: READY, ARRIVED, BLOCKED, REMOVED or STRUCK */
    float health_before;                            /* HEALTH and HIT. -1 = not known */
    ChEntity entity;                                /* ENTITY: people, creatures and machines within 300 m of Sam (gone = also farther than 330 m). It is looked at twice per second.
                                                       When Sam changes (CHIRAL_EV_SAM), forget them all: they are told again. Ask entities_near() once for those already
                                                       there when you start to listen. HEALTH: those, and Sam, ten times per second; when GONE, as it was last seen. HIT: who was hit, one frame later */
    ChHit hit;                                      /* HIT: health_before and entity.health tell what it lost. Falls and poison are not hits: use HEALTH */
    ChHandle actor;                                 /* ACTOR: which one. Only its own mod is told, and `by` is that mod */
    int32_t reason;                                 /* ACTOR, REMOVED: CHIRAL_ACTOR_ERR_*, like ChActorState.reason */
    uint32_t state_before;                          /* ORDER: its state before, 0 = it was not on the list */
    ChOrder order;                                  /* ORDER: an order changed its state (accepted, delivered, failed...). Looked at once per second. Those already there when a game loads are not told */
    ChAttack attack;                                /* ATTACK: told once, when it starts, one frame later. Up to 64 in each frame. HIT: what is known about the attack. ACTOR, STRUCK: the one that reached your character */
} ChEvent;                                          /* new fields go at the end */
typedef void (*ChEventFn)(const ChEvent* ev, void* user);
/* H13: messages from one mod to another, in C++ or in Lua. */
enum { CHIRAL_MSG_BYTES = 0, CHIRAL_MSG_TEXT = 1, CHIRAL_MSG_NUMBERS = 2 };   /* TEXT: UTF-8. NUMBERS: an array of double (a mod in Lua gets them as numbers) */
typedef struct ChMessage {
    uint32_t size;
    uint32_t type;                                  /* CHIRAL_MSG_* */
    ChMod from;
    ChMod to;                                       /* 0 = it was sent to everyone */
    const char* from_id;
    const char* topic;
    const void* data;                               /* valid only during the call: copy what you keep. There is always a 0 after the last byte */
    uint32_t data_size;                             /* in bytes, without that 0. Check it before reading: another mod wrote it */
    uint32_t reserved;
    uint64_t frame;
} ChMessage;                                        /* new fields go at the end */
typedef void (*ChMessageFn)(const ChMessage* msg, void* user);
enum { CHIRAL_TP_OK = 1, CHIRAL_TP_OFF = 0, CHIRAL_TP_THREAD = -1, CHIRAL_TP_NO_SAM = -2, CHIRAL_TP_STATE = -3, CHIRAL_TP_MOUNTED = -4,
       CHIRAL_TP_BUSY = -5, CHIRAL_TP_ARG = -6, CHIRAL_TP_FAR = -7, CHIRAL_TP_FAILED = -8 };
#define CHIRAL_TP_ANY_DISTANCE 1u
#define CHIRAL_TP_GROUND       2u                  /* put him on the ground at pos, if ray() finds it from 2 m above to 50 m below; if not, CHIRAL_TP_FAILED and he does not move */

/* H8: hooks that several mods can share. */
typedef struct ChHook {                             /* start with ChHook h = { sizeof(h) }; */
    uint32_t size;
    uint32_t flags;                                 /* 0 */
    const char* target;                             /* a name for sig_resolve() ("Name" or "<mod id>:Name") or, with a '/', for symbol(); NULL = use address */
    uintptr_t address;                              /* the start of a function (or of an instruction), in the game or in a DLL */
    void* detour;                                   /* your function, with the same arguments as the original */
    void** original;                                /* a variable of yours, one per hook, that lives as long as the game (to install a hook again after removing it, use another). ALWAYS call the original through it: Chiral changes it when other mods come and go */
    int32_t priority;                               /* higher runs first; the same: in load order */
    uint32_t reserved;                              /* 0 */
} ChHook;
enum { CHIRAL_HOOK_OFF = 0, CHIRAL_HOOK_ARG = -1, CHIRAL_HOOK_NOT_FOUND = -2, CHIRAL_HOOK_PROTECTED = -3, CHIRAL_HOOK_BUSY = -4, CHIRAL_HOOK_FAILED = -5 };

typedef struct ChiralApi {
    uint32_t size;                                  /* sizeof(ChiralApi) as built by the framework */
    uint32_t abi;                                   /* CHIRAL_ABI */
    uint32_t (*base_version)(void);                 /* (major << 16) | (minor << 8) | patch */
    /* H1 */
    int (*is_ready)(void);                          /* 0 = still starting, 1 = ready, -1 = off for good (Enabled = off or no signatures) */
    uintptr_t (*game_base)(void);                   /* address DS2.exe is loaded at */
    const char* (*game_version)(void);              /* file version of DS2.exe, e.g. "1.10.89.0"; "?" until is_ready() == 1 */
    uintptr_t (*sig_resolve)(const char* name);     /* address of a named signature, 0 if missing or not ready: "Name" for the ones in Chiral\Signatures,
                                                                   "<mod id>:Name" for the ones in Chiral\Mods\<mod>\signatures.ini (ready before ChiralMod_Load; see docs\guide.md) */
    void (*log_text)(ChMod self, int level, const char* text);   /* CHIRAL_LOG_*; goes to Chiral\Chiral.log */
    /* b2: mods that know each other */
    int (*declare)(ChMod self, const char* version);            /* this mod's own version, e.g. "1.2.0" (digits first, then 0-9 A-Z a-z . + -);
                                                                   written in the log. Only the first call counts: it returns 1, later ones 0 */
    int (*require)(ChMod self, const char* what, const char* min_version);
                                                                /* what = "Chiral", "DS2" or the id of another mod. 1 = met; 0 = not met, and the log says
                                                                   in plain words what to update. The mod decides what to do then.
                                                                   "DS2" answers 0 until is_ready() == 1: ask after that. Another mod, 0 until its DLL has loaded
                                                                   (a mod in Lua counts from the start, even if its main.lua has not run yet). */
    const char* (*mod_version)(const char* mod_id);             /* version another mod declared; NULL if that mod has not connected
                                                                   (mods connect in any order: ask again later, not only at startup) */
    int (*publish)(ChMod self, const char* name, void* value);  /* shares a non-NULL pointer as "<mod id>/<name>" (name: no '/', up to 96);
                                                                   0 if that name is taken. It stays shared until the game closes. */
    void* (*lookup)(const char* full_name);                     /* "<mod id>/<name>" -> the pointer, or NULL. The mod id part ignores case,
                                                                   like mod ids do; the name part does not. */
    /* H2: frame, states and Sam. The reading functions work from any thread and answer 0 (or -1) when something is unknown. */
    int (*feature)(const char* name);                           /* "frame", "states", "ship", "screen", "sam", "action", "input", "symbols",
                                                                   "mods" (the ones in Chiral\Mods finished loading), "mod_signatures", "binds", "notify", "config", "lua", "hide", "events", "teleport", "hooks", "online", "structures", "messages", "sounds", "entities", "health", "hits", "enemies", "weather", "orders", "cargo", "saves", "actors", "walk", "camera", "rays", "texts", "load", "data", "attacks", "bones" or "marks":
                                                                   1 = works, 0 = not yet, -1 = off: in this game version, in Chiral.ini, or because it failed in this session (or unknown name).
                                                                   If one is off, only that one is: the rest keeps working. */
    ChHandle (*on_frame)(ChMod self, ChFrameFn fn, void* user, int priority);
                                                                /* calls fn once per frame in the game's own thread, after its entity
                                                                   manager; higher priority first (0 is fine). It also runs in menus, pauses
                                                                   and loading screens: look at state_flags(). It may be called before
                                                                   is_ready() == 1. If fn crashes, only that fn is turned off. 0 = error, or no "frame" */
    int (*cancel)(ChMod self, ChHandle h);                      /* 1 = done: it is not called any more from the next frame on.
                                                                   From another thread, a call already running may still be finishing. */
    uint64_t (*state_flags)(void);                              /* CHIRAL_ST_* bits; 0 = unknown, or nothing to tell (title screen). It can also be 0 with Sam in the world: with the backpack open, in
                                                                   a hot spring, rebuilding, choosing gear... PLAYING is off there too */
    int (*state_raw)(int which, uint64_t* out);                 /* CHIRAL_RAW_*; 1 = read, 0 = unknown */
    uintptr_t (*sam_entity)(void);                              /* Sam's entity (DSPlayerEntity), or 0 while there is none (title, loading).
                                                                   It changes when a save loads: ask every frame, do not keep it */
    int (*sam_position)(double out[3]);                         /* x, y, z in meters (z = height); 0 = unknown */
    int (*sam_action)(void);                                    /* what Sam's body is doing: 1 normal, 3 monorail, 6 using a structure,
                                                                   14 vehicle, 15 zipline, 21 falling, 29 riding a carrier ...; -1 = unknown */
    uintptr_t (*symbol)(const char* name);                      /* a function or variable of the game by the engine's own name, e.g.
                                                                   "EntitySymbols/GetHealth" (list: DevMode, Chiral\Dump). 0 until feature("symbols")
                                                                   == 1 (some seconds after start), if there is no such name, or if the function is empty in this game
                                                                   version. The engine does not tell the arguments: a wrong call crashes the game. */
    /* H3: every pad (DualSense, DualShock 4, Xbox and emulated), the keyboard and the mouse buttons. feature("input"). Any thread. All mods see the
     * same values during one frame. While the game window is not in front, everything is up; what was already held when a pad connects or the
     * player comes back to the game does not count until released. They also work in menus: look at state_flags().
     * Outside the game's thread they are the values of the last frame. Without the "frame" feature they are live, and nothing is ever "pressed" or "released". */
    int (*input_state)(ChInput* out);                           /* set out->size first. 1 = filled, 0 = not available yet (zeros) */
    int (*key_state)(uint32_t code);                            /* CHIRAL_KEY_* bits of a key or mouse button. The first call for a code answers 0 and starts
                                                                   watching it, so call it every frame, not only sometimes */
    ChHandle (*on_input)(ChMod self, ChInputFn fn, void* user, uint32_t kinds);
                                                                /* calls fn for each press and release, in order, in the game's thread, before the on_frame
                                                                   functions. kinds = CHIRAL_IN_* mask. Stop it with cancel(). 0 = error, or no "frame" */
    int (*game_focused)(void);                                  /* 1 = the game window is in front */
    /* H4. In a frame the order is: on_input, bind, run, timer, on_frame. All of them run in the game's thread and stop with cancel(). Cancelled from the
     * game's thread, a function is never called again; from another thread, one call may still be finishing: free its `user` from a run().
     * If one crashes, only that one is turned off. run, timer and bind answer 0 without the "frame" feature (asked before
     * is_ready() == 1 they may answer a number and never run if it turns out to be off).
     * Call Chiral with at least 48 KB of stack free: with less, it raises a stack overflow in your function instead of closing the game.
     * A mod that crashed keeps its other functions and its own hooks: if a part of it depends on the one that failed, catch the crash yourself and clean up. */
    ChHandle (*run)(ChMod self, ChRunFn fn, void* user);        /* calls fn once, in the next frame. From any thread: the way into the game's thread */
    ChHandle (*timer)(ChMod self, ChRunFn fn, void* user, uint32_t delay_ms, uint32_t repeat_ms);
                                                                /* after delay_ms, then every repeat_ms (0 = only once). Real time: it also runs in pauses. At most
                                                                   once per frame; time lost in a stutter is not made up for */
    ChHandle (*bind)(ChMod self, const ChBind* b, ChBindFn fn, void* user);
                                                                /* a shortcut the player can change in Chiral\Binds.ini. When two complete at the same time, the bigger
                                                                   one wins (L1+R2 over R2), also between mods. A plain L1 still acts before L1+R2: use
                                                                   CHIRAL_BIND_ON_RELEASE for it. The game still receives the buttons, unless `hide` or CHIRAL_BIND_HIDE_KEYS. 0 = error (see the log) */
    int (*notify)(ChMod self, const char* text, float seconds); /* a line of text over the game, with the mod's name; from any thread. 1 to 10 seconds, 0 = 3. A new one
                                                                   replaces the same mod's (for a text that stays, or more than one, text_set()). Not shown in photo mode or while the game is not in front (it is not
                                                                   kept for later). 1 = queued, 0 = no room or not available. Not visible in exclusive full screen */
    /* H5: the settings of each mod: config.ini in its folder in Chiral\Mods, or Chiral\Config\<id>.ini for a separate .asi. Do not ship that file: Chiral creates it
     * and keeps what the player wrote. The file is read the first time; later these only use memory and another thread writes it. From any thread.
     * key: "name" or "Section.name" (letters, digits, '-' and '_'). Values are UTF-8 text in one line, up to 1024 bytes, without ';'. */
    int (*config_get)(ChMod self, const char* key, const char* def, char* out, uint32_t cap);
                                                                /* copies the value with its final 0 (cut if it does not fit) and answers its whole length; -1 = bad key,
                                                                   mod or def. If it is not in the file, it is added with def, so the player sees what can be changed */
    double (*config_num)(ChMod self, const char* key, double def);  /* the same as a number; on, yes and true = 1; off, no and false = 0; anything else = def */
    int (*config_set)(ChMod self, const char* key, const char* value);  /* 1 = done. NULL = delete the line */
    int (*config_set_num)(ChMod self, const char* key, double value);
    /* H6: from any thread, also before is_ready(). Stop them with cancel(). The log says how each kind of pad is covered ("Input hide: ..."). */
    ChHandle (*input_hide)(ChMod self, const ChHide* hide);     /* 0 = refused (the log says why) or InputHide = off in Chiral.ini */
    ChHandle (*input_block)(ChMod self, uint32_t what, uint32_t keep_ms);
                                                                /* CHIRAL_BLOCK_*: the game gets nothing, for your own menus. While it lasts CHIRAL_ST_MODAL is on and PLAYING off, so other
                                                                   mods keep quiet too; use when = CHIRAL_ST_MODAL for the shortcuts of your menu. Call input_keep() on every frame your menu
                                                                   is on screen: without it for keep_ms (0 = 3000; 500 to 10000) the game gets its input back. After cancel(), what is still
                                                                   pressed does not reach the game until let go. The player can always end it: Options + Create, or Esc, for 3 seconds. After that, 0 for 3 seconds, and for as long
                                                                   as you keep asking without a pause of one second */
    int (*input_keep)(ChMod self, ChHandle block);              /* 1 = still blocked; 0 = it ended: close your menu */
    uint32_t (*input_cover)(void);                              /* CHIRAL_COVER_*: what the game has read through Chiral in the last second. Before opening a menu that uses input_block, check
                                                                   that the pad in use is covered; doors open after the first block, hide or wheel listener, once Sam has been playable */
    /* H7 */
    ChHandle (*on_event)(ChMod self, uint32_t kinds, uint64_t state_mask, ChEventFn fn, void* user);
                                                                /* fn runs on the game's thread. kinds = CHIRAL_EV_* mask. state_mask: the states you care about, 0 = any */
    int (*sam_teleport)(ChMod self, const double pos[3], const double* yaw, uint32_t flags);
                                                                /* moves Sam there; CHIRAL_TP_*. Only on the game's thread, while he can move, on foot, and once per second. yaw: radians, 0 = towards +x,
                                                                   NULL = as he is. It does not look for the ground, and a carrier he is pulling stays behind. More than 200 m away needs
                                                                   CHIRAL_TP_ANY_DISTANCE: the ground may not be loaded there yet */
    /* H8: from ChiralMod_Load or your own thread, not while playing. */
    ChHandle (*hook_install)(ChMod self, const ChHook* hook, int* error);
                                                                /* 0 = refused: *error (it can be NULL) is a CHIRAL_HOOK_* and the log says why. PROTECTED: other mods check
                                                                   that code byte by byte. Chiral cannot catch a crash inside your detour: be careful there */
    int (*hook_remove)(ChMod self, ChHandle hook);              /* the same as cancel() */
    int (*hook_foreign)(uintptr_t address, char* module, uint32_t module_size);
                                                                /* 1 = that code starts with a jump into another module (its name goes to module, which can be NULL) */
    /* H11: read only */
    int (*online_state)(void);                                  /* CHIRAL_ONLINE_*: whether the game is logged in to its online service now. From any thread */
    int (*structures_near)(ChMod self, const double pos[3], double radius, uint32_t origins, ChStructure* out, uint32_t max);
                                                                /* the structures the game has on the map around pos, nearest first. origins: a mask, 1u << CHIRAL_ORIGIN_*; 0 = all. Fills up to max and
                                                                   answers how many there are; -1 = not now (no map, busy for a moment, or not the game's thread). Not for every frame: once per second is plenty */
    /* H13 */
    int (*send)(ChMod self, const char* to, const char* topic, uint32_t type, const void* data, uint32_t data_size);
                                                                /* sends a message to the mod `to` (NULL = to every other mod that listens). It arrives at the start of the next frame, in the
                                                                   game's thread, in the order sent. From any thread; the data is copied (up to 64 KB). topic: up to 96 letters without spaces;
                                                                   start yours with your mod's id. 1 = queued, 0 = refused: something is not valid, that mod is not here, or 500 are waiting */
    ChHandle (*on_message)(ChMod self, const char* topic, ChMessageFn fn, void* user);
                                                                /* fn gets the messages with that topic (exact; NULL = all) sent to this mod or to everyone. Stop it with cancel() */
    uint32_t (*sound_play)(ChMod self, const char* name, const double pos[3]);
                                                                /* plays a sound of the game by its name (reference\sounds.txt in the SDK), or by its Wwise event number as "#4177125866". pos: where
                                                                   it comes from, NULL = where the player listens. Answers its number, or 0 = it did not play: many sounds are only loaded in some
                                                                   places. Only on the game's thread. A sound that repeats goes on until sound_stop().
                                                                   A mod has 31 places at once: one more takes the oldest, and moves what still sounds there */
    int (*sound_stop)(ChMod self, uint32_t playing, uint32_t fade_ms);   /* only sounds this mod started. playing 0 = all of them. 1 = done.
                                                                   They also stop by themselves if a function of the mod crashes. With a fade, only its last 256 are known */
    /* read only, and only on the game's thread. -1 = not now (no Sam, busy for a moment, another thread, or off). Do not ask on every frame: once or twice per second is plenty */
    int (*entities_near)(ChMod self, const double pos[3], double radius, uint64_t kinds_low, uint64_t kinds_high, ChEntity* out, uint32_t max);
                                                                /* nearest first, without Sam. kinds: masks of CHIRAL_KIND_LOW() and CHIRAL_KIND_HIGH(); both 0 = people, creatures and machines. Fills up to max, answers how many there are */
    int (*enemy_info)(ChMod self, uint64_t id, ChEnemy* out);               /* what that enemy is doing. 1 = read, 0 = it has no AI Chiral can read (BTs, for now), or it is gone */
    int (*entity_info)(ChMod self, uint64_t id, ChEntity* out);             /* the same one again, by its id. 1 = found, 0 = it is gone. id 0 = Sam. Fine on every frame for a few */
    int (*world_info)(ChMod self, ChWorld* out);                            /* weather and time of day. 1 = something was read (look at flags) */
    int (*orders_list)(ChMod self, uint32_t state, ChOrder* out, uint32_t max);  /* the orders in that state (CHIRAL_ORDER_*; 0 = all but the hidden ones). Many can be active: look at display. Fills up to max, answers how many there are */
    int (*cargo_near)(ChMod self, const double pos[3], double radius, ChCargo* out, uint32_t max);
                                                                /* pieces of cargo, nearest first; pos NULL = only what goes with Sam (with_sam 1 or 2). With the session online some may come from other players:
                                                                   Chiral does not tell */
    /* characters. All but cancel(), only on the game's thread */
    ChHandle (*actor_create)(ChMod self, const ChActor* actor, int* error);     /* 0 = refused, and *error (it can be NULL) says why: CHIRAL_ACTOR_*. The first time the game can stop for some seconds */
    int (*actor_state)(ChMod self, ChHandle actor, ChActorState* out);          /* 1 = filled */
    int (*actor_place)(ChMod self, ChHandle actor, const double pos[3], const double* yaw);  /* CHIRAL_ACTOR_OK, or why not. It stops walking. yaw NULL = as it is */
    int (*actor_play)(ChMod self, ChHandle actor, int animation, int loop);     /* CHIRAL_ACTOR_OK, or why not. 0 is the idle one. The game blends from the one before.
                                                                   Without loop, it plays once and she goes back to 0 */
    int (*actor_show)(ChMod self, ChHandle actor, int visible);                 /* CHIRAL_ACTOR_OK, or why not */
    /* H14 */
    int (*actor_walk_to)(ChMod self, ChHandle actor, const double pos[3], const double* yaw, float max_speed, uint32_t flags);
                                                                /* it goes there in a straight line, on the ground: walks or runs according to how far it is, stops, and turns to yaw (NULL = as it comes).
                                                                   max_speed: meters per second, 0.5 to 5.55 (another number is ERR_ARG); 0 = 5.55; below 2.1 it never runs. pos can be up to
                                                                   60 m from Sam when you ask (ERR_FAR). Call it again at any time to change where it goes: for something that moves,
                                                                   10 or 20 times per second is fine. A wall, a step or a hole stops it: after 1.5 s it appears at pos, and so it does if pos is more than 40 m away, or once
                                                                   under or over it if it is 3 m higher or lower. It also appears there if it is more than 2 m from pos and has not moved 1 m in 3 s, however often you ask again. That is ARRIVED too. With CHIRAL_WALK_NO_SNAP it stays where it is, BLOCKED; if you keep asking, it tries again and is BLOCKED again every few seconds.
                                                                   It goes around Sam (about 0.9 m) and the floating carrier tied to him (about 1.4 m). If pos is inside, it stops next to them, and that is ARRIVED. Once there, it steps aside if they come at
                                                                   it: no event tells that, but walk says WALKING meanwhile. It has no body: Sam still goes through it if he is quick. CHIRAL_WALK_THROUGH turns all this off. actor_place() and actor_play() cancel it. Asking again
                                                                   for the place where it already is does not tell ARRIVED twice. CHIRAL_ACTOR_OK, or why not */
    int (*camera)(ChCamera* out);                               /* where the player looks from, as of the last frame. 1 = read, 0 = not now. Any thread, but better the game's */
    int (*world_to_screen)(const double pos[3], float xy[2]);   /* 1 = that place is on the screen; 0 = out of it, or behind; -1 = unknown. xy: 0, 0 top left to 1, 1 bottom right (also filled when out of
                                                                   the screen but not behind). It does not know if something is in front: ask ray() */
    int (*ray)(ChMod self, const double from[3], const double to[3], uint32_t flags, ChRayHit* out);
                                                                /* the first solid thing between two points, up to 200 m: what stops a person walking. It is not what blocks a bullet or the view. Outside the part
                                                                   of the world that is loaded it answers 0. It ignores Sam and what he carries, and characters
                                                                   made by mods have no body. 1 = it hits, 0 = free, -1 = not now, or more than 64 in this frame. flags 0; out can be NULL. Only on the game's thread */
    int (*ground)(ChMod self, const double pos[3], double up, double down, double* z);
                                                                /* the height of the ground from up meters above pos to down meters below; both 0 = 2 and 50. Answers like ray(), and counts as one */
    int (*text_set)(ChMod self, uint32_t id, const char* text, const ChText* where);
                                                                /* a text that stays on the screen. id: 1 to 16, yours; the same id changes it. Up to 200 letters and 4 lines (\n); a line wider than the screen is split. text NULL = remove it; and id 0, all of them.
                                                                   where NULL = the same place as before (a new text needs it). 64 among all mods, 8 of them on WORLD or ACTOR. From any thread; 1 = done. Like notify(), not in photo mode, cutscenes,
                                                                   loading, exclusive full screen or with the game behind another window */
    int (*sam_info)(ChMod self, ChSam* out);                    /* 1 = something was read (look at flags), 0 = not now. Any thread, but better the game's */
    int (*data_get)(ChMod self, const char* key, void* out, uint32_t cap);
                                                                /* what your mod kept with data_set(), also in other sessions. Answers its whole size and copies up to cap bytes; -1 = there is none. From any thread */
    int (*data_set)(ChMod self, const char* key, const void* data, uint32_t size);
                                                                /* keeps any bytes in Chiral\Data\<id>.dat: up to 64 KB each, 256 keys and 1 MB in all. key: 1 to 64 letters, digits, '.', '-' or '_'. data NULL = delete.
                                                                   Another thread writes the file, one or two seconds later: what you keep at the very moment the game closes can be lost. 1 = done, 0 = no room, or the file cannot be written. One file for all the saved games of the player. For what the player can change, use config_set() */
    int (*mods_list)(ChModInfo* out, uint32_t max);             /* the mods connected to Chiral. Fills up to max, answers how many there are. Any thread */
    /* bodies. Only on the game's thread */
    int (*entity_bones)(ChMod self, uint64_t id, ChBone* out, uint32_t max);    /* where the bones of a person, a creature or a machine are now; id 0 = Sam. Fills up to max, answers how many there are (up to 512).
                                                                   0 = it has none that can be read now (far away, or another kind of body); -1 = not now. It costs more than entity_info(): ask for the ones you need */
    int (*actor_bones)(ChMod self, ChHandle actor, ChBone* out, uint32_t max);  /* the same, of one of your characters */
    int (*enemy_mark)(ChMod self, uint64_t id);                 /* puts the scanner's own icon over an enemy, as if Sam had scanned it: "bandit", "mech_soldier", "deng", "drone" and "baggage_dog". The game takes it away by itself.
                                                                   1 = it has it, 0 = the game does not take it now (too far from Sam, dead, another kind): try again later; -1 = off, not while playing, or more than 16 in this frame among all the mods */
} ChiralApi;

#define CHIRAL_HAS(api, fn) ((api) && (api)->size >= offsetof(ChiralApi, fn) + sizeof((api)->fn) && (api)->fn)

/* A Lua mod is the same folder with a main.lua (a folder can have both). It uses the global table `chiral`: see docs\\lua.md. */
/* A native mod is a folder: Chiral\Mods\<folder>\mod.ini (id, name, version, author, requires_chiral, requires_game) and main.dll (64 bits, built with /MT),
 * which exports ChiralMod_Load. It is called once, in its own thread, when is_ready() == 1. Return 0 to refuse loading: what it registered is dropped.
 * Nothing it registers is called before it returns, except the detours of hook_install(), which work at once. ChiralMod_Unload is optional and reserved: today nothing calls it. See examples\HelloHotkey. */
typedef int  (*ChiralModLoadFn)(const ChiralApi* api, ChMod self);
typedef void (*ChiralModUnloadFn)(void);

/* A loose .asi mod that wants to use the framework when present: from its own startup thread (never in DllMain),
 * look for the loaded module that exports "Chiral_Connect" (usually Chiral.asi) and call it. Returns NULL if the framework is too old. */
typedef const ChiralApi* (*ChiralConnectFn)(uint32_t abi, const char* mod_id, ChMod* out_self);

/* The same, already written: #define CHIRAL_LOOSE_ASI before including this file. It waits up to wait_ms for Chiral to be loaded and ready.
 * NULL = Chiral is not installed, is turned off, is too old or took longer. Never from DllMain: it waits. See examples\LooseAsi. */
#ifdef CHIRAL_LOOSE_ASI
#include <windows.h>
#include <psapi.h>
static const ChiralApi* Chiral_Find(const char* mod_id, ChMod* self, uint32_t wait_ms) {
    ULONGLONG t0 = GetTickCount64(); int off = 0; const ChiralApi* api = NULL; ChMod me = 0; static HMODULE m[2048];
    for (;;) {
        if (!api) {
            DWORD need = 0, i, n;
            if (K32EnumProcessModules(GetCurrentProcess(), m, sizeof(m), &need)) for (n = need / sizeof(m[0]), i = 0; i < n && i < 2048 && !api; i++) {
                HMODULE keep; ChiralConnectFn f;
                if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCWSTR)m[i], &keep)) continue;
                f = (ChiralConnectFn)(void*)GetProcAddress(keep, "Chiral_Connect");
                if (f) { api = f(CHIRAL_ABI, mod_id, &me); if (api && api->is_ready() < 0) { api = NULL; off = 1; } }   /* off: look for another copy */
                FreeLibrary(keep);
            }
        }
        if (api) { int r = api->is_ready(); if (r == 1) { if (self) *self = me; return api; } if (r < 0) return NULL; }
        if (off || GetTickCount64() - t0 >= wait_ms) return NULL;
        Sleep(100);
    }
}
#endif

#ifdef __cplusplus
}
#endif
#endif
