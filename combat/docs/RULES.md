# How a fight works

The depth comes from the way Dominions 6 resolves combat: many small opposed
rolls whose results feed each other. The names, numbers, characters and tempo
are our own. The player never needs to read this page; `forecastAttack` and the
tooltips say what matters.

## The swing

Nearly everything is *my score + swing* against *your score + swing*. A swing is
two six-sided dice where a six counts five and rolls again, averaging a little
over 8. Even scores favour the defender slightly (46%), and there is no upper
limit, so a thug with a crowbar has a tiny, real chance against anybody.

## Landing a blow

1. **Reach.** Someone with a much longer weapon may fend the attacker off.
2. **Nerve.** Against a *daunting* target the attacker needs the resolve to swing.
3. **Hit.** Fighting against Evasion. Every attack you have already faced this
   round costs 1 Evasion (*Crowd Sense* ignores some), so mobs work.
4. **Parry.** If only your Parry saved you, the shield's strength joins your armour.
5. **Where.** A zone of the body the attacker can physically reach.
6. **Harm.** Might + weapon against armour + toughness. Worn armour over tough
   skin gives diminishing returns. A very poor defence swing means a gap was found
   (25% less protection); being tired, helpless or ambushed makes that likelier.
7. **Type.** Slashing adds 25%, piercing ignores 15% of armour, blunt adds 25% to
   the head. Mind, poison and entropy ignore armour altogether.
8. **Ways out.** Afterimages, phasing, plot armour (only against a finishing
   blow), flat soak, mirror fields.
9. **Aftermath.** Knockback, lasting injuries, on-hit effects, retaliation.

Energy resistance is points: each one takes 1 off the blow and a further 2% off
what gets through. Physical resistance is a plain percentage.

Shots use Aim against distance, size, speed and Parry. Evasion counts half.

## Guns

Ranged weapons add a few things to that:

- **Time.** Every gun on a body keeps its own clock, so a tank's machine gun
  rattles on while the cannon reloads. Magazines run dry; ammunition as a whole
  does not, because counting crates is not what this game is about.
- **Bursts** climb: each further round of a pull loses Aim to recoil, less
  *Recoil control*. Some guns jam.
- **Pressure.** Fire that hits or passes close builds pressure, resisted by
  Resolve. At 50 people are *under fire* (worse aim, slower), at 110 ordinary
  fighters are *pinned down*. It fades within a couple of seconds. The fearless
  do not care, and nobody minds bullets that could not hurt them anyway.
- **Armour.** Rifles do next to nothing to a tank. Some missiles come down on
  the thinnest plate. The AI sends rockets at armour and rifles at people.
- **Crossfire.** Each shot a headliner has already faced this round makes the
  next one miss more (up to -10). Twenty rifles on one thug is an execution;
  on a hero it is a set piece. This is what keeps guns and capes in one film.
- **Guided missiles** need a lock, then really fly and turn. Outrun them, out-turn
  them, drop **flares**, or stand near someone with **point defence**, who shoots
  rockets, missiles and bombs out of the air.
- **Silenced** weapons do not give a hidden shooter away.

Discs ricochet to the next person along, boomerangs hit again on the way home and
are out of hand until then, and ropes tether, trip, yank or tie people up. Nobody
ties up a kaiju, but a tow cable round the legs is worth trying.

## Exertion, and why it does not slow the game

Attacks and powers add exertion, from 0 to 200. In Dominions a tired mage falls
unconscious. Here it only makes you sloppier (-1 per 20), and at 100 you are
*winded*: no powers for about a second and a half. What keeps heroes moving is
that **every takedown gives breath back** and shaves half a second off cooldowns,
so wading into a crowd is how you recover. Going all in on a boss is the risk.

## Powers

Twelve sources fuel powers: blaze, storm, tide, stone, cosmos, grave, wild,
mirage, blood, beacon, machine, psyche. A power asks for a level in one or more.
Each level above that makes it stronger and cheaper. **Surge charges** add a level
for one use, or force a power that is one level out of reach. **Links** let
helpers share the cost and raise the leader's ceiling (1, 3, 7 helpers: +1, +2, +3).
Toggles cost exertion each round. Battlefield powers change the whole scene and
end when their caster falls.

Saves against powers: Willpower, Evasion, Might or Resolve, against 11 + half the
level + Penetration.

## Elements react

`reactions.def` holds the chemistry: soaked people conduct, frozen people
shatter, oil and gas go up, floods freeze into ice sheets or turn into live
water, a gravity well struck by cosmic force collapses. None of it is coded by
hand, so new combinations are one short entry each.

## Scale

Size 3 is a person. Each step is about half as tall again.

| Size | Roughly | Who |
|---|---|---|
| -2 | a few cm | Gnat when shrunk, needle swarms |
| 1-2 | cat, dog | drones, Biscuit |
| 3 | person | most heroes, every thug |
| 4-5 | 2.5-4 m | Slagheap, golems, cars |
| 6-7 | 6-10 m | walking tree, tanks, mecha |
| 8-9 | 15-25 m | Sewer King, submarines |
| 10-12 | 30-90 m | kaiju, Titan Frame, the Concrete Saint |

