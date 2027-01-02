# The campaign

Press **New campaign** on the Heroes page and pick how big it is. The rules are the same at every scale. What changes is
the map, how hard the rivals are, and what wakes up.

| Scale | Map | Villains | Landmarks that draw a mastermind out | Room for heroes |
|---|---|---|---|---|
| City: The Long Night | Saltgate, 19 districts | one ladder | 6 | 8 |
| Region: The Long Coast | 19 towns along the coast | one ladder, harder | 7 | 10 |
| World: The Longest Night | 22 regions of the planet | two ladders, then the last big thing | 9 | 12 |

You lead the Beacon Institute against street gangs, the lieutenant who secretly runs them, and the mastermind above. Who
they are is made up for each campaign: see [STORY.md](STORY.md). Bring down every mastermind to win. You lose if you
have no place left, or if the other side keeps enough landmarks (marked with a star; 9, or 10 in the World) for a few
nights. A landmark counts once the people there believe in its owner: influence 3. Landmarks also raise a few guards of
their own. This page says "district" for one place on the map, whatever its size.

Win a city or a region and you can take the same team on to the next scale, with up to 20 of its sparks.

## For players

**A night.** Give your orders, then press END NIGHT. Everybody moves at once, you first. A fight your heroes are in waits
for you: play it, leave it to the dice, or turn back. All other fights are settled by the dice.

**Heroes.** Tick them on the left and right-click a district, or press the Send button. They can go anywhere that is
joined up by your own districts, or one district beyond; those who fly or run go two. Otherwise they can:

| Order | What it does |
|---|---|
| Guard | calms the streets and defends the place |
| Rally | wins people over: 2 influence, more with levels |
| Search | looks for the hidden place here. There are eight on the map, somewhere else each time |
| Rest | heals injuries |
| Rebuild | mends what the fighting broke, and helps with what is going up. Or go down and do it yourself: [HEADQUARTERS.md](HEADQUARTERS.md) |

A hero who goes down, or whose side loses, is away for a night or two. At most six fight in one place. Levels, perks, injuries and friendships are the same ones as in all other battles.

**What you have**

- **Funds** pay for squads and strongholds. Each squad costs 1 a night to keep.
- **Sparks** pay for operations and new heroes. Some districts give them every night.
- **Influence** is who a district believes in, from 0 to 10. It raises or lowers income and strength there. An empty
  district that believes firmly in somebody else goes over to them without a fight.
- **Unrest** eats income. Above 60% nobody can be called up there. Breaking the place in a battle adds to it.
- **Projects** run one at a time and last. Each of the three lines goes from cheap to dear.
- **Operations** work at once, each once a night.
- **Truces** cost funds and last five nights. Attack during one and every district hears of it.

**Who else is there.** Made-up gangs, and some of these, one of whom may secretly work for the villains:

| Faction | What to expect |
|---|---|
| Clockwork Syndicate | Earns more from a district than anybody else |
| Strake Industrial | Fewer squads, each stronger than it looks |
| The Choir | Wins people over twice as fast |
| The Long Wake | A third of its lost squads get up again |
| The Thicket | Squads cost a fifth less, and it is quick to attack |

Nobody on a villain's ladder keeps a truce. The last big thing in a World campaign walks the map and wrecks what it
finds. It keeps the wounds you give it, so it is fine to need more than one night, and every rival stands with you.

**Moods.** Calm, Tense and Grim change what rivals earn, how hardened their people are, and how long you have to break their grip. The
Difficulty page in Options works in campaign battles too.

The campaign saves by itself after every order and every battle.

## For whoever works on it

| File | What it is |
|---|---|
| `assets/data/campaign.txt` | what every scale shares: factions, squads, projects, operations, hidden places, happenings. Its first lines list the effects |
| `assets/data/campaign_*.txt` | one scale each: its map, its ladders, its difficulty, and whatever it changes |
| `src/campaign/campaign.h` | the rules as an interface. `night.cpp` plays them, `rules.cpp` reads the data and the save |
| `src/campaign/brief.cpp` | turns a battle on the map into a `Skirmish` and its outcome into a `Result` |
| `src/game/skirmish.cpp` | plays a battle where both sides are given |
| `src/warmap` | the screen: `model.cpp` builds the map, `warmap.cpp` has the panels |

