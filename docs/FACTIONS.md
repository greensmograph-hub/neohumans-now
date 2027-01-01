# Civilizations and factions in Neohumans

**Design proposal · 2027-01-01 · No runtime changes**

A player should be able to recognize two strangers as members of the same faction, guess how they fight, and spot the one who broke with tradition. The generator should give an artist or mission designer control over each of those decisions.

Start with a single question in Quick Battle. **What would this same rescue crew look like before and after the city flooded?** If changing the date produces a different tactical problem while the crew remains recognizable, the design is working.

## What the player makes

1. Choose a community, a moment in its history and a task such as rescue, pursuit or occupation.
2. Inspect the proposed squad. Each member shows a silhouette, height, battlefield role and a short explanation of why they are here.
3. Pin what matters. Keep a favorite champion, the crew's colors or a particular body plan. Reroll the rest.
4. Put the squad on either side of a skirmish. Inspect individual members with the existing size and kit controls.
5. Compare another era with the same seed. Highlight who stayed, who joined and which tactics changed.

A mission author can stop after step two and hand-edit the roster. A player who only wants a fight can accept the first legal roll.

## Keep five decisions separate

| Decision | What it determines | What stays independent |
|---|---|---|
| Species or body plan | Anatomy, trait ranges, compatible attachments | Loyalty, morality, occupation |
| Civilization | Shared history, habitats, institutions and available technology | Which organization someone joins |
| Faction | Membership, purpose, visual conventions and preferred tactics | Which side the player controls |
| Era | An event and its lasting effects on recruitment, equipment and priorities | Earlier versions of that faction |
| Individual | Role, combat kit, size, personal variations and exceptions | Other members of the squad |

A city can support several competing factions. A single faction can recruit several species. A civilization is optional for a street gang, a research lab or a temporary alliance. Give each group an objective and a reason to disagree with another group, even if they share a body plan.

## Worked example — The Tidekeepers

A municipal rescue service maintains the pumps beneath a coastal city. Members wear a copper stripe down the left side and mark safe routes with three amber lights. Their founding rule is to keep one way out open. These details survive every era.

| Era | What happened | Who joins and what changes | What the opposing player can exploit |
|---|---|---|---|
| Open Harbors | The city pays crews to clear wrecks. | Human riggers and reef-born divers work in pairs. Compact shields, cable reels and high-visibility cloth dominate. | Separate a slow rigger from the fast diver covering its flank. |
| High Water | A seawall fails. The central depot disappears under water. | Rooftop couriers join. Heavy equipment becomes scarce. Aerial scouts guide a single armored rescuer. | Draw the scout beyond the rescuer's reach and pressure the ground crew. |
| Dry Districts | The pumps return under private ownership. Veterans split over who gets protection. | The contracted service fields armored crews. A volunteer branch retains older equipment and recruits displaced divers. | The contractors lack pursuit speed. The volunteers have little staying power. |

The flood changes supply and recruitment. It does not instantly change anyone's anatomy. The political split creates two factions that can appear together, each claiming the same heritage. A mission can put either one on the player's side.

### A four-person High Water draft

These are proposed characters built around existing unit and creature IDs. The prototype would reuse whole combat kits. The jobs below describe the intended way to play them.

| Member | Appearance | Unit kit | Job |
|---|---|---|---|
| Bell Nine, watch captain | Human in a short checked cape | `madame_static` | Drive enemies away from a crowded crossing with area attacks. |
| Ballast, hull specialist | `Iron reef` with a broad shell and copper trim | `big_monday` | Hold the approach and knock attackers off the route. |
| Kitefin, courier | `Ashwing` with amber eyes and a fin crest | `skylance` | Fly ahead, identify ranged threats and attack from a second angle. |
| Wick, line runner | Human in a close-fitting suit with bright cuffs | `quickstep` | Reach isolated opponents and return before being surrounded. |

**First encounter.** Put the crew against two `gunner` units, one `enforcer` and one `rocketeer`. Use a city street as a stand-in for a causeway. For a comparison outside the faction rules, manually replace the courier with a second hull specialist and replay the same map. Record whether reaching the rocketeer becomes harder and whether the crew can still keep a route open. This is a playtest exercise. Automatic rescue scoring, flooding and evacuation AI are future work.

