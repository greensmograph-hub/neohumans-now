# How Neohumans is put together

```
app ── lair ── creator ── client ──┬── beast ── game ──┬── world ── nav, voxel
                                   │                   └── combat (rules boundary)
                                   ├── gfx ── platform
                                   └── audio ── platform            everything uses core
```

| Module | Owns | Start reading at |
|---|---|---|
| `core` | maths, random numbers, the text data format, worker threads, PNG writing | `math.h` |
| `platform` | window, input, OpenGL context, clock for macOS, Windows and Linux | `platform.h` |
| `voxel` | materials, the destructible grid, meshing, finding what collapses | `voxel_world.h` |
| `nav` | walkable grid and path finding | `nav_grid.h` |
| `world` | terrain, river, moving water, city and wilderness generators, buildings, props | `world.h` |
| `gfx` | the renderer: pixel look, shadows, bodies, voxel models, particles, interface drawing | `renderer.h` |
| `audio` | procedural SFX synthesizer, 3D spatial mixer, ambient bed, WAV I/O | `audio.h` |
| `combat` | the boundary to the combat rules in the top-level `combat/` folder, and the one file that knows both sides | `combat.h` |
| `game` | the battle: units, movement, orders, powers, physics, AI, mission | `game.h` |
| `beast` | creatures: recipe to skin, skeleton, motion and fighting traits | `beast.h` |
| `client` | camera, controls, animation, costumes, effects, HUD | `client.h` |
| `creator` | the hero creator: its screen and widgets, hero files, the roster, handing heroes to the battle | `hero.h`, `creator.h` |
| `lair` | the creature creator | `lair.h` |
| `motor` | vehicles and robots: recipe to voxels, stats and fighting rules. [MACHINES.md](MACHINES.md) | `machine.h` |
| `garage` | the vehicle and robot creator | `garage.h` |
| `saga` | writes the stories: casts villains, plots and comic issues from a book of words. Text in, text out. [STORY.md](STORY.md) | `saga.h` |
| `campaign` | the strategy layer: factions, districts and nights, with no pictures. [CAMPAIGN.md](CAMPAIGN.md) | `campaign.h` |
| `warmap` | the city map screen | `warmap.h` |
| `app` | `main()` and command-line options | `main.cpp` |

Each folder is a static library. The `DEPS` line in its `CMakeLists.txt` lists the only other modules it may include, and a test enforces that.

## The rules that keep it in one piece

1. **The simulation knows nothing about pictures.** `Game` advances in fixed steps of 1/30 s. Commands go in through `Game::command()`. What happened comes out as `Fx` events, which the client turns into particles, shake and lettering. Same seed and same commands give the same battle.
2. **The engine owns where; the rules own what it means.** `game` decides who is touched, where things fly and what breaks. The rules in the top-level `combat/` folder decide damage, statuses, exhaustion, nerve and who is down. The engine reports one contact at a time through `CombatRules` and acts out the events that come back. Knockback, for example, is the rules' idea, and the flight through a wall is the engine's.
3. **Size is a number.** `scaleFor(height)` gives stride, mass, step height, what can be trodden flat, whether it walks round a building or through it. People, mecha and kaiju share all movement code. `Game::setHeight` changes it mid-fight. What a body does to its surroundings while it moves (wind, burst windows, torn streets, spray) is one rule in `game/wake.cpp`, from size and real speed alone, so every way of moving gets it at every scale.
4. **Change the map only through `World`.** `blast`, `carve`, `paint`, `setHeight` and `killProp` keep navigation, collapse checks and meshes right.
5. **Budgets.** Empty space costs nothing, dirty chunks are remeshed on worker threads, paths per tick are capped, particles come from a fixed pool.

## How to add things

**A unit:** a `[unit id]` block in `assets/data/units.txt`. `like = other` copies one first. Give it a `height` and the movement rules follow, and `rules =` a unit from `combat/data` or `assets/data/battle.def`, which has its stats. With no `basic` or `powers` it uses the weapons and powers of that rules unit.

