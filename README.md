# Neohumans

A superhero real-time strategy game: Freedom Force fights, Commandos sneaking and Command & Conquer
controls in a city that breaks. Written in C++20 on its own engine. The only outside material is the
MakeHuman body mesh.

![Old Brine comes ashore](docs/img/kaiju.png)

## Build and play

You need CMake 3.16 or newer and a C++20 compiler.

| | First |
|---|---|
| macOS | `xcode-select --install` and `brew install cmake` |
| Linux | `sudo apt install build-essential cmake libx11-dev` |
| Windows | Visual Studio 2022 with the C++ workload |

```
cmake -B build
cmake --build build -j4
./build/src/app/neohumans          # Windows: build\src\app\Release\neohumans.exe
```

`--demo` lets the battle play itself, `--seed 42` builds another city, `--map forest` (or `desert`, `mountains`, `coast`) goes out into the country, `--help` lists the rest. Press **H** in the game for the controls.

## For anyone working on it

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): the modules, the rules between them, and how to add things
- [docs/CAMPAIGN_OVERHAUL.md](docs/CAMPAIGN_OVERHAUL.md): where the campaign is going, and who is building which part
- [CHANGELOG.md](CHANGELOG.md): what is new in each version, and where the version number comes from
- [docs/ART_PIPELINE.md](docs/ART_PIPELINE.md): bodies, costumes, voxel models and effects

Bodies are made from the MakeHuman base mesh and targets, which the MakeHuman project releases as
[CC0](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.ASSETS.md). No MakeHuman code is included.
