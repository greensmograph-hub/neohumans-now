# Creatures

Animals, monsters and kaiju are short recipes. A recipe is a spine with thickness, and limbs, a head and parts fixed along it. The skin, skeleton, gait, weight, strength and attacks all follow from it, at any size. No models and no animation files.

| Where | What it does |
|---|---|
| `assets/data/beasts.txt` | the creatures that come with the game |
| `assets/data/beasts.def` | natural weapons and powers (bite, claws, tail sweep, stomp...) in the language of the combat rules, for a body the size of a person |
| `src/beast/beast.h` | the recipe, its file format, random creatures and mutations |
| `src/beast/quick.cpp` | the quick choices of the creator, and new dice for one group of them |
| `src/beast/shape.cpp` | recipe to skin and skeleton, at two levels of detail |
| `src/beast/motion.cpp` | standing, walking, running, flying, swimming, attacks, falling |
| `src/beast/nature.cpp` | recipe to weight, strength, speed, weapons and powers, and into the combat rules |
| `src/client/beasts.h`, `creatures.cpp` | drawing them, and matching their motion to what the battle says they do |
| `src/gfx/skin_pass.cpp`, `skin_shaders.h` | the drawing pass and the painted hide |
| `src/lair` | the creature creator on screen |

## Adding a creature

Make it in the game (Heroes screen, Creatures), press Save and copy the block from the `.beast` file into `beasts.txt`. Or write one:

```
[beast marsh_hound]
name = Marsh Hound
size = 1.4
temper = fierce
spine = -1 .44 .02, -.5 .6 .05, -.4 .63 .13 .85, .24 .6 .18 .8, .58 .84 .095
head = jaws size=.09 snout=1.7 teeth=.7 ears=point
limb = leg at=.38 side=.45 thick=.085 end=paw
limb = leg at=.77 side=.35 thick=.062 knee=-1 end=paw
part = spikes at=.4 to=.95 size=.08 count=9
base = #4c5a48
pattern = stripes
surface = scales
gifts = venom
```

- `size` is the real height in metres. Every other length is in units of your choosing, since the whole body is scaled to fit. Change `size` alone and the same creature becomes a pup or a kaiju: pace, weight, strength, reach and what it tramples follow.
- `spine` lists points from tail to head: along, height, half thickness, and width compared with that (1 if left out). The head end faces +z.
- `limb = leg, arm, wing, fin or tentacle`. `at` is the place along the spine, 0 tail to 1 head. `side` goes round the body, 0 belly to 1 back. A leg always reaches the ground. `pair=no` makes a single one. The other keys are fields of `Limb` in `beast.h`.
- `head =` a mouth: jaws, beak, mandibles, maw, trunk or none. `count=3` gives three necks, `seat=chest` puts the face in the body with no head at all, and `gaze=slit`, `luminous` or `compound` changes the eyes.
- `part =` spikes, plates, sail, mane, shell, horns, antlers, tusks, nose horn, crest, antennae, glands, and for the tail a club, stinger, blade, fin, fluke or tuft. The exact words are in `partNames()` in `beast.cpp`. `glow=yes` lights it up.
- `gifts` are traits and powers from `combat/data`, by id, plus `venom`. `leaper`, `super_speed` and `teleporter` also give their way of crossing the map.
- `like = wolf` starts from a copy.
- A misspelled key is reported when the game starts. Numbers are brought into range by `tidy()`, so files from other people are safe to load.

To put one in a mission, spawn `beast:<id>`. To give an existing unit a creature's body but keep its own rules, write `body = creature:<id>` in `units.txt`, as Old Brine does.

## The creator's quick choices

The Quick page shows a whole creature as lines to step through: Up and Down pick a line, Left and Right change it, `R` rolls new dice for its group, `[` and `]` go to the next creature and Space makes it walk. On the other pages `R` or the This page button rolls that page only. A line is one entry in `quickTraits()`: it reads its option from the recipe and writes it back, so there is nothing else to save. "Custom" means the recipe matches none of the options.

## What the body decides

- Weight comes from volume and hide. Strength, health, toughness and dodging come from weight.
- Speed comes from the length and number of legs. Wings longer than three quarters of the body let it fly: insects and small birds hover, large ones have to keep circling. Fins or a fluke and no legs make it a water creature.
- Mouth, feet, horns and stingers are its weapons. The best is the basic attack, and the others let it strike more often.
- Horns, hooves or tusks on four legs give a charge, a heavy tail gives a sweep, great weight a stomp, big wings a buffet.

A new natural weapon is a block in `beasts.def` and a line in `natureOf`.

## Seeing them

```
neohumans --lair limbs --beast dragon      the creator, on one page
neohumans --fight wolf:12,bear             let some loose on the heroes
neohumans --play gorilla,dragon            be them
neohumans --beasts DIR                     keep saved creatures in DIR
```

Saved creatures are in `%APPDATA%\Neohumans\creatures` on Windows and `~/.local/share/neohumans/creatures` on Linux.

## Cost

A creature is 1,400 to 5,200 triangles up close and 400 to 1,500 from further away. All of one kind with the same detail are drawn together.