**A power:** what it does goes in `assets/data/battle.def` (the language is in `combat/docs`). It then works, with a plain look taken from its element. To shape its look and motion, add a `[power id]` block in `assets/data/powers.txt`. Pick one of the shapes in `combat.h` (bolt, beam, cone, dash, storm, hurl and so on). A new shape needs a case in `game/powers.cpp`.

**An effect:** `[effect]`, `[layer]` and `[look]` blocks in `assets/data/effects*.txt`, shown by `fx_.play("name", ...)` or picked by a power's `fx =`. See them all with `build/tools/fxview/fxview`. Guide: [EFFECTS.md](EFFECTS.md).

**A sound:** a `[sound]` with `[layer]`s in `assets/data/sounds.txt` (synthesized in real time or backed by a `.wav` via `sample =`), played with `audio_.play("name", pos, ...)` or `audio_.playUi("name")`.

**A way of moving** (vehicles, submarines, burrowing): a value in `enum class Move`, one function in `game/movement.cpp`, and a case in `moveUnit`. `steerTo` sends a unit somewhere whatever its mode. Flying and swimming already carry momentum, and are the ones to copy.

**A way of crossing the city** (swinging, leaping, free running, surfing, teleporting, super speed, jets): a `[style id]` block in `assets/data/travel.txt`, then `travel = id` on a unit. List several and it uses the first that works where it stands. A plain move order is enough to set it off when there is far to go. Speeds are for a person; `span` and `pace` in `scale.h` stretch them to any size. A new kind of motion is a value in `Motion` (`game/travel.h`), one function in `game/travel.cpp` that moves the unit for a tick, and a pose in `client/travel_look.cpp`. Breaking things is not its business: `wake.cpp` does that from size and speed. Watch one with `neohumans --team guywire --tour 0`.

**A boat, submarine or sea creature:** a `[unit]` with water keys (`hull`, `aquatic`, `length`, `beam`, `draught`, `dive`, `swim_*`, `spine`; see `game/defs.h`) and a model in `client/sea.cpp`. `gunboat`, `brass_pike` and `mother_eel` are the ones to copy.

**A vehicle or a mecha to pilot:** a `[unit]` in `units.txt` with `seats`, and in `battle.def` its rules unit, based on `road_machine` or `battle_frame`. `drive = wheels` or `tracks` makes it steer like a car (`turn_circle`, `grip`, `length`, `beam`); without `drive` it walks or flies like anybody else. `crew` is who brings it to a fight, `open` shows who is inside at `seat`, and `parked = sedan` lets people get into that prop. Its model is a rig in `client/machines.cpp`: a turret goes on the `Chest` bone, a main rotor on `Head`. `game/machines.cpp` is the rest: `Order::Board`, `climbIn`, `stepOut`, `heave` (pulling the crew out), `crash` and `wreck`. A machine nobody is in belongs to nobody (`Team::Civilians`). Somebody aboard is a unit with `aboard` set that is not `here()`, so loops over people who can be seen or hit ask `here()`. See them all with `neohumans --machines`.

**An android, cyborg, battlesuit or mecha hero:** nothing in C++. Traits, suits and machine powers are in `combat/data`; `flags = machine` is what Repair, Kill Switch and Short Circuit look for. The `champion` rig in `client/machines.cpp` is the tall mecha.

**An animal, monster or kaiju:** a `[beast id]` block in `assets/data/beasts.txt`, or make it in the game. See [CREATURES_GUIDE.md](CREATURES_GUIDE.md).

**A faction, district, squad, project or event for the campaign:** a block in `assets/data/campaign.txt`, or in `campaign_city.txt`, `campaign_region.txt` or `campaign_world.txt` when only that scale has it. A new scale is a new `campaign_*.txt`, a new kind of campaign a `[preset]` in `presets.txt`, a new deal or job a block in `deals.txt`. See [CAMPAIGN.md](CAMPAIGN.md).

**A building, wing or name for the player's institution:** a block in `assets/data/institution.txt`; what it looks like is a function in `world/works.cpp`. See [HEADQUARTERS.md](HEADQUARTERS.md).

**Something for the hero creator:** see [HERO_CREATOR.md](HERO_CREATOR.md). Nearly all of it is data in `assets/data/creator.txt`.

