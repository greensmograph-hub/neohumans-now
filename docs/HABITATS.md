# Habitats: places that are not human

A habitat is what a place looks like under one people: ground, buildings, plants, clutter, lamps, water and light.
The human city is the absence of one. All of them are blocks in `assets/data/habitats.txt`.

| id | whose | used in the campaign by |
|---|---|---|
| `jungle` | beast clans and the green | the Thicket, the beast nations |
| `hive` | aliens with one mind | the alien nations and the mastermind's swarm |
| `machine` | a collective of machines | the machine nations and the mastermind's factory |
| `reef` | the sea folk | the sea nations |
| `grave` | the dead and those who keep them | the Choir, the Long Wake |

## Home and held

**Home** (`MapSpec::home`, the default) is a place they built: ways where the streets would be, and their buildings.

![Six homes: human, jungle, hive, machine, reef, graveyard](img/habitats_home.jpg)

**Held** is a human place they took. Streets and buildings stay exactly where they were, so lasting damage and empty
lots stay valid. Ground, things, light and a coat on the walls change.

![The same streets held by each](img/habitats_held.jpg)

On wild maps the land keeps its shape. At home the camp is made of their buildings; held, it keeps its huts.

## Giving one to a faction

`habitat = ID` on a `[faction]` block in `campaign*.txt` or on a gang or army style in `saga.txt`. Its home district is then
built by them for good, whoever holds it later, and districts they take look held. `habitat = ID` on a `[district]`
makes that district theirs without a faction. A faction that is not in this campaign leaves no mark. `dress()` in
`campaign/brief.cpp` decides, for battles and for rebuilding alike.

## Adding one

1. Copy a block in `habitats.txt`. Its header explains each key. Mistakes are reported at the start.
2. A new building is a shape in `world/dwellings.cpp`, with a name for the player in `dwellingName`. It can be mended and built over by itself. Keep three of them 4 metres or more each way, so that lots can be rebuilt.
3. A new plant or thing is a `PropType`, its `PropDef` in `world.cpp`, and a model in `client/habitat_props.cpp`.
4. A new ground needs a name in `habitat.cpp`, a colour in `kTerrainFS` and one in the minimap list in `client/hud.cpp`.

`tests/habitat_test.cpp` tries every block on several seeds: streets open from end to end, buildings that stand by
themselves, nothing in a wall. See one with `neohumans --battle --habitat hive`, with `--held` or `--map forest` if you like.

## Weight

Thick plants cost the most. The forest with people in it is the heaviest human map, at 1.30 million triangles in the
widest view; the jungle forest takes 1.40. Towns take 0.3 to 0.9 against 0.6 for the human city, with fewer draws at home.
