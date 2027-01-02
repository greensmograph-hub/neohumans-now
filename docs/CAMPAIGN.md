# The campaign: The Long Night

Press **Take the city** on the Heroes page. Saltgate has 19 districts, and up to six factions want it. Hold seven
landmarks (marked with a star) and it is yours. If a rival holds seven first, or you have no district left, you lose.

## For players

**A night.** Give your orders, then press END NIGHT. Everybody moves at once, you first. A fight your heroes are in waits
for you: play it, leave it to the dice, or turn back. All other fights are settled by the dice.

**Heroes.** Tick them on the left and right-click a district, or press the Send button. They can go anywhere that is
joined up by your own districts, or one district beyond; those who fly or run go two. Otherwise they can:

| Order | What it does |
|---|---|
| Guard | calms the streets and defends the place |
| Rally | wins people over: 2 influence, more with levels |
| Search | looks for the hidden place here. There are eight in the city, somewhere else each time |
| Rest | heals injuries |

A hero who goes down, or whose side loses, is away for a night or two. At most six fight in one place, and the Watch House
has room for eight. Levels, perks, injuries and friendships are the same ones as in all other battles.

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
| Clockwork Syndicate | Earns a quarter more from every district |
| Strake Industrial | Fewer squads, each stronger than it looks |
| The Choir | Wins people over twice as fast |
| The Long Wake | A third of its lost squads get up again |
| The Thicket | Squads cost a fifth less, and it is quick to attack |

And something under the bay, which is on nobody's side. It gives two nights' warning.

**Moods.** Calm, Tense and Grim change what rivals earn, how hardened their people are, and when the bay wakes up. The
Difficulty page in Options works in campaign battles too.

The campaign saves by itself after every order and every battle.

## For whoever works on it

| File | What it is |
|---|---|
| `assets/data/campaign.txt` | all the content: factions, districts, squads, projects, operations, hidden places, happenings. Its first lines list the effects |
| `src/campaign/campaign.h` | the rules as an interface. `night.cpp` plays them, `rules.cpp` reads the data and the save |
| `src/campaign/brief.cpp` | turns a battle on the map into a `Skirmish` and its outcome into a `Result` |
| `src/game/skirmish.cpp` | plays a battle where both sides are given |
| `src/warmap` | the screen: `model.cpp` builds the city, `warmap.cpp` has the panels |

- `src/campaign` has no pictures and no clock. Same seed, same orders and same battle results give the same campaign.
- A new district, squad or project is a block in `campaign.txt`. Squads list unit ids from `units.txt`, or
  `beast:id` from `beasts.txt`. `tests/campaign_test.cpp` checks that they exist and that the map hangs together.
- A rival faction needs a block, a home district, and at least one squad it can afford on night 1.
- A save that names something the data no longer has is turned down, and kept as `campaign unread.txt`. So don't rename
  ids without a reason.
- Numbers in the text format are read as floats, exact to 24 bits. Save anything bigger in parts.

See it without playing: `neohumans --campaign 9 --sheet rivals --district downtown` plays nine nights by dice and opens
the map. `build/tools/balance/campaigns map 1 40` plays whole campaigns by dice, `battles 1 3` plays them with real
battles, and `troop riot_line` sends the usual four against one squad.

Measured on 2027-01-02, by a simple player that lets the dice decide, 120 campaigns each: Calm won 120, in 12 nights on
average; Tense won 101, in 22; Grim won 59, in 29. In real battles the self-playing team lost almost none, so a good
player will find all three easier than that.
