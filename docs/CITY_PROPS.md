# City props

Run **City Props.cmd** from the checkout root after building Release. Pick a camera position with **1–4**. The launcher starts the regular mission on seed 7 with the camera over the selected objects. Heroes still start at their usual location. Press **Space** to pause, **G** to return to the selected hero, or use **F2** for Quick Battle. The same props appear in both modes.

```powershell
cmake -B build
cmake --build build --config Release -j4
build\tests\Release\neo_tests.exe city_set
build\tests\Release\neo_tests.exe utility_site
```

## Locations

| View | Map center (x, z) | What to try |
|---|---|---|
| 1 · Loading yard | 192, 49 | Move a powerhouse near the forklift and use Car Toss. Compare the heavier lift with nearby loose cargo. |
| 2 · Utility site | 213, 49 | Destroy the cyan cell. Its blast reaches the yellow generator. Scattered barrels can carry the blast farther. |
| 3 · Bank plaza west | 139, 93 | Walk past the yellow news box, then around the red call box. The call box blocks movement until destroyed. |
| 4 · Bank plaza east | 161, 93 | Move around the fountain or break it to clear the path. The flower tubs can be thrown. |

## Object catalog

| Prop | HP | Mass (kg) | Blocks movement | Throwable | Blast radius (m) |
|---|---:|---:|---|---|---:|
| Freight crate | 38 | 180 | Yes | Yes | — |
| Pallet stack | 18 | 80 | Yes | Yes | — |
| Cable reel | 50 | 320 | Yes | Yes | — |
| Forklift | 155 | 2400 | Yes | Yes | — |
| Gas rack | 32 | 270 | Yes | Yes | 4 |
| Site generator | 65 | 520 | Yes | Yes | 3 |
| Work barrier | 35 | 100 | Yes | Yes | — |
| Work light | 30 | 110 | No | Yes | — |
| Flux cell | 55 | 610 | Yes | Yes | 5 |
| Control desk | 35 | 210 | Yes | Yes | — |
| Relay mast | 70 | 450 | Yes | No | — |
| Call box | 45 | 250 | Yes | Yes | — |
| Lunch cart | 35 | 190 | Yes | Yes | — |
| Flower tub | 35 | 240 | Yes | Yes | — |
| Plaza fountain | 180 | 3200 | Yes | No | — |
| News box | 18 | 60 | No | Yes | — |

Blast radius describes destruction in place. Thrown-object impacts also use the attacking power's rules. Models break as whole props. The forklift is stationary, the terminal is scenery and the fountain has static water. Work lights use luminous materials. The game approximates movement obstacles with simple footprints.

## Reference review

Rechecked the [60-site inventory](ARCHIVE_REVIEW.md) from the [Freedom Force Fansites Backup](https://archive.org/details/FF-Fansites) for map, object, scenery and vehicle entries. Reviewed 85 JPEG map previews under `FRP_Mods_2/maps` as thumbnails, including dock interiors, a mining colony, a science-fiction base, a library, streets and caves.

| Archive lead | Design takeaway |
|---|---|
| Warehouse and dock previews | Group cargo beside a recognizable piece of machinery. Leave room between the two work areas. |
| Carrier, mining and base previews | Use work lights, a terminal and a brighter energy source to separate hazards from ordinary equipment. |
| FRP Mods London and airfield map listings | Use small civic landmarks to distinguish a plaza from an industrial district. |
| Renegade Victory map pack | Garden furniture and different debris materials give a public area its own character. |
| New Power Inc. truck package | Separate vehicle parts and damage variants suggest a future damaged state between intact and destroyed. |

The models are original voxel geometry. No archived models, textures, map layouts, scripts or executables are bundled. Future candidates include a loading dock gate, a hedge section, a cargo truck with a damaged state and modular airfield perimeter fencing.

## Implementation

- [Geometry](../src/client/street_props.cpp) uses a 12.5 cm grid with ground-centered pivots.
- [Prop definitions](../src/world/world.cpp) set navigation, durability, throwing and blast behavior.
- [City placement](../src/world/city.cpp) keeps the previous random draws for the yard. Existing barrels and dumpsters that conflict with the new stations are removed.
- [World tests](../tests/world_test.cpp) check geometry, spacing and navigation. The [game test](../tests/game_test.cpp) triggers the utility-site chain reaction.