**A named exception.** Bell Nine once sold municipal pumps to keep a shelter running. Both successor factions want the captain. Give Bell Nine one persistent identity, one personal costume detail and one allegiance per scenario. If both sides request the captain, ask the author to choose a side or substitute an ordinary officer. Never silently clone a unique character.

## A starting library of faction concepts

Use these as independent design prompts. The last column identifies mechanics to explore after the roster prototype.

| Group | Readable family resemblance | Tactical identity and limitation | Later experiment |
|---|---|---|---|
| Tidekeepers, aquatic rescue service | Copper trim, shell plates, amber lights | Mobile rescuers depend on a slow anchor | Water routes and evacuation |
| Farwell Survey, alien expedition | Tall necks, offset lenses, mineral sample cases | Scouts guide a few powerful specialists. Poor close defense | Shared target marking |
| Underrail Assembly, subterranean union | Low silhouettes, plated forearms, reflective bands | Holds narrow streets. Vulnerable in open ground | Tunnel entrances |
| Orchard Parliament, animal communities | Branching crests, woven sashes, seed ornaments | Fast flankers rely on one durable defender | Seasonal recruitment |
| Manyhouse, insectoid federation | Faceted eyes, patterned shells, colored antenna tips | Numerous light fighters struggle against area damage | Coordinated retreat signals |
| Court of Borrowed Hours, magical enclave | Layered collars, mismatched sleeves, pendulum badges | Specialists need time to prepare. Disrupt their formation early | Delayed powers with visible warnings |
| Foundry Choir, machine collective | Replaceable limbs, ceramic housings, numbered vents | Durable formations struggle to chase fast opponents | Salvage and repairs |
| Last Address, revenant neighborhood | Faded street clothes, glowing seams, house-number badges | Guardians cluster around one position. Lure them away | Memory-bound return points |
| Fold Pilgrims, displaced travelers | Asymmetric capes, paired rings, luminous joints | Sudden attacks leave fragile members exposed | Temporary passageways |
| Quiet Office, covert human network | Civilian layers, matching glove tabs, concealed optics | Ranged pressure breaks down at close quarters | Disguises and exposure |

## Generation rules

### Build a recognizable family

Give each faction two stable cues at different scales. A shoulder line or head shape reads from the battle camera. A badge, trim pattern or personal tool rewards a close look. Use shape as well as color so the group remains recognizable in poor lighting and for players who cannot distinguish the palette.

Choose two or three traits that can vary freely within a species. For a reef-born diver, keep the shell and vary jaw, arm reach and eye count. A human member can share the same color pattern through a suit. A shell and a suit do not need identical geometry to communicate membership.

Assign one strong silhouette cue per role. A heavy wears broad plates, a runner keeps the shoulders narrow, and a leader gets a distinctive collar. Give the leader one deliberate exception to the group palette. Check all three at gameplay distance.

### Assemble a squad

1. Resolve the selected era from the base record. Apply authored events in chronological order. Preserve the original record and branch explicitly at a schism.
2. Reserve pinned members and named characters. Check side capacity and uniqueness across both teams before filling anything.
3. Fill required jobs first. For High Water, reserve one ground defender and one aerial scout. Choose remaining jobs from weighted preferences without exceeding any role cap.
4. Filter candidates by membership, available equipment, body compatibility and actual kit capabilities. A mandatory flyer requires a flying kit. Cosmetic wings alone are insufficient.
5. Choose among eligible candidates using stable ID order and a seed derived separately for each slot and category. Changing a cuff should leave every power, teammate and opponent unchanged.
6. Apply visual overrides, validate height and inspect attachment conflicts. Prefer the faction's secondary motif if an attachment cannot fit.
7. Show the draft and its reasons. If a required job cannot be filled, identify the conflicting rule and offer an explicit substitution. Leave the current battle untouched.

Use authored role limits before inventing a point economy. Evaluate giant bodies, flight, crowd control and ranged pressure separately. Four ordinary fighters and four giants occupy the same number of slots but pose different risks. Set initial heights from the kit and make size changes visible in the draft.

### Keep the world explainable

