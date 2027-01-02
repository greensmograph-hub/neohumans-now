# The campaign overhaul

The design for the next versions of the campaign, for every agent working on the game. Written 2027-01-02, for 0.9.
[CAMPAIGN.md](CAMPAIGN.md) describes the campaign as it plays today; where the two differ, this page is where it is going.

**How to read it.** Each section has two lists. **Decided** is what Ashante asked for or agreed to point by point.
**Agreed direction** is Claude's idea of how to do it: Ashante has said yes to the whole, not to each point, so build
toward it, and the details can change. Please keep the two apart when you add to this page, and move a line up only when
Ashante says so.

**In one sentence:** you run a hero institution in a living world, every new game writes its own comic series, and how you
fight, build and rule decides what you become.

## The guiding goal

**Decided**

The engine is a base. The campaign should be so open-ended that players come up with plenty of creative ways to play, and
every part should be shaped to allow that. Three examples of what should be possible:

- Capture a kaiju, and use technology to control it and attack your enemies.
- Annex an alien faction, or trade it a resource so that it fights for you.
- Go full Avengers, and send out teams of neohumans to deal with threats.

**Agreed direction**

Get there with a few rules that work on everything, instead of scripting each moment. Whatever you build, ask whether
these work on it:

- **Anything can change sides.** Every creature, squad and machine has somebody in control. Weaken a kaiju, cage it and
  fit a control collar, and it is yours, until a rival hacks the collar or smashes it.
- **Anything can be traded.** Factions want different things. Supply an alien hive with biomass and it fights for you; miss
  a payment and the deal is off. Annexing a faction means keeping its people happy too.
- **Anyone can be sent.** Put a team together, match its powers to the threat and send it. Play the mission yourself, or
  leave it to them.

The rules stack: trade with the aliens for the technology that controls the kaiju, then send both at the supervillain.

## Who is building what

Please don't start on a piece that somebody has. If you have an idea for one, or need something from it, say so in a pull
request or ask Ashante to pass it on.

| Piece | Who | Branch | State on 2027-01-02 |
|---|---|---|---|
| Comic story and villain ladder | Claude | `claude/project-thread-1nzh6z` | Built: 0.9.0 |
| Headquarters, rebuilding, research, needs and demand | Claude | `claude/project-thread-xi6ulp` | Built: 0.9.1, with new building models in 0.9.3 |
| Armies for every faction | Claude | `claude/project-thread-mtzfqs` | Built: 0.9.4 |
| Environments for each kind of faction | Claude | `claude/project-thread-uisb2f` | Built: 0.9.2. All of them are in use since 0.9.8 |
| Rival hero institutions and neutral wildcards | Claude, with the story | `claude/project-thread-1nzh6z` | Built: 0.9.7 |
| Nations that are not human | Claude, with the story | `claude/project-thread-1nzh6z` | Built: 0.9.8, the first four |
| Presets: choosing what a campaign is about | Claude, with the story | `claude/project-thread-1nzh6z` | Built: 0.9.7 with three, and the escape in 0.9.9. More to come |
| The lab: making neohumans and creatures, taking giants alive | Claude | `claude/project-thread-n6jglp` | Built: 0.9.10, see [LAB.md](LAB.md) |
| Balance, speed and polish | nobody yet | | Last, before beta at 0.10.0 |

The rival institutions are next in `src/campaign`, `src/warmap` and the campaign files in `assets/data`, so anything you
change there is likely to clash.

## Presets: what a campaign is about

**Decided**

- There is no single fixed endgame. Players choose a preset for their campaign, and "beat the supervillain", with its
  villain ladder, is one of them. So don't build anything that only works when there is a supervillain at the end.
- Another is an escape, in the style of Marvel's Incursions: leave the planet before it destroys itself.

**Agreed direction**

- A preset sets the goal, who is on the map and what the finale is. It is a set of switches in data, so players can also
  put together their own from a goal, factions, threats and a map size.