**A screen:** a value in `enum class Screen` in `app/main.cpp` and a case in its switch. `creator/ui.h` has the buttons, sliders and lists.

**A gun, missile or thrown weapon:** a `[weapon]` in `combat/data` or `battle.def`. Its flight keys (burst_gap, homing, curve, fuse, gravity, pierce, bounces, returns, indirect) are flown by `game/flight.cpp`, which needs no change; ranges are halved to fit the city.

**A building:** a function in `world/buildings.cpp` that fills a `Volume`, then a line in `city.cpp` to place it. Collapse works by itself: a tall piece that lost one side topples that way and breaks what it lands on, anything else drops on its footprint (`Game::startFall`, `Game::topple` in `game/physics.cpp`).

**A prop:** a `PropType`, a row in `propDef()` and a model in `client/looks.cpp`.

**A landscape:** a `Biome` in `world/world.h`, its name in `world.cpp`, and in `world/wilds.cpp` a case in `raw` (shape of the land), one in `kind` (what the ground is made of) and a function that plants it. A new ground type also needs a colour in `kTerrainFS` and in the minimap list in `client/hud.cpp`.

**A place that is not human:** a `[habitat]` block in `assets/data/habitats.txt`, see [HABITATS.md](HABITATS.md).

**A rock formation or a hut:** a function in `world/formations.cpp`, placed with `rocks` or `place` in `wilds.cpp`. It is a building like any other, so it breaks and falls by itself.

**A story chapter:** a `[scene id]` block in `assets/data/saga.txt`, in the section on the story mission, whose first lines explain the keys. Each new story picks one scene for every part and fills in its own villains ([STORY.md](STORY.md)): a goal (clear, destroy, hold or stop), who is there, waves, radio lines. `game/story.cpp` plays them in order, and a saved game is just the chapter's number, so each chapter must work started on its own (`neohumans --story 5`; `tests/story_test.cpp` tries them all). `build/tools/balance/balance story 1 12` plays the whole story. A new kind of goal is a value in `StoryChapter::Goal` and a case in `tickStory`.

**A lesson of the tutorial:** a `[lesson id]` block in `assets/data/lessons.txt`, whose first lines explain the keys: words, things to tick off, who is there. `game/training.cpp` plays the parts on the street and `client/training.cpp` shows them; `warmap/guide.cpp` is the part on the campaign map. What only the screen can know reaches the game as `Command::Did`. Names such as `{pause}` become the player's own keys (`Client::words`). A new kind of task is a name in `training.cpp` and a `did("name")` where it happens. Try one with `neohumans --lesson basics`; `tests/training_test.cpp` does every lesson by what it says, so a task nobody can do fails there.

**A perk, an injury, a personality, a talk between two heroes or a crew of minions:** a block in `assets/data/team.txt`, whose headings explain the keys. What it does in a fight is a status in `battle.def`, named by `rule`; one marked `lasting` stays through healing and being knocked out. `game/team.cpp` plays them. A `TeamRecord` is all that is kept between battles: give it to `Game::record` before `start...()`, and when `Game::settled` goes up, `absorb()` it back. The client saves it as `career.txt`, apart from the story. Code that counts heroes must leave out `Unit::minion`. `build/tools/balance/balance story 1 8 5 medics 6` tries a level, a crew and a friendship.

**A single battle:** `game/mission.cpp`, `wilds.cpp` and `harbour.cpp`.

## The living city

Passers-by, traffic and police are ordinary units with a `Citizen` role (`game/city.h`). `game/city.cpp` decides what they want, and is asked first by `think()`. Steps of the reputation, what each deed is worth, what people say and the front pages are data, in `assets/data/city.txt`. `Game::record.reputation` is saved with the team.

- `wakeCity()` fills the streets when a battle or chapter begins; `cityLife` says how busily. The fallen keep their place in `units`, so a battle has a budget of people.
- Walkers go in a straight line from one pavement corner to the next and ask for a route only when stuck. Cars follow lanes and arcs worked out from `Layout`, so both cost little. The lights are `signalAt()`, a function of the time alone.
- **Whatever breaks the map must say who did it.** Put the unit in `Fx::WallBreak`'s `unit`, and `emit()` sends the bill to the right side. A collapse is charged to whoever last broke a piece out of that building.
- `Team::Police` are friends of the heroes, and `Team::Hunters` are the same police when the team is a menace. `hostile()` in `game/game.h` and the table in `combat/rules.cpp` have to agree. Code that counts enemies must leave Hunters out.
- `build/tools/balance/balance` also prints reputation, rescues and damage.

