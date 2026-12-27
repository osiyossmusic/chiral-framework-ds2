# Chiral Framework

A framework for **Death Stranding 2: On the Beach** (PC) mods written in C++ or Lua: game states, input, rebindable hotkeys, on-screen notices, per-mod settings and shared hooks.

**It changes nothing on its own.** Install it if a mod you want asks for it, or if you want to make mods. It never sends or changes anything online.

- Version: **1.0.0** ([what is in it](CHANGELOG.md)). Tested on Windows with the Steam version of the game, 1.10.89.0.
- [Guide for players and mod authors](docs/guide.md) · [Lua reference](docs/lua.md) · [Examples](examples)

## Players

You need the ready-made download, not this source code: [Chiral Framework on Nexus Mods](https://www.nexusmods.com/deathstranding2onthebeach/mods/132).

To install it, close the game and copy `Chiral.asi` and the `Chiral` folder next to `DS2.exe`. You also need an ASI loader; the download includes the [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader). If you already have one, keep yours. No game file is modified.

## Mod authors

A Lua mod is one folder with `mod.ini` and `main.lua`, no compiler needed. This is a whole `main.lua`:

```lua
chiral.bind("hello", "pad L1+DpadUp, key LeftCtrl+L", function()
  chiral.notify("Hello from my mod!", 3)
end)
```

Start with [your first mod in ten minutes](docs/guide.md#your-first-mod-in-ten-minutes). C++ mods only need [`src/chiral.h`](src/chiral.h), where every function is explained. The guide speaks of the SDK, a separate download in the [releases](https://github.com/osiyossmusic/chiral-framework-ds2/releases); there, that header is in `include`.

New functions are only added at the end of the API: a mod built for 1.0 keeps working with later versions of Chiral. What the guide marks as experimental may change.

## Build it

Windows, Visual Studio 2022 or its Build Tools with "Desktop development with C++". Then run:

```
src\build.bat
```

It builds Lua and MinHook the first time and leaves `src\Chiral-1.0.0.asi`; rename it to `Chiral.asi`. The game is not needed to build.

SHA-256 of the published `Chiral.asi` 1.0.0:

```
7a73f4f78ea55ff1b175f2b90d1d9c247013809773cdf3e03d7aea3c9f47786f
```

If you build it yourself, your file will have another SHA-256, and that is expected: the compiler (MSVC 14.44) also uses the path of the folder, which changes the order of some functions. This same source, built in the folder where the release was made, gives exactly that SHA-256.

| Folder | What is in it |
|---|---|
| `src` | The framework. `chiral.h` is the public header; `Signatures`, what Chiral looks for in the game; `lua`, Lua 5.4.8 with small changes |
| `examples` | Six small mods, in Lua and C++ |
| `docs` | The guide and the Lua reference |
| `third_party` | MinHook and the licenses of other software |

The comments inside the source are in Spanish, and some name internal notes and tests that are not in this repository. The public header, the guide and the examples are in English.

## Problems and ideas

Open an [issue](../../issues). For a problem, paste `Chiral\Report.txt` and attach `Chiral\Chiral.log`: both stay on your PC until you send them. If the problem is in a mod made with Chiral, ask its author first.

`Report.txt` has versions (Chiral, the game and Windows), the names of your mods and ASI files, and the last warnings. Read both files before you send them: issues are public.

Pull requests are not merged here: this repository receives finished versions. Open an issue and tell what you would change.

## License

- Chiral Framework is free software under the [GNU LGPL, version 3](COPYING.LESSER). If you share a modified version, share its source code under the same license, keep the credits and say what you changed.
- What you copy into your mod (`chiral.h`, the examples and the signature files) is [MIT](LICENSE-MIT.txt). Your mod is yours, under the license you choose.
- Summary: [LICENSING.md](LICENSING.md).

## Credits

By Osi & Yoss Music. AI tools helped to study the game and wrote the code and the documentation, following the author's instructions; the author tested the versions in the game.

[MinHook](https://github.com/TsudaKageyu/minhook) by Tsuda Kageyu, [Lua](https://www.lua.org/) by PUC-Rio, [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) by ThirteenAG.

Not affiliated with Kojima Productions or Sony Interactive Entertainment. No files or assets of the game are included: Chiral finds the game's functions with short byte patterns and with the names the game itself exposes.