Represent history as small, inspectable changes. A flooded depot removes a supply source. A rescue pact adds a recruit pool. A succession crisis creates a new faction ID with a shared predecessor. Each change should explain at least one visible or playable difference.

For future campaigns, distinguish a faction's relationship to another group from its stance in the current mission. Two rivals may cooperate during an evacuation. Record the reason and duration of that truce. A player should be able to answer “Why are they helping me today?” from the briefing.

## Prototype contract

The following is a **proposed data sketch** using the project's text-block conventions. No loader for these blocks exists yet.

```ini
[faction tidekeepers]
home = harbor_city
motifs = copper_trim, amber_lights
roles = defender, scout, officer, runner

[era high_water]
faction = tidekeepers
parent = open_harbors
event = seawall_failure
requires = defender, scout
max_defender = 1
recruits = hull_specialist, courier, watch_captain, line_runner

[recruit courier]
role = scout
creature = Ashwing
kit = skylance
requires = flight
crown = fins
iris = #ffdf56
```

IDs are stable. Display names can change. Validate references and reject cyclic era histories at load time. Store the seed, faction, era, generator version, pins and resolved roster with an exported scenario. The roster preserves a favorite roll if later catalog edits change the available choices. Keep exports separate from the nine Creature Lab saves.

### Fit with the existing code

| Existing system | Use in the first prototype |
|---|---|
| [Creature Lab](CREATURES.md) and [creature traits](../assets/data/creatures.txt) | Resolve a bipedal preset and apply allowed appearance choices. Use hide, trim and silhouette for creature members. |
| [Costumes](../assets/data/creator.txt) and [Mantles](MANTLES.md) | Dress human members. Check for overlapping capes, wings and back equipment. |
| [Unit definitions](../assets/data/units.txt) | Copy movement, health and powers from a complete kit. Keep source IDs intact. Height already affects physical interactions. |
| [Quick Battle](../src/client/quick_menu.cpp) | Preview copies and stage up to four player units or eight opponents. Ask before replacing a manually assembled lineup. |
| [Architecture](ARCHITECTURE.md) | Keep drafting independent of rendering. Pass resolved unit definitions through the current battle entry point. Add simulation rules only when gameplay needs them. |

The current creature body system is bipedal. Do not promise working quadrupeds, vehicles, underwater navigation or wearable human gear on arbitrary anatomy in this prototype. A future reinforcement or summon should reference a legal recruit and obey an explicit battlefield cap.

## Delivery and playtest plan

| Stage | Deliverable | Exit check |
|---|---|---|
| 1 · One crew | Hand-author the High Water draft and its four opponents using existing kits. | Play both sides. Verify flight, size, powers and control. Read the scout and defender from the battle camera. |
| 2 · Repeatable drafts | Add seeded choice, pinned slots, role checks and a draft preview. | Repeat 100 seeds. No overfilled rosters, duplicate champions or illegal kits. A cosmetic reroll leaves simulation inputs unchanged. |
| 3 · Living history | Add Open Harbors, the flood and the two Dry Districts branches. | Compare identical seeds across eras. Players can identify the common origin and explain one tactical change. |
| 4 · Wider world | Add a contrasting machine faction and one temporary alliance. | Reuse the same generator without faction-specific code. Replay an exported encounter after editing a catalog entry. |

**Can players recognize the Tidekeepers when every member has a different body?** Show an unlabeled squad beside a rival group in grayscale, then in color. Ask players to group the characters and identify the defender. If they need the biographies to answer, revise the silhouettes before adding more factions.

## Reference notes

The [Dominions 5 nations index](https://illwiki.com/dom5/nations) groups nations by era and overlapping capabilities. [Early](https://illwiki.com/dom5/xibalba-ea), [Middle](https://illwiki.com/dom5/xibalba-ma) and [Late Xibalba](https://illwiki.com/dom5/xibalba-la) illustrate how a disaster can change a population and its fighting style. [Agartha](https://illwiki.com/dom5/agartha-ma) suggests how later inhabitants might reinterpret inherited technology. [Caelum](https://illwiki.com/dom5/caelum-ea) offers a model for internal variation, and [Ermor](https://illwiki.com/dom5/ermor-ma) for a catastrophe with political consequences. The Neohumans groups, events and encounter above are original proposals.