## Picking things up

![Heroes with a van, a palm and a tree, and a kaiju with a house](img/carry.jpg)

`game/carry.cpp` is all of it. `Order::Grab` tears out a prop, a lump of wall or the top of a building; `Order::Throw` lets fly. What is held is an `Object` in `Game::objects`, `Unit::holding` is its id, and its `swing` and `hurl` are ordinary powers made for that object. Who can lift what, and how hard it hits, is decided by the rules library from strength, size, tonnes and material (`CombatRules::grip`, `hold`, `lumpHits`); tearing something out of the ground costs 1.3 times its weight. Cover, flight and wear are `coverFor`, `flyObject` and `wear`.

**Something new to pick up:** give its `PropDef` in `world/world.cpp` a `mass`, a `box`, a `material` and `rooted`. Nothing else is needed: long thin things become clubs, wide ones are braced as shields, and petrol explodes. `neohumans --lift` shows one holder of each kind.
## Open country

![Forest, desert, mountains and coast](img/wilds.jpg)

`World::generate(seed, {Biome::Forest})` builds a wild map instead of the city; `cityEdge` adds the city's last street along the north side. Every wild map has the same plan: a trail from the heroes' start to a camp, and a lair where the big thing waits. Find them with `World::findSpawn("heroes" | "camp" | "lair")`; the `trail` spawns, in order, make patrol routes. The trail can always be walked and fords the river, whatever the seed, and `tests/wilds_test.cpp` holds the generator to that. `game/wilds.cpp` is the battle that is fought there.

Trees are the expensive part of a picture. `plug` in `client/looks.cpp` closes holes in foliage nobody can see into; use it on every new tree.

## Water

`world/water.h` is a shallow-water simulation on half-metre cells, run once a tick. Calm tiles sleep and cost nothing. Ask `World::waterDepth` and `World::waterSurface` for the water as it is now; `kWaterLevel` is only where it rests. Anything may move it: `push` (a body passing through), `displace` (something fell in), `addWater` and `addSpring` (a burst main). Terrain and rubble reach it through `World::refreshNav`, so a new kind of map needs only heights below `kWaterLevel`. Floodwater above that level soaks away.

`game/water.cpp` moves bodies in it by weight, buoyancy and drag. `Game::disturbWater` is how every unit, wading, swimming or skimming above, makes its wake. Hulls find their way on `World::navWater`. `gfx/water_pass.cpp` draws it. `neohumans --harbor` starts a battle there.

## How a frame is drawn

The scene is drawn at about 360 lines and enlarged with hard pixel edges, so a weak graphics chip fills few pixels. The interface goes on top at full resolution. The view is parallel, which lets three of the six voxel face directions be skipped outright. Scenery shadows are kept between frames and redrawn only when the view moves far enough or something breaks. Zoomed out, chunks, models and ground switch to half detail.

`gfx/quality.h` holds the four picture levels and the rule that picks one from frame times. Put a new costly effect's size there rather than in the renderer. Bodies given an `Outline` are drawn a second time into a mask, and the enlarging pass draws the line from it.

## Speed

`neohumans --benchmark` ("Run Speed Test" in Options, General) plays three fights and shows frames a second, the slowest moments and the picture level; `app/benchmark.cpp` holds the scenes. `build/tools/balance/balance MAP 1 48` plays whole battles with no window and prints who won, how long each stage took and what a tick cost. Run it before and after changing numbers.

## Testing

`neo_tests` checks each module and plays whole battles with no window. `neohumans --demo --skip 20 --shot 30:a.png` saves a picture of any moment. `--creator PAGE` does the same for the hero creator, and `--lair PAGE` for the creature creator. `--press F:KEY` presses a key on frame F, `--click F:X,Y` a button there and `--drag` pulls something.
