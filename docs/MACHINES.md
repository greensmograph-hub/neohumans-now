# Vehicles and robots

The machines' side of [creatures](CREATURES_GUIDE.md): a design is a short recipe, and the model, weight, health,
armor, speed and weapons all follow from it. No model files.

| Where | What it does |
|---|---|
| `assets/data/machines.txt` | the designs that come with the game |
| `src/motor/machine.h` | the recipe, its file format, random designs and mutations |
| `src/motor/build.cpp` | recipe to voxels, for vehicles and for walkers, and what it weighs |
| `src/motor/nature.cpp` | recipe to stats, and into the combat rules and the game's units |
| `src/client/motors.cpp` | rigs for drawing them, putting them in a battle, and the factions' own vehicles |
| `src/garage` | the creator on screen |

## Adding a design

Make it in the game (Registry, Garage), press Save and copy the block from the `.machine` file into `machines.txt`.
`frame` is `wheels`, `bike`, `tracks`, `skimmer`, `copter`, `jet` or `walker`. `size` is the length of a vehicle or the
height of a walker, in metres. `body`, `gun`, `mount`, `gadget`, `head` and `arms` are numbers into the name lists at
the top of `machine.cpp`, so only add to the end of those lists. A number out of range is brought into range.

## In a battle

Each design is a unit, `machine:ID`. A piloted one has seats and works like any vehicle: it can be boarded, taken and
wrecked. A robot has none and thinks for itself.

Saved designs are in `%APPDATA%\Neohumans\machines` on Windows and `~/.local/share/neohumans/machines` on Linux, with
`army.txt` beside them saying which the campaign army's truck, tank and gunship look like. That swap is looks only.
A campaign battle also gives the other faction a truck and a tank of its own (`Skirmish::maker`), in its colors.

## Seeing them

```
neohumans --garage designs              the creator, on one page: designs, build, arms, paint
neohumans --garage build --machine comet
```