- `src/campaign` has no pictures and no clock. Same seed, same orders and same battle results give the same campaign.
- **A new scale is a new `campaign_*.txt`.** No C++ needed. Copy the nearest one. `order` in its `[campaign]` block says
  where it stands among the others, and winning leads on to the next. `grade`, `ahead`, `guards` and `riches` make rivals
  harder; `heroes`, `funds` and `sparks` help the player. `place`, `places`, `area` and `city` are what its text says
  for "district", "districts" and "the city". `look` (city, region or world) picks how the ground is built.
- A block there with the same type and id as one in `campaign.txt` changes only the keys it names.
- **A new threat is a `[threat id]` block**: `unit` (from `units.txt`, or `beast:id`), `land` (where it arrives), `from`
  (the night it stirs), `strength` (for the odds), `grade` and `grows` (how hardened, and one more for every so many
  nights), `reward` in sparks, `height` and `glow` on the map. Creatures made for this can set `hp`, `might`, `hide` and
  `grounded` in `beasts.txt`, since their size alone would make them unbeatable.
- Nothing in C++ may ask which scale it is.
- A new district, squad or project is a block too. Squads list unit ids from `units.txt`, or
  `beast:id` from `beasts.txt`. `tests/campaign_test.cpp` checks that they exist and that the map hangs together.
- A rival faction needs a block, a home district, and at least one squad it can afford on night 1.
- A save that names something the data no longer has is turned down, and kept as `campaign unread.txt`. So don't rename
  ids without a reason.
- Numbers in the text format are read as floats, exact to 24 bits. Save anything bigger in parts.

See it without playing: `neohumans --campaign 9 --scale region --sheet rivals --district saltgate` plays nine nights by
dice and opens the map. `build/tools/balance/campaigns map 1 40` plays whole campaigns by dice, `battles 1 3` plays them
with real battles, `villains 1 6` sends the usual four against each villain, and `troop riot_line` sends them against one
squad. Put `SCALE=region` or `SCALE=world` in front for the other scales.

`chains`, `clues`, `patience`, `takeover` and `finale` in the `[campaign]` block shape the villains' ladder.

Measured for 0.9.1 on 2027-01-02: 60 campaigns each, by a simple player that lets the dice decide, stopped after 90 nights.

| Scale | Calm | Tense | Grim |
|---|---|---|---|
| City | won 59, lost 1 | won 49, lost 11 | won 24, lost 36 |
| Region | won 58, lost 2 | won 43, lost 17 | won 10, lost 50 |
| World | won 58, lost 1 | won 43, lost 16 | won 8, lost 52 |

With the battles really fought, a team does better than the dice, and fights with a villain take one to two minutes.

## Armies and workers

The rules are in `src/campaign/army.cpp`, the content in `assets/data/army.txt`, and the battle side in `src/game/army.cpp`.

- **Kits** are what a squad is given: a weapon, a vehicle and a rank. A squad is kept as one word, its troop and its kits
  joined with `+`, such as `field_agents+rifles+tank`, so any squad can stand in any district and work for any faction.
- **Ways** are ways to start a campaign (`[way army]`): its squads, finished projects, the most heroes it may have, and
  effects that last. `WarMap` shows each as a choice. The code never asks which one is played.
- **Workers** have a job for each district: earn, mend or dig in. `crew` in `needs.txt` says which need a job helps with,
  and `squads` how many squads supply 1 of it.
- **Changing sides:** `Campaign::handOver` gives a squad to another faction on the map, and `Game::changeSides` does it
  with any person, creature or machine in a battle. Whatever captures, hires or controls something ends in one of these.
- **Cover** is in `src/game/cover.cpp`: who goes behind what, and how far. What stops a shot is `Game::coverFor`, the same
  for a parked car and for one that somebody holds up.
- **How strong soldiers are** is set by the `army_*` units in `units.txt` and `battle.def`, `strength` in `army.txt`, and
  `funds`, `thrift` and `drill` of the way. `WAY=army build/tools/balance/campaigns map 1 40` plays 40 campaigns without
  heroes; `campaigns squads` fights one real battle. At Tense it should win a little over half.
- Start the game with `--campaign 1 --lead army` to go straight to one.
