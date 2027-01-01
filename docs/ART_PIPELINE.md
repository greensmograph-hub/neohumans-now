# Art pipeline

**Bodies** (`assets/bodies/*.body`) are baked from MakeHuman's base mesh and shape targets to about 1,000 triangles and 16 bones:

```
git clone --depth 1 https://github.com/makehumancommunity/makehuman
cmake --build build --target mhbake
./build/tools/mhbake/mhbake makehuman/makehuman/data assets/bodies
```

The shapes are listed in `tools/mhbake/mhbake.cpp`. The mesh and targets are CC0. MakeHuman's own code is AGPL, so none of it may be copied here.

**Costumes** are painted by the body shader from the keys in `units.txt`: colours, mask style, emblem, pattern, sleeves, gloves, boots, cape. A hero creator only has to change those values.

**Voxel models** (cars, trees, mecha and kaiju parts, hair, weapons) are built in code in `src/client/looks.cpp` with `Volume::box` and `Volume::ellipsoid`. Materials are in `src/voxel/materials.cpp`. `TintA` and `TintB` take a colour when drawn.

**Effects** are data, in `assets/data/effects.txt`.
