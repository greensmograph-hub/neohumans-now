# The hero creator

`src/creator` is the screen and the hero files. What can be chosen is data, and what it costs is decided by the combat rules (`combat/hero.h`).

| File | What it does |
|---|---|
| `hero.h` | a `Hero`, loading and saving, random heroes, the points check, the roster, `enlist()` |
| `creator.h` | the stage, the tabs, undo, saving |
| `pages.cpp` | one function for each page |
| `ui.h` | buttons, sliders, lists. Any other screen may use them |

A hero is the rules' `Build` (powers, traits, gear, stats, size, budget) plus a form, a body, a way of travel and a look. The look uses the same keys as a unit in `units.txt`.

`enlist()` checks the points, compiles the build into the combat rules and adds a unit called `hero:<id>`. From there it is an ordinary unit, at any size.

## Hero files

Plain text, one hero in each `.hero` file. The ready-made ones are in `assets/heroes`. A player's own are in `%APPDATA%\Neohumans\heroes` on Windows, `~/.local/share/neohumans/heroes` on Linux. Files from other people are safe to load: size is capped, unknown keys are dropped and numbers are kept in range.

## Adding choices

All in `assets/data/creator.txt`:

- `[body]` a preset body, `[form]` a kind of hero (human, robot, beast), `[level]` a points budget, `[theme]` a starting costume.
- `[travel]` a way of getting about. `engine` lists movement styles, best first, and the first one the engine has is used. `traits` and `gear` are what grants it.
- `[form]` with a `rig` is drawn from voxel parts instead of a body: War machine, Mecha and Walker. Any size works.
- `[worn]` what a piece of gear or a trait looks like on the hero.
- A new wearable part is a row in `src/client/parts.cpp`. It then shows up in the creator.

A new power, trait or weapon in `combat/data` appears by itself.
