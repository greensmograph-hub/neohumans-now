#pragma once
#include "campaign/campaign.h"
#include "game/skirmish.h"
#include "world/world.h"

namespace neo {

struct Briefing { Skirmish fight; MapSpec map; uint32_t seed = 1; };
std::string builtBy(const Campaign& c, int district);   // the habitat of whoever made the place what it is; empty for people
std::string heldBy(const Campaign& c, int district);   // the habitat that whoever holds or marked it has made of a district, or nothing
Briefing brief(const Campaign& c);             // of the battle that waits
Result debrief(const SkirmishResult& r);
Briefing briefRebuild(const Campaign& c, int at);   // going down to mend that district
Rebuilt debriefRebuild(const SkirmishResult& r);

}  // namespace neo
