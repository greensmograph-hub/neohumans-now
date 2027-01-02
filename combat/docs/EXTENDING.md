# Adding to the game

Nearly everything is a few lines in `data/`. Run `combat_arena check` afterwards;
mistakes come back as `file:line: what is wrong`. Entries can refer to each other
in any file and any order.

    [kind id]                 a new thing
    [kind id : parent]        starts as a copy of parent
    key = value               single settings replace, list settings add up
    !key =                    drops what the parent had under that key
    # comment

Kinds: `power status injury trait gear weapon body field reaction scene unit
travel material words rules`.

## A power

```
[power glass_rain]
name = Glass Rain
text = Every window on the block, politely.
source = mirage 2, storm 1
delivery = rain
range = 40
radius = 8
count = 6+1L
exertion = 14
cast = 0.2
cooldown = 8
effect = damage 12+2L slash
effect = status bleeding for=5 chance=50
```

`12+2L` means 12, plus 2 for every level above what the power needs.
It now works in battle, in the character creator, for the AI and in tooltips.

- **delivery**: `self touch strike bolt beam cone burst chain nova rain charge battlefield`
- **target**: `enemy ally any self fallen`
- **ai** (only if the guess is wrong): `attack control heal buff summon escape never`
- `sustain = 3` makes it a toggle. `charges = 1` makes it cost a surge charge.
- Keep `cast` at 0.3 or less unless the wind-up is the point.

## Effects

`effect = <action> [amount] [thing] [options]`

| Action | Meaning |
|---|---|
| `damage 14+2L fire` / `drain ...` | Harm. `drain` heals the user. |
| `heal 20` / `repair 20` | Living things / machines |
| `status id` | Apply a status |
| `knock 15` `launch 15` `pull 15` `throw 30` | Shove. 10 sends a person about 10 m/s. |
| `summon unit 3` / `raise unit 3` | `raise` uses bodies lying nearby |
| `field id` | Leave something on the ground |
| `structure 80` | Force against buildings |
| `exert 10` / `refresh 10` / `charge 1` | Tire, restore, give surge charges |
| `fear 10` / `frighten 2` / `rally 3` | Nerve |
| `cleanse tag,tag` / `cleanse all` / `strip` | Remove harm / remove protections |
| `blink` `revive 40` `transform unit` `injure id` `interrupt` `link` `afterimages 3` `scene id` `power id` | As they sound |

Options: `for=5+1L` (or `forever`), `radius=4` (hits everyone near the target),
`chance=40`, `save=will|evade|might|resolve`, `half`, `pen=2`, `ap` (half armour),
`an` (no armour), `self`, `only=machine,undead`, `not=flyer`, `hostile`.

## Kits: traits, statuses, injuries, gear, scenes

They all share the same parts, so anything one can do the others can too.

```
[trait static_cling]
name = Static Cling
cost = 7
mods = resist_shock +10, evade +1
flags = storm_proof
on_struck = status charged
aura = 4 enemy status slowed for=1
powers = static_bolt
```

Triggers: `on_strike on_struck on_hurt on_kill on_down on_ally_down on_round
on_spawn on_low_health on_cast on_dodge on_expire on_land on_shoot`. Without `self` the
effect lands on the other person involved.

Damage over time is a status with `on_round = damage 3 fire an self`.

A status with `lasting = yes` is part of who someone is, such as a perk: falling
or being stripped does not remove it. `quiet = yes` comes and goes unannounced.

## A character

```
[unit dockside_bruiser : bruiser]
name = Dockside Bruiser
mods = might +3
traits = strong_swimmer
```

Stats are listed in `include/combat/types.h`. 10 is a trained adult. Speeds are
in tenths of a metre a second. `height` and `radius` are real metres.

Flags that change how something moves: `flyer winged swimmer gills submersible
hover trample anchored`.

## A vehicle or mecha

Give it `crew = 2`, `pilot = soldier` and a machine body (`car tank aircraft ship
mecha`), or inherit from `base_vehicle` or `base_mecha`. Nothing else is special.

## A weapon

`range` makes it ranged. Inherit from the nearest thing and change what differs:

```
[weapon dockers_rifle : rifle]
name = Docker's Rifle
damage = 15
magazine = 8
effect = status bleeding chance=20
```

| Key | Meaning |
|---|---|
| `damage element armour might_scale knock blast` | What a hit does. `armour = half` or `ignore` pierces. |
| `structure` | Force on walls: glass 4, timber 18, brick 42, concrete 60, steel 110 |
| `shots rate burst_gap recoil` | Rounds per pull, seconds between pulls, seconds between rounds, Aim lost per round |
| `magazine reload jam` | 0 never runs dry |
| `aim spread falloff min_range precise` | `falloff` is the share of damage lost at full range |
| `suppress` | Pressure per round |
| `lock homing top_attack` | Guided missiles: seconds, degrees a second |
| `speed gravity fuse pierce curve returns bounces` | Flight. 250 m/s and up lands at once when this library flies it |
| `indirect quiet heavy intercepts anti_air anti_ground underwater` | yes or no |
| `look` | `bullet pellets shell rocket missile grenade bomb torpedo laser flame bolt dart net blade disc rope` |

Ammunition and fittings are gear: `on_shoot = status burning chance=35`, or mods to
`gun_damage armor_pierce reload_haste steady flares`. Put a weapon in the hero
creator by adding a `[gear x]` with `weapon = x`.

## A way of getting about

`[travel id]` is a kit that holds while it lasts, with `needs` (a flag), `exertion`,
`upkeep`, `range`, `jump`, `fuel`, `refuel`, `dry` (status when empty), and effects
on `start`, `finish` and `trail`. The engine supplies the motion for each id.

## A material

`[material id]` has `damage`, `toughness`, `element`, `effect` (to whoever it hits)
and `burst` (where it breaks).

## A reaction

```
[reaction frozen_oil]
text = The slick sets like glass
field = oil_slick
element = cold
becomes = ice_sheet
```

## In code

- A new stat, flag, element, source, action or rule is one line in the X-macro
  lists in `types.h` and `data.h`, plus wherever it should matter.
- Nothing holds a `Unit&` across a call that could remove that unit. Keep the
  `UnitId` and call `find` again.
- Anything per-unit runs on that unit's own tick (see `World::step`), never for
  everyone at once. Check with `combat_arena bench 4000`.
- Run `combat_tests`. `everythingFightsEverything` throws the whole catalogue at
  itself, so new data is tested without writing a test. It earns its keep with
  `-DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-O1 -fsanitize=address,undefined"`.

## House style

Original names and stories only. Take ideas about how rules work from anywhere;
never take characters, item names or text.
