# Visual effects

Everything you see flash, burn, splash or crackle is data. To add or change an effect you edit a text file, not C++.

| File in `assets/data` | What is in it |
|---|---|
| `effects.txt` | palettes, particle layers, plain effects, beams and projectiles: the building blocks. Every key is explained at the top |
| `effects_powers.txt` | one `[look]` per power, and the effects only that power uses |
| `effects_arsenal.txt` | weapons by their `look` word, ropes, and ways of getting about (jets, swinging, teleporting) |
| `effects_water.txt` | spray, splashes and bubbles |
| `effects_world.txt` | ground hazards, statuses, scenes over the whole battlefield, chain reactions, things breaking |

## Seeing them

`build/tools/fxview/fxview` opens a street corner and plays them one by one. Arrow keys change effect, R reloads the files after an edit. Without a screen, put `LIBGL_ALWAYS_SOFTWARE=1 xvfb-run -a -s "-screen 0 1280x720x24"` in front and use:

- `--strip cyclone:out.png` twelve moments of one effect
- `--sheet out.png --set powers --from 0 --tiles 6x5` many at once (sets: powers, ground, status, weather, other)
- `--bench` what each costs, and a crowded battle

## How a power gets its look

`fx =` in `powers.txt` names a `[look]`. A rules power with no entry there uses the look with its own id, and failing that its element's. `fx = a, b` means b when there is no a. A look says which effect to play at each moment, and `like = fire` fills in the rest:

| Key | When |
|---|---|
| `cast` | leaving the hand or muzzle |
| `hit` | landing on somebody |
| `area` | a blast, size = radius |
| `wave` | rolling out from the user, all round or as a wedge |
| `dash`, `slash` | setting off, a melee swing |
| `aura` | staying on the user |
| `beam`, `bolt` | the line, the projectile |
| `palette` | colours for everything above that has none of its own |

## Names the game looks for

The client shows these without being told, by the id in the combat rules: `status_<id>` on a unit, `field_<id>` on the ground, `scene_<id>` over the battlefield, `react_<id>` for a chain reaction. `weapon_<look>` is a look for a weapon's `look` word, `travel_<style>` is kept up at the feet of somebody moving that way (with `_start` and `_end` once each), and `event_<name>` covers lock-on, decoys, interceptions, jams and reloads. Those last three wait for the engine to call them. `tests/effects_test.cpp` fails if the rules gain something with nothing to show for it.

In a lasting effect `count` means particles per second. `base` layers are laid down once and stay.

## Keeping it cheap

- At most 5000 particles, in a fixed pool. One draw call for each of three groups (solid, see-through, light).
- Smoke and fire are what cost on weak graphics, because they cover the screen again and again. Their total is limited to 2.2 screens (`kSmokeBudget`), and everything see-through thins out evenly to fit.
- Effects off screen or seen from far away start with fewer particles.
- Prefer few large shaped particles (`dome`, `hoop`, `rune`) to many small ones, and short lives. Most fights should feel over in half a second.
- Keep big bright areas in `main`, and only small ones in `core`. Light adds up, and large areas of `core` turn white.
