#include "game/defs.h"

namespace neo {

Defs loadDefs(const std::vector<DataBlock>& data, std::vector<std::string>& errors) {
  Defs d;
  for (auto& b : data) {
    if (b.type != "unit") { errors.push_back(b.where + ": unknown block type '" + b.type + "'"); continue; }
    UnitDef u;
    if (const std::string* base = b.find("like")) {  // start from another unit
      if (auto* o = d.find(*base)) u = *o; else errors.push_back(b.where + ": unit '" + *base + "' is not defined yet");
    }
    u.id = b.id;
    u.name = b.str("name", u.name.empty() ? b.id : u.name);
    u.role = b.str("role", u.role);
    u.body = b.str("body", u.body);
    u.height = b.num("height", u.height); u.density = b.num("density", u.density);
    u.hero = b.flag("hero", u.hero); u.boss = b.flag("boss", u.boss); u.civilian = b.flag("civilian", u.civilian);
    if (auto* t = b.find("travel")) {
      if (*t == "run") u.travel = Travel::Run; else if (*t == "fly") u.travel = Travel::Fly; else if (*t == "leap") u.travel = Travel::Leap; else if (*t == "dash") u.travel = Travel::Dash;
      else errors.push_back(b.where + ": unknown travel '" + *t + "'");
    }
    u.speed = b.num("speed", u.speed); u.accel = b.num("accel", u.accel); u.turn = b.num("turn", u.turn);
    u.flies = b.flag("flies", u.flies); u.hover = b.flag("hover", u.hover);
    u.flySpeed = b.num("fly_speed", u.flySpeed); u.flyAccel = b.num("fly_accel", u.flyAccel); u.flyTurn = b.num("fly_turn", u.flyTurn); u.cruise = b.num("cruise", u.cruise);
    u.swims = b.flag("swims", u.swims); u.swimSpeed = b.num("swim_speed", u.swimSpeed);
    u.hull = b.flag("hull", u.hull); u.aquatic = b.flag("aquatic", u.aquatic) || u.hull; u.waterRun = b.flag("water_run", u.waterRun);
    u.swimAccel = b.num("swim_accel", u.swimAccel > 0 ? u.swimAccel : u.swimSpeed * 1.6f); u.swimTurn = b.num("swim_turn", u.swimTurn > 0 ? u.swimTurn : 5);
    u.draught = std::clamp(b.num("draught", u.draught), .1f, .95f); u.dive = b.num("dive", u.dive);
    u.length = b.num("length", u.length); u.beam = b.num("beam", u.beam); u.spine = b.integer("spine", u.spine);
    u.sight = b.num("sight", u.sight); u.sightAngle = b.num("sight_angle", u.sightAngle);
    u.health = b.num("health", u.health); u.energy = b.num("energy", u.energy); u.armor = b.num("armor", u.armor); u.regen = b.num("regen", u.regen);
    u.rules = b.str("rules", u.rules);
    u.basic = b.str("basic", u.basic);
    if (b.find("powers")) u.powers = b.list("powers");
    if (u.powers.size() > 4) { errors.push_back(b.where + ": at most four powers"); u.powers.resize(4); }
    DataBlock look = u.look;
    for (auto& kv : b.values) { bool found = false; for (auto& o : look.values) if (o.first == kv.first) { o.second = kv.second; found = true; } if (!found) look.values.push_back(kv); }
    look.id = b.id;
    u.look = look;
    if (u.height <= 0 || u.basic.empty()) errors.push_back(b.where + ": a unit needs a height above 0 and a basic attack");
    d.units[u.id] = u;
  }
  return d;
}

}  // namespace neo