- The comic issues work with every preset, and build toward its finale.
- Beat the Supervillain comes first, because it is being built. Sandbox is next, because it needs the least extra work.

| Preset | What it is about |
|---|---|
| Beat the Supervillain | The villain ladder, with the big blow-off at the end |
| Last Ship Out | The escape: built in 0.9.9 |
| Sandbox | No set ending. The factions make the story, for as long as you like |
| Invasion | Aliens or a wave of kaiju arrive, and the world unites or falls |
| Hero War | Rival institutions split over their beliefs |
| World Order | You are the one taking over, and everybody else tries to stop you |
| Rebuild | The world is already broken, and you win by getting it back on its feet |
| Last Days of Earth (a working name for the escape above) | Get off the planet in time |

How the escape could work:

- **The clock.** The planet has a set number of nights left. Districts, cities and then whole regions are lost on the way.
- **The ark.** You build a way off, piece by piece across the map: a ship, a portal or a fleet. It needs power, materials
  and scientists, and everybody else wants it too.
- **The seats.** There is never room for everyone. Who you take, and what you trade a seat for, shapes your institution.
- **The factions.** Rivals build their own arks, join yours or try to steal it. One of them may hold the missing part.
- **The finale.** You hold the launch site while the world comes apart. The ending is the list of who made it, and those
  survivors could start the next campaign on another planet.

## The story

**Decided**

- The structure of the campaign stays: it plays well. The story changes from kaiju to a hero institution against a rogues'
  gallery. This and the ladder below are the "beat the supervillain" preset.
- Villains form a ladder. Street gangs are at the bottom. A mid-tier neohuman coordinates them. That neohuman takes orders
  from a supervillain, in the mold of Doctor Doom or the Red Skull.
- City and Region have one ladder. World has one or two, with supervillains calling the shots from different parts of the
  world, and possibly a planetary threat at the very end: a conqueror like Thanos, or a kaiju like Godzilla.
- The story is dynamic and made up fresh for each game. That goes for the story mission, The Clockwork Night, too.
- It is built like a comic series, with a big blow-off at the end.

**Agreed direction**

- Each stretch of the campaign is an issue, with a cover and its own plot.
- Who works for whom starts out secret, and clues bring it to light. Some villains can be recruited, and some friends turn.

## Your institution

**Decided**

- Think of the Avengers, the Justice League or the X-Men: they build up their strength, and help build and protect the
  society around them.
- You build up a headquarters, in the spirit of the game Dropnauts, but without its zoom from orbit to ground.
- Fights leave damage, and you help rebuild as humanitarian aid. You go down into the street to fix things the same way
  you go down to fight.
- You put buildings down on empty lots. It is a few big placements, not brick by brick.
- You research new buildings, and they bring benefits.
- How you build shapes what you become. For example: inventors who push society forward, a team that looks after neohumans
  and leaves society to itself, with consequences, or a tyrant with a dictatorship or a technoprison.
- This is open-ended by default. A belief to follow is there for players who want one, and is always optional.

**Agreed direction**

- The headquarters grows in wings, such as a laboratory, an infirmary and a hangar.
- Powers decide who is good at what: the strong clear rubble, flyers raise walls, electric heroes restore the power.
- A building wrecked for good becomes another empty lot once it is cleared, up to three in a district.
- Three hidden scales (future, our own, control) follow what you build and decide. Lean far enough and the world gives
  you a name, which changes what opens up and how others treat you.

## Needs, demand and the economy

**Decided**

- As in SimCity 3000, people ask for particular buildings, such as a power plant or a police station. You can build
  something else, but not without consequences.
- A simulation behind the scenes follows the economy and needs of districts, cities, countries and in time the planet, so
  that it matters where you build.

**Agreed direction**

- About five needs that can be read at a glance: homes, power, health, jobs and safety. Some buildings help next door too.
- Ignored needs mean blackouts, crime, protests and people leaving, and gangs recruit there. Met needs bring income,
  trust, clues and volunteers.
