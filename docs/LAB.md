# The lab

Build the **Laboratory** wing at your headquarters, and **The Lab** appears at the top of the **HQ** page. Research under
**The Lab** (Projects) unlocks its equipment. Research never hands you a finished hero or creature.

| Research | What it unlocks |
|---|---|
| Reading Genes | making neohumans |
| Growth Vats | growing creatures |
| Cold Storage | four more jars, and a third sample in one neohuman |
| Control Collars | taking beaten creatures and giants alive, and tracking giants down |
| Containment | procedures 15% safer, and far fewer breakouts |

## Samples

There is a chance of one after a battle you win: from villains (always), creatures, each people that is not human, and
giants (always, two tries). Searching a place with something hidden in it can turn up a shard. You have four jars.

## Making a neohuman

Pick samples, then a volunteer or a prisoner. The button shows the chance that it goes well; more samples and riskier
ones lower it, and a prisoner lowers it by 10 and counts as ruling by force. Three nights later:

- **It went well:** they join the team. Their powers take after the samples, and you can rename and restyle them in the
  hero creator.
- **Not quite:** they join, and spend three nights in bed.
- **It went wrong:** they walk out and attack your home.

## Creatures and collars

One sample that something grows from makes a creature squad in two nights. A bad batch breaks the tank. Collared
creatures march and fight like any squad, and now and then one slips its collar and has to be fought again. With
collars, a beaten creature squad is sometimes taken alive, a champion or a campaign's last giant always is, and
**Track a giant** puts one on the map as a job for your heroes.

## For whoever works on it

Everything is in `assets/data/lab.txt`: samples, costs, odds, what grows and which giants can be tracked. The rules are
in `src/campaign/lab.cpp`, the page in `src/warmap/lab.cpp`. The lab rolls its own dice, so a campaign that never builds
one plays exactly as before. The balance tool's simple player does not use it.

Not built yet: rivals and villains with labs of their own, trading samples, and accidents that make neohumans.
