# The campaign

Press **New campaign** on the Heroes page and pick how big it is. The rules are the same at every scale. What changes is
the map, how hard the rivals are, and what wakes up.

| Scale | Map | To win | Threats | Room for heroes |
|---|---|---|---|---|
| City: The Long Night | Saltgate, 19 districts | 7 of its landmarks | Old Brine | 8 |
| Region: The Long Coast | 19 towns along the coast | 8 landmarks | the Iron Commuter and Ashmother | 10 |
| World: The Longest Night | 22 regions of the planet | 9 landmarks | the Rime, the Drowned Shelf, the Fourth Voice and the Visitor | 12 |

Up to six factions want the map. Hold enough landmarks (marked with a star) and it is yours. A landmark counts once the
people there believe in its owner: influence 3. Landmarks also raise a few guards of their own. If a rival gets there
first, or you have no place left, you lose. This page says "district" for one place on the map, whatever its size.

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

**Who else is there**

| Faction | What to expect |
|---|---|
| Clockwork Syndicate | Earns more from a district than anybody else |
| Strake Industrial | Fewer squads, each stronger than it looks |
| The Choir | Wins people over twice as fast |
| The Long Wake | A third of its lost squads get up again |
| The Thicket | Squads cost a fifth less, and it is quick to attack |

And the threats, which are on nobody's side. Each gives two nights' warning, then walks the map and wrecks what it finds.
They keep the wounds you give them, so it is fine to need more than one night. On the bigger maps they also harden the
longer they are left alone.

**Moods.** Calm, Tense and Grim change what rivals earn, how hardened their people are, and when the threats wake up. The
Difficulty page in Options works in campaign battles too.

The campaign saves by itself after every order and every battle.

## For whoever works on it

| File | What it is |
|---|---|
| `assets/data/campaign.txt` | what every scale shares: factions, squads, projects, operations, hidden places, happenings. Its first lines list the effects |
| `assets/data/campaign_*.txt` | one scale each: its map, its threats, its difficulty, and whatever it changes |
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
with real battles, `threat 1 6` sends the usual four against each threat, and `troop riot_line` sends them against one
squad. Put `SCALE=region` or `SCALE=world` in front for the other scales.

Measured on 2027-01-02: 60 campaigns each, by a simple player that lets the dice decide, stopped after 60 nights.

| Scale | Calm | Tense | Grim |
|---|---|---|---|
| City | won 60 | won 55, lost 1 | won 34, lost 11 |
| Region | won 57 | won 38, lost 9 | won 11, lost 27 |
| World | won 53, lost 1 | won 17, lost 18 | lost 54 |

With the battles really fought, a team does better than the dice. In single runs on Tense the self-playing team took the
city and the region, lost one world and was still fighting over another after 60 nights.
