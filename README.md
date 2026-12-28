# Roadworthy: the source code

Roadworthy is a rideable motorcycle for Fallout 4 (1.11.240 with F4SE 0.7.9, and 1.10.163 with F4SE 0.6.23), by ArliGames.
This is the source of `Roadworthy.dll`; one DLL runs on both versions of the game.

**To play, you don't need anything from here.** Get the mod from [its page on Nexus Mods](https://www.nexusmods.com/fallout4/mods/113013).
Questions and bug reports are welcome there too.

Each version here has its tag (`v1.0.0` and so on), with the source that version's DLL was built from. Some versions were
skipped here; the next one after them has all that changed in between.

## License

Read [NOTICE.txt](NOTICE.txt): who made it, what the license covers and what it doesn't. In short: this code is under the GNU General
Public License, version 3 ([LICENSE](LICENSE)), with the exceptions of CommonLibF4 ([EXCEPTIONS](EXCEPTIONS)) and the additional terms
in NOTICE.txt: keep the notice, name the author, don't pass it off as your own.

The mod's quest, texts, models, paints, pictures and sounds are not in here and not under that license.

## Libraries

In the versions used, each with its own license beside it:

| Folder | Library | License |
|---|---|---|
| `lib/commonlibf4` | libxse/commonlibf4, changed | GPL-3.0 with exceptions |
| `lib/commonlibf4/lib/commonlib-shared` | libxse/commonlib-shared, changed | GPL-3.0 with exceptions |
| `extern/spdlog` | gabime/spdlog 1.16.0 | MIT |

The first two were changed so that one DLL runs on both versions of the game. Part of the table of function numbers for 1.10.163
([OldIDs.h](lib/commonlibf4/lib/commonlib-shared/include/REL/OldIDs.h)) is from
[CommonLibF4 AV by LucaDotGit](https://github.com/LucaDotGit/CommonLibF4), which is based on CommonLibF4 NG by alandtse, under the same
license with the same exceptions. See [NOTICE.txt](NOTICE.txt).

## Building

Visual Studio 2022 (or its Build Tools) with C++, and CMake 3.24 or newer:

```
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

The result is `build/Release/Roadworthy.dll`.

The scripts in `tools` made the tables in `src` (`*.inc`) from the game's own models. They need Blender or the game's files; the DLL
builds without running them.
