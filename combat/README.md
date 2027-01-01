# combat

The rules of every fight in Neohumans: powers, harm, nerve, scale, flight,
water, vehicles and the character creator. It is a headless C++17 library with
no dependencies beyond the standard library. It never draws, reads a clock or
starts a thread, and the same seed always gives the same battle.

    cmake -S combat -B build/combat && cmake --build build/combat -j
    ctest --test-dir build/combat
    build/combat/combat_arena fight long_haul,halcyon old_king_ruin 1 20

| Where | What |
|---|---|
| `data/*.def` | Every power, status, trait, item, character, creature and machine. Start here. |
| `docs/EXTENDING.md` | How to add things, with examples and the full list of actions. |
| `docs/RULES.md` | How the rules work and why. |
| `include/combat/types.h` | Stats, flags, elements, power sources. |
| `include/combat/data.h` | What a `.def` file can define. |
| `include/combat/world.h` | The running battle: orders in, events out. |
| `include/combat/hero.h` | The character creator: price, check, compile, randomise, save. |
| `tools/arena.cpp` | `combat_arena`: check data, print tooltips, stage battles, measure speed. |

## Using it from the engine

```cpp
Database db;
db.addFolder("combat/data");
if (!db.link()) for (auto& e : db.errors()) log(e);   // file:line: what is wrong

World::Config cfg;            // 30 steps a second by default
cfg.moveUnits = false;        // the engine steers
cfg.flingBodies = false;      // the engine throws bodies
cfg.flyShots = false;         // the engine flies projectiles
World world(db, cfg, &myEnvironment);

UnitId hero = world.spawn(db.units.find("halcyon"), 0, {0, 0, 0});
world.orderPower(hero, db.powers.find("forked_lightning"), target, {});

world.step();
for (const Event& e : world.events()) play(e);
world.clearEvents();
```

Leave the three switches on and the library moves everything itself, which is
how the tests and the arena work.

When the engine owns movement, each tick it should:

1. Steer each unit toward `unit.wish` at `unit.speed`, then call `setPosition`
   once. Velocity is worked out from that, and it matters: dives hit harder.
2. Act out `Knockback` (launch velocity in `vel`) and `Falling` (a flyer lost
   the sky, still moving at `vel`), then call `reportImpact` with the speed.
3. Fly each `Projectile` or `Shot` that has a `shot` number and call
   `resolveShot` when it meets someone or something.
4. Carve the world from `Structure` events: `pos`, `radius`, and force in `value`.

An engine that works out for itself who a fist, beam or blast physically touches
can leave units on `Stance::HoldFire` with `setManualPowers` on, and use the
contact calls instead: `canUsePower`, `payForPower`, then `powerHits` for each
person touched and `powerLands` once where it landed; `weaponHits` and
`weaponLands` do the same for weapons. They judge that one contact and nothing
else, so the engine keeps targeting, flight and broken walls to itself. Around them:

| For | Calls |
|---|---|
| Pulling a trigger | `canFire`, `fired` (returns rounds to send), `scatter`, `aimAt` for lock-on, `caught` |
| Rounds in the air | `nearMiss`, `decoyed`, `tryIntercept` |
| Getting about | `canTravel`, `startTravel`, `endTravel`, `motionOf`, `rushHits` |
| Picking things up | `grip`, `hold`, `drop`, `propHits`, `propLands` |
| The interface | `gun` (rounds, reload), `Unit::fuel`, `Unit::flares` |

Coordinates are metres with z up. `height` and `radius` on a unit are live;
characters grow and shrink.

For the interface: `forecastAttack` gives hit, damage and knock-out chances
before the player commits, `describe()` writes tooltips straight from the data,
and `keepExplanations(true)` makes `explainLastHit()` say in words why the last
melee blow landed or didn't.