What size does, without any special cases for kaiju:

- **Reach.** You can only hit what is at your height. A squad on foot hacks at a
  giant's legs and can leave it limping. Flyers go for the head.
- **Small is hard to hit, big is hard to miss.** More than two sizes of difference
  starts to show in melee; every size shows at range.
- **Weight.** Knockback falls steeply with size. A punch that sends a person across
  the street barely rocks a giant.
- **Crowds.** Something four sizes bigger hits everyone near the target, and big
  walkers flatten small things underfoot. Evasion is how you get out of the way.
- **Growing and shrinking** is just `size +4` on a status. Might, toughness, health,
  stride, height and clumsiness all follow, and go back afterwards.

- **Speed times size.** `rushHits` and `motionOf` weigh the two together. A fast
  person knocks someone over and stops in a few metres. A fast giant flattens
  them, tires sooner, and needs a couple of blocks to stop.

## Getting about

`travel.def` lists the styles: swinging, leaping, flipping, surfing, teleporting,
super speed and thrusters. Each needs a flag that traits or gear give, costs
exertion (more for the big), and changes the fight while it lasts: a flipping
acrobat is very hard to hit, a speedster harder still to shoot. Finishing cleanly
pays off for a moment: out of a swing you hit harder, and out of a teleport the
first blow is an ambush. Being knocked, held or worn out cuts it short and pays
nothing. Thrusters burn **fuel**, which comes back when they are off; run dry and
you get a *flameout* and a fall. The exhaust shoves and burns whoever is behind,
and a hit can knock the thrusters out.

## Picking things up

Anything in the world is a weight, a length and a material. Might 10 lifts about
120 kg, 20 a small car, 40 a loaded truck, and giants multiply that by their frame,
so a kaiju lifts a building. The closer to your limit, the slower you walk, the
shorter the throw and the more it tires you. Weight, muscle and material set the
damage, length the area. Glass cuts, fuel tanks go up, live cables stun. Held, it
covers you until a blow too hard for the material breaks it.

## Air

Flyers have momentum. Closing speed above 7 m/s adds damage and knockback, so
dives matter; fast movers are harder to shoot. *Winged* craft cannot hover and
make attack runs. Anything that loses flight (webbed, frozen, crushed by gravity,
storm-grounded, knocked down) keeps its speed, falls, and takes the impact. Big
things hurt whatever they land on and wreck the street.

## Water

A unit is on the ground, in the air, on the surface, or submerged. Big things
wade where people swim.

- Ordinary guns cannot fire across the surface. Torpedoes and harpoons can.
- Fire fades to 70% on the surface and 20% below. Sound carries 25% better.
- Electricity arcs at half strength to everyone in the water within 6 m.
- Non-swimmers flounder (-4 to fight and evade) and drown. Sea life is beached
  on land. Falling into water hurts far less than falling on a road.

## Nerve

Squads check their nerve when they lose about a third of their number, when only
a few are left, or when something dreadful is near. Leaders help, and rally
them. A cornered crook may surrender to a hero. Headliners get rattled, not
routed. Mindless things never break but fall apart when their maker does.

## Falling

Ordinary people are out. Heroes and villains are *down* for 30 seconds and any
friend can haul them up. Some villains have a second form. Injuries stay after
the fight, and the worse the single blow, the likelier and nastier they are.

## Machines

A vehicle or mecha is a unit with seats. The first one in is the pilot, whose
fighting, aim, nerve and **power sources** flow into the machine, so a storm hero
in a mecha can fire its storm weapons. Without a pilot it is dead metal that
anyone can steal. With one, a thief has to win the hatch: fight and might plus a
swing against the pilot's, two more for each crew member and a quarter of the
hull's armour (`World::wrest`). Armour depends on facing. Injuries are blown tracks, smashed
sensors, jammed guns and engine fires. Heat is exertion.

## The mood of the district

`Climate` tilts everything a little: heat, flux (cheap, unstable powers) and hope.

## Tempo

Film pacing is a design rule here. In the arena (`combat_arena fight`), a crew of
twenty street toughs lasts a second or two against a powerhouse, even duels
between headliners run about 5 to 25 seconds, and team battles and kaiju 30 to
75. If a change moves those a lot, it is probably wrong.

## What came from where

| Dominions 6 idea | Here |
|---|---|
| Open-ended opposed rolls | The swing |
| Fatigue, encumbrance, unconsciousness | Exertion, strain, winded; takedowns restore |
| Magic paths and levels | Power sources |
| Gems | Surge charges |
| Communions | Links |
| Afflictions | Injuries, with their own set for machines |
| Awe, fear, squad morale, rout | Daunting, dread, nerve, rally, surrender |
| Mirror image, ethereal, luck | Afterimages, phasing, plot armour |
| Repel, harassment, trample | Fending off, gang-up, trample |
| Battlefield enchantments | Scenes |
| Horror marks | Marked by the Beyond |
| Blesses and magic items | Traits and gear |
| Scales | Climate |
| Mounts and riders | Vehicles, mecha and pilots |
