# Your headquarters, and rebuilding

Part of the [campaign](CAMPAIGN.md). Your heroes are an institution: it has a home that grows, it mends what the fighting
breaks, and what it builds decides what it becomes.

## For players

**Damage.** Battles break real buildings, and they stay broken. Go back to that district and you find the same streets
with the same holes in them. Damage costs income and keeps people restless. From 60% on, nothing you built there works.
Places that believe in you slowly mend by themselves.

**Going down to rebuild.** Put heroes in one of your damaged districts, click it and press **GO DOWN AND REBUILD**. You
are in the same streets as in a battle.

1. Right-click a broken building to work on it. Each has three jobs: **clearing** the wreckage (strong heroes are
   quickest), **raising** it (flyers) and restoring the **power** (electric heroes). Your squads help a little.
2. Pick a building from the list on the right, then click the empty lot where it should go. Your heroes put it up there
   and then. What people are asking for is marked **wanted here**.
3. Somebody may turn up to spoil it. Whoever is working fights back.
4. Press **Done for tonight** whenever you like. What is done stays done.

Or leave it to the night: give heroes the **Rebuild** order, or let a building go up by itself, slowly.

**Lots.** A district starts with one or two empty lots and can have three. When a battle ruins a building for good, it is
cleared away and its place becomes a lot. The **x** beside a building on the map tears it down and frees its lot.

**What people need.** Five things: homes, power, health, jobs and safety. The bars in a district's panel show how much of
each it has, and the map says what it wants most. Every building supplies something, some of them next door as well, and
some take something away: a power station pollutes, and nobody wants to live beside a prison. Most cost a little to run.

- Build what they ask for and they calm down, believe in you more and chip in. Where nothing is missing people move in,
  and more people pay more and want more.
- Let them wait for more than seven nights and it starts to hurt, a little more each night: blackouts cost income,
  families leave, gangs hire, crime climbs. If you rule by force, the unrest counts double.
- When half of your districts, and at least three, lack the same thing, it goes wrong everywhere at once.

You can build what you like all the same. The **Base** page adds it all up. The same rules run the city, the region and
the world.

**What to build.** Everybody is glad of New Homes, an Aid Clinic, a Power Station, a Police Station or a Market Hall. The
others lean one of three ways:

| | Future | Our own | Control |
|---|---|---|---|
| From the start | Sunlight Hall | Safehouse | Watch Posts |
| After a project | Maker Hall | School for the Changed | Curfew Mast |
| After a project that needs the laboratory and 2 points | The Arc Tower | The Free Quarter | The Technoprison |

**What you become.** Nobody asks you to pick a side. Each of those buildings, some wings and some decisions give points
on one of the three scales. With 3 points on one, and 2 more than on the others, people have a name for you, and it
changes the game:

| Name | What you get | What it costs |
|---|---|---|
| The Future, Ahead of Schedule | projects go faster, more sparks | rivals want the districts where you build |
| Our Own First | much stronger heroes, cheaper recruits | other districts grow restless and lose faith in you |
| Order, Whatever It Costs | funds, stronger squads, and landmarks count because you hold them down | belief drains away, the police hunt your heroes, and districts rise against you |

Two strong scales close together have names of their own: the Machine State, the Higher Order and the Shining Enclave.
Names can change again. Tearing a building down takes its points back, and building for everybody takes one off control.
If you already know who you want to be, you can say so on the headquarters page in the first two nights. It is one point.

**Wings.** The **Base** button opens your headquarters. Wings go up one at a time: lockers for more heroes, an infirmary,
a training hall, a laboratory, a hangar that lets everybody go two districts far, and three that fit only one way. The
building in the street and on the map grows with them.

## For whoever works on it

| File | What it is |
|---|---|
| `assets/data/needs.txt` | what people need, what they say, and what being short of it does |
| `src/campaign/needs.cpp` | demand, supply and the price of ignoring it, one pass a night |
| `assets/data/institution.txt` | works, wings, names, research, squads and happenings. Its comments explain every key |
| `src/campaign/institution.cpp` | the rules on the map. State: `House` in each `FactionState`, damage and works in `DistrictState` |
| `src/game/rebuild.cpp` | the street: damage that comes back, building sites, `Order::Mend`, trouble |
| `src/world/works.cpp` | what each building looks like, by `shape` |
| `src/client/build_hud.cpp` | labels over the sites and the list for the empty lots |
| `src/warmap/headquarters.cpp` | the page, the district's panel, the models on the map |

- **A new work** is a `[work id]` block. A new `shape` is a function in `works.cpp` and a line in `makeWork()`. It gets a
  lot of any size from 16 voxels up, and must look right from every side. No two may look alike: `tests/rebuild_test.cpp` compares them all.
- **Supply** is `gives` and `near` in a work, in units of need. A district wants 3 of one thing and 1 of three others, more
  as it fills up, and asks when it is short of 2 or more. Every need must have a work for everybody that gives 3.
- **Any faction can be an institution**: `house = true` and `belief = future`, `kin` or `rule` in its block. It then
  raises wings, builds works, mends its districts and is given names. `Campaign::apart(a, b)` says how far two of them differ.
- Damage is kept as the share missing from each building, by its number in `World::buildings`. A district always has the
  same seed, so the numbers fit. Changing how a city is generated moves old damage to other buildings, no more than that.
- `neohumans --campaign 6 --sheet x --district downtown --rebuild sun_hall` goes straight down, with that work standing.
- `WAY=future`, `kin` or `rule` in front of `build/tools/balance/campaigns map 1 60` plays that way.

Measured on 2027-01-02: campaigns won of 60 on Tense by the simple player, as in [CAMPAIGN.md](CAMPAIGN.md).

| Scale | For everybody | Future | Our own | Control |
|---|---|---|---|---|
| City | 49 | 51 | 49 | 53 |
| Region | 43 | 41 | 41 | 42 |
| World | 43 | 46 | 47 | 45 |

That player builds what people ask for first. On the version before the story, one that ignored them won 28 instead of 47
in the city and 11 instead of 28 in the region.
