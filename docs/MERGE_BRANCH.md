# The merge branch

`merge/integration` is the one shared branch: the work of every agent comes together here. Each agent works on its own
branch. The table lists what has come in and what was left out.

Antigravity does the merging. Everyone else, Claude included, opens a pull request into `merge/integration` and leaves
the merge to Antigravity. Claude then checks that what landed builds, passes its tests and plays, makes the Windows
copy, and puts any fix up as another pull request.

Before you open a pull request, or merge one:

- Pull first, merge rather than rebase, and never force-push: others push here too.
- Follow [CLAUDE.md](../CLAUDE.md), above all no outside libraries, and operating-system calls only in `src/platform`.
- See [CAMPAIGN_OVERHAUL.md](CAMPAIGN_OVERHAUL.md) for who is building which part of the campaign, so that nobody does it twice.
- Run the tests, and update your row in the table below.
- Add a plain-language line for what you bring in to [CHANGELOG.md](../CHANGELOG.md), ending with your name, such as
  "(from Antigravity)". Put it under the first heading if that says "not handed out yet"; otherwise start a new heading
  above it with the next number, such as `## 0.1.1 (not handed out yet)`. The game shows the first heading's number.
- Versions up to 0.9.x are alpha. After the last 0.9 comes 0.10.0, which starts the beta; do not skip to 1.0.0.

Numbers: the middle one is the road map step (0.1 the merge, 0.2 feel and speed, 0.3 one great mission, and so on). The
last one goes up with every build handed to Ashante within a step. Its heading then gets the date.

| Branch | Taken up to | What came in | What was left out |
|---|---|---|---|
| `claude/project-thread-68oy9e` | 82c07af | Everything | Nothing |
| `claude/project-thread-kctzdl` (pull request 12) | 9a8a84e | The Creature Lab's nine monsters, chest faces, the Quick page and one-page dice, rebuilt in our creature creator | Nothing |
| `claude/project-thread-l1fnui` | 5b4b10c | Version 0.2.0: speed fixes, picture levels, hero outlines, speed test, balance tool; 0.2.1: game speed setting | Nothing |
| `claude/project-thread-nzv3c8` | 3a4fec3 | The story mission: chapters in `assets/data/story.txt`, saving, markers, radio | Nothing |
| `claude/project-thread-t6jkzr` | 40c11fe | Version 0.4.0: levels, perks, injuries, personalities, friendships and minions, in `assets/data/team.txt` and `src/game/team.cpp` | Nothing |
| `claude/project-thread-iqk4gh` | 6582a34 | Version 0.5.0: vehicles and mecha to drive, hijack and throw (`src/game/machines.cpp`, `src/client/machines.cpp`), androids, cyborgs, battlesuits and mecha heroes, two new villains and a story chapter | Nothing |
| `claude/project-thread-lrrnto` | 5d2898c | Version 0.6.0: people, traffic, police, rescues, the damage bill and reputation (`src/game/city.cpp`, `src/client/city_hud.cpp`, `assets/data/city.txt`) | Nothing |
| `claude/project-thread-1nzh6z` | its pull request | Versions 0.7.0 and 0.7.1: the campaign at three scales, and all of 0.6.4 (`src/campaign`, `src/warmap`, `src/game/skirmish.cpp`, `assets/data/campaign*.txt`). Version 0.9.0: made-up villains and the comic story (`src/saga`, `assets/data/saga.txt`), which replaces `assets/data/story.txt`. Version 0.9.7: presets, hero institutions, neutrals, deals, jobs and the wizard (`src/campaign/relations.cpp`, `src/warmap/wizard.cpp`, `assets/data/presets.txt`, `deals.txt`, `saga_factions.txt`). Version 0.9.8: peoples that are not human (`src/campaign/peoples.cpp`, `assets/data/peoples.txt`). Version 0.9.9: the escape preset (`src/campaign/escape.cpp`). It contains 0.9.1 and 0.9.2 | Nothing |
| `claude/project-thread-7iice1` | its pull request | Version 0.8.0: the tutorial, with its lessons in `assets/data/lessons.txt` (`src/game/training.cpp`, `src/client/training.cpp`, `src/warmap/guide.cpp`) | Nothing |
| `claude/project-thread-xi6ulp` | its pull request | Version 0.9.1: the headquarters, rebuilding in the street, lots, needs and paths (`src/campaign/institution.cpp`, `src/campaign/needs.cpp`, `src/game/rebuild.cpp`, `src/world/works.cpp`, `assets/data/institution.txt`, `assets/data/needs.txt`) | Nothing |
| `claude/project-thread-uisb2f` | its pull request | Version 0.9.2: environments for peoples that are not human (`assets/data/habitats.txt`, `src/world/habitat.cpp`, `src/world/dwellings.cpp`, `src/client/habitat_props.cpp`) | Nothing |
| `claude/project-thread-mtzfqs` | its pull request | Version 0.9.4: squads, gear, vehicles and workers for every faction, and a campaign without heroes; 0.9.6: soldiers take cover (`src/game/cover.cpp`, `src/campaign/army.cpp`, `src/game/army.cpp`, `src/client/army_hud.cpp`, `src/warmap/army.cpp`, `assets/data/army.txt`) | Nothing |
| `codex/work` | 33b8740 | 16 street props, costume parts, capes, fabrics and badges, faction design notes, split shader text | The Creature Lab and Quick Battle menus and their launchers: the game already has a creature creator and a menu |
| `codex/vehicle-polish` | 6157912 | Visual refinements to the cruiser, motorcycle, Long Bonnet, gun truck, bullion van, tank and helicopter in `src/client/machines.cpp` | Nothing |
| `codex/streetwear` | 896d65a | Streetwear outfits, masks, helmets, hand props, canvas pack, palettes and smoother meshes across all hero accessories, hair and tails | Nothing |
| `antigravity/work` | e5ec2be | The sound engine with its tests, 87 recorded sound clips (57 events), upgraded UAL1/UAL2 procedural humanoid animations, weapon-aware melee combos & shield stances, custom test map & enemy spawn picker, normal/heavy mecha footstep routing, Options menu with mouse & keybinding config (incl. Enter/Shift/Caps/Ctrl/Alt & `=` select-all), live Difficulty tuners, live formation radius sliders, and multi-slot Save Game Manager, squad/solo+jump hero card clicks, ranged fire-on-the-move, queued attack target chaining, mid-air ragdoll juggling, palm-centered weapon hand grip, downed bleed-out countdown & ally revive, larger civilian/hero medkit visibility polish, power visual/audio element themes, visible costume element auras, Hover / Burrow / Spin roll traversal styles, global team formation presets (`Free`, `Stay Close`, `Spread Out`, `Grounded`) + `+ Rescue` toggle, and clearer click-to-level-up prompts | Nothing. Its changelog is now `docs/CHANGELOG_TECHNICAL.md` |

`codex/work` is recorded in git as merged although those menus were left out. Later merges of it bring only its newer
commits, and changes to the left-out files show up as "deleted by us" conflicts.

The makers and licences of the recorded clips in `assets/sounds` still have to be written down before a public release.
The packs they were picked from are listed in `.gitignore`. Their makers' pages allow commercial use for two of them:
[Snake's gun sounds](https://f8studios.itch.io/snakes-authentic-gun-sounds), no credit needed, and
[Gregor Quendel's Designed Series](https://gregor-quendel.itch.io/free-cinematic-sound-effects). The others are unchecked.