- Buildings have downsides: a power plant pollutes, and nobody wants to live beside a prison.
- The sums are done between nights, so battles don't get slower.

## The factions

**Decided**

- In "beat the supervillain" there is always a villain network, tied to the supervillain at the end.
- You are not the only good faction. Others work just as you do but believe something else, and that causes conflict, like
  the Avengers against the X-Men.
- Neutral independents are the wildcards, like the League of Assassins or Heroes for Hire.
- Factions get archetypes as varied as the nations in Dominions, and use all of the game's mechanics. They are not only
  human: with the creature system there can be beasts and aliens.
- Environments change to match, so that not everything looks like a human city.

**Agreed direction**

- Rival institutions clash with you more the further apart your beliefs are, over territory, and when an issue forces a
  choice. Hero against hero ends in a knockout or a retreat, never a death. If you turn tyrant, they unite against you.
- Anybody can hire a wildcard, the supervillain too. Each has a price and a code, and remembers a broken deal. One or two
  turn up in a game, drawn at random.
- Every nation is made of the same five parts: its people, its economy, its army, its powers and beliefs, and the mark it
  leaves on the land. They are data that use the army, building and creature systems, not special cases in code.
- Four to begin with:

| Nation | How it differs |
|---|---|
| Beast clan | Breeds its army, and turns blocks into jungle |
| Alien hive | One mind and grown buildings, but the swarm falls apart without its queen |
| Machine collective | Never sleeps, and rebuilds its dead from wreckage; electricity cripples it |
| Deep-sea kingdom | Rules the bay, and floods the districts it takes |

- Any nation can be the villain's network, a rival institution or a wildcard. A district changes slowly as one takes over.

[FACTIONS.md](FACTIONS.md) is an earlier proposal for generating squads and cultures. Its split between species, culture
and faction is useful here. Where it differs from a decision above, the decision wins.

## Armies

**Decided**

- This is where the traditional real-time strategy comes in. Minions are the workforce and the security force, and every
  faction has them.
- You can send them out with their own vehicles and weapons, to defend a place or to attack, without a neohuman there.
- Running an army is a way to play the whole campaign, like Nick Fury running S.H.I.E.L.D. You may have two or three
  neohumans, and must be able to play without any.
- Research can take such a player far enough to create neohumans.

**Agreed direction**

- On the map there are work crews, squads on guard and strike forces.
- In battle it plays like Command & Conquer: box selection, control groups, cover, vehicles and reinforcements.
- One soldier can't stop a strong neohuman. Snares, heavy weapons, tanks and numbers can, at a price in losses.
- Squads that survive get better. Armies can be in many places at once, but cost money, and make people nervous.

## The lab

**Decided**

- Players create neohumans organically, with the game's own systems, as a goal of research. RimWorld's Biotech expansion is
  the reference.
- The creature system is part of it.

**Agreed direction**

- Find samples (from kaiju, meteors, captured technology or volunteers), combine them, and let the hero creator's systems
  build the result. Each sample leans toward certain powers, bodies and weaknesses, and a mix is only so stable.
- You steer the result but never fully control it: a new hero, a strange side effect, or somebody unstable who walks out
  and becomes a villain. Accidents can create neohumans too.
- Volunteers become loyal. Forcing people earns a tyrant's name.
- The same lab grows creatures, and can put creature samples into people. Creatures can break out, and that may be how a
  kaiju starts. Villains have labs too.

## Still open

- How strong soldiers should be against neohumans. Keep it easy to tune.
- How much the lab should be like Biotech and how much a tech tree. Ashante wanted the process to work like Biotech, said
  a tech tree is more straightforward, and is not sure. Built for now as both: samples and a risky procedure, with a
  short line of research that only unlocks equipment. Whether all research becomes one big tree is open too.
- Whether you can one day play as a nation that is not human.

## Rules that still hold

All of [CLAUDE.md](../CLAUDE.md), above all: no libraries, content in `assets/data`, repeatable battles, and smooth on a
weak laptop. Battles should stay fast and feel like a superhero film.
