# The story

Every campaign and every story mission makes up its own villains, and tells what happens as issues of a comic. The same
seed gives the same story.

Which villains there are depends on the kind of campaign: see [CAMPAIGN.md](CAMPAIGN.md). This is Beat the Supervillain.

## For players

1. **Street gangs** hold districts. Each fight you win against them, and everybody who believes in you, brings clues.
2. Enough clues show who works for whom, one name after the other, and then the **lieutenant** comes out and takes a
   stronghold. Now and then one of the old outfits turns out to be in on it.
3. Beat the lieutenant with heroes. They go to prison or change sides, and one gang may break away. Then hold enough
   landmarks, and the **mastermind** comes in person. They also lose patience and come by themselves after 12 nights.
4. Beat the mastermind for the last stand. In a World campaign there are two ladders, and then the last big thing.

Squads alone only drive a villain out. A villain you leave alone for 12 nights marches on your home, with a day's warning.
If one ladder, or one rival, holds enough landmarks, you have 6 nights (Calm), 4 (Tense) or 2 (Grim) to take one back.

## For whoever works on it

| File | What it is |
|---|---|
| `assets/data/saga.txt` | the book: word lists, `[gang]`s, `[captain]`s, `[lieutenant]`s, `[mastermind]`s, `[army]`s, `[plot]`s, `[finale]`s, `[issue]`s and the mission's `[scene]`s. Each section explains its keys |
| `assets/data/saga_factions.txt` | the same book for everybody off the ladder: `[team]`s, `[hero]`es, `[hireling]`s and `[flashpoint]`s |
| `assets/data/peoples.txt` | the same book for peoples that are not human: `[nation]`s and two more `[army]`s |
| `src/saga` | `Writer` fills gaps, `castCampaign` and `castMission` turn the book into ordinary data blocks |
| `src/campaign/series.cpp` | what happens on the ladder: clues, reveals, lairs, marches, turns, and which issue is told |
| `src/warmap/comic.cpp` | the comic pages, the ladder under Rivals, and the line that says what you are after |
| `src/game/story.cpp` | plays the mission's chapters |

- In a text, `{name}` is filled in by the game, `<list>` picks from the book's words and `<a/b/c>` picks one. `{Gang}`
  starts with a capital and `{BOSS}` is all capitals.
- What is made up becomes `[unit]`, `[faction]`, `[troop]`, `[villain]` and `[chain]` blocks like any others, so nothing
  else knows the difference. A save stores them as `[made_unit ...]` and so on, and goes on even if the book changes.
- **A new villain** is a block: a few names, looks, powers and the lines they say. `rules` names one of the `saga_` units
  in `battle.def`, which carry the numbers.
- **A new turn of the story** is an `[issue name]` block and a call of `issue("name", ...)` where it happens.
  `[issue name_rule]`, `_future` or `_kin` is used instead when the player leads that way (`House::path`).
  What they build and decide sets it: see [HEADQUARTERS.md](HEADQUARTERS.md).
- Look at it: `build/tools/balance/campaigns story 1 2` prints the comics of two campaigns, `campaigns villains 1 6` sends
  four heroes against each villain, and `neohumans --campaign 14 --sheet comic` opens the pages.
