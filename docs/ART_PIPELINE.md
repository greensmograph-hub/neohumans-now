# Art pipeline

**Bodies** are baked from MakeHuman's base mesh and shape targets into one file, `assets/bodies/human.morph`, with 16 bones and a near and a far mesh. It keeps the targets, so `gfx/morph.cpp` builds any body from sliders while the game runs:

```
git clone --depth 1 https://github.com/makehumancommunity/makehuman
cmake --build build --target mhbake
./build/tools/mhbake/mhbake makehuman/makehuman/data assets/bodies
```

Which targets go in is listed in `tools/mhbake/mhbake.cpp`. Named bodies and their sliders are in `assets/data/creator.txt`. The mesh and targets are CC0. MakeHuman's own code is AGPL, so none of it may be copied here.

**Costumes** are painted by the body shader from the keys in `units.txt`: colours, mask style, emblem, pattern, sleeves, gloves, boots, cape. The hero creator changes those same values. Every key is listed in `assets/data/creator.txt`.

**Voxel models** (cars, trees, mecha and kaiju parts) are built in code in `src/client/looks.cpp`, and wearable parts (hair, headgear, capes, wings, weapons) in `src/client/parts.cpp`, with `Volume::box` and `Volume::ellipsoid`. Materials are in `src/voxel/materials.cpp`. `TintA` and `TintB` take a colour when drawn.

**Effects** are data, in `assets/data/effects.txt`.
