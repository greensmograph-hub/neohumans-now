#include "beast/nature.h"
#include <algorithm>
#include <cmath>
#include "combat/data.h"

namespace neo {
namespace {
namespace nh = ::nh::combat;
using nh::Stat;

BeastAct actOfPower(const nh::PowerDef& p) {
  switch (p.delivery) {
    case nh::Delivery::Charge: return BeastAct::Gore;
    case nh::Delivery::Nova: return p.ai == nh::AiUse::Control ? BeastAct::Roar : BeastAct::Slam;
    case nh::Delivery::Strike: case nh::Delivery::Touch: return BeastAct::Lash;
    case nh::Delivery::Self: case nh::Delivery::Battlefield: return BeastAct::Roar;
    default: return BeastAct::Breath;
  }
}
std::string number(float v) { char t[32]; std::snprintf(t, sizeof t, "%.3g", double(v)); return t; }
}  // namespace

BeastNature natureOf(const nh::Database& db, const Beast& b, const BeastShape& s) {
  BeastNature n;
  const Skeleton& sk = s.skeleton;
  const float k = b.size / sk.height;                 // metres per recipe unit
  const int surface = b.paint.surface;
  const float dense = surface == 6 ? 2.4f : surface == 7 ? 4.f : surface == 3 ? .6f : 1.f;   // stone, metal, feathers
  n.mass = std::max(1000 * s.volume * k * k * k * dense, .01f);
  n.length = sk.length * k; n.beam = sk.halfWidth * 2 * k;
  const float m = std::cbrt(n.mass);                  // a person comes to 4.3
  auto count = [&](auto&& yes) { int c = 0; for (auto& p : b.parts) c += yes(p); return c; };
  auto part = [&](PartKind kind) -> const BeastPart* { for (auto& p : b.parts) if (p.kind == kind) return &p; return nullptr; };

  // ---- strength and toughness ----
  float muscle = 0, legs = 0;
  for (auto& l : b.limbs) if (l.kind == LimbKind::Leg || l.kind == LimbKind::Arm) { muscle += l.muscle; legs++; }
  muscle = legs > 0 ? muscle / legs : .4f;
  n.might = std::clamp(int(6.3f * std::sqrt(m) * (.88f + .3f * muscle)), 1, 110);
  n.hp = std::clamp(int(3.6f * std::pow(m, 1.5f)), 2, 9000);
  n.size = std::clamp(int(std::lround(3 + 2.4f * std::log(m / 4.4f))), 1, 12);
  static const int skin[] = {1, 1, 3, 0, 5, 0, 9, 12, 5};   // hide, fur, scales, feathers, chitin, slime, stone, metal, bark
  n.hide = skin[size_t(surface)] + (part(PartKind::Shell) ? 4 : 0) + count([](auto& p) { return p.kind == PartKind::Plates || p.kind == PartKind::Spikes; }) + std::max(0, int(5.5f * std::log(m / 4.4f)));
  n.hide = std::clamp(n.hide, 0, 30);
  n.evade = std::clamp(int(std::lround(13 - 2.3f * std::log(m))), 2, 16);
  n.fight = b.temper == "fierce" ? 13 : b.temper == "timid" ? 8 : 10;
  n.resolve = b.temper == "fierce" ? 17 : b.temper == "timid" ? 7 : 12;

  if (b.hp) n.hp = b.hp;
  if (b.might) n.might = b.might;
  if (b.hide) n.hide = b.hide;

  // ---- getting about ----
  bool stiff = false, fin = false;
  float wing = 0;
  bool insect = false;
  for (auto& l : b.limbs) {
    stiff |= l.kind == LimbKind::Leg && l.end == LimbEnd::Pad;
    fin |= l.kind == LimbKind::Fin;
    if (l.kind == LimbKind::Wing) { wing = std::max(wing, l.length * (l.pair ? 2.f : 0.f)); insect |= l.style == WingStyle::Insect; }
  }
  const float heavy = std::min(1.f, std::pow(600 / n.mass, .07f));
  const bool fluke = part(PartKind::Fluke), tailFin = part(PartKind::TailFin) && wing <= 0;
  if (sk.legs) n.speed = std::clamp(11.5f * std::pow(std::max(sk.legLength * k, .01f) / .6f, .35f) * (stiff ? .75f : 1) * (sk.legs == 2 ? .8f : sk.legs > 4 ? .9f : 1) * heavy, 1.5f, 17.f);
  else n.speed = std::clamp(3.4f * std::pow(sk.length * k, .3f) * heavy, .8f, 9.f);
  n.waterOnly = !sk.legs && (fin || fluke || tailFin);
  if (n.waterOnly) n.speed = .6f;
  n.gills = n.waterOnly && !fluke;
  const float body = std::pow(std::max(sk.length * k, .1f), .3f);
  n.swimSpeed = std::clamp((fluke || tailFin ? 7.5f : fin ? 6.f : sk.legs ? 2.2f : 3.5f) * body, 1.f, 24.f);
  for (auto& l : b.limbs) if (l.kind == LimbKind::Tentacle) n.swimSpeed = std::max(n.swimSpeed, 5 * body);
  // Comic-book flight: the wings only have to look as if they could.
  n.flies = wing > sk.length * .75f && !b.grounded;
  if (n.flies) { n.hover = insect || wing * k < 1.2f; n.flySpeed = std::clamp(15 * std::pow(wing * k, .25f), 9.f, 42.f); }

  // ---- natural weapons ----
  const float h = b.head.size * k, front = (sk.reachFront - sk.bones[size_t(sk.root)].pos.z) * k;
  // reach is measured from the edge of the body the movement rules see, which is a narrow one.
  const float nose = std::max(front - .35f * std::pow(b.size / 1.8f, 1.05f), .2f * b.size);
  auto weapon = [&](const char* from, BeastAct act, float reach, float blow) { n.weapons.push_back({from, {}, act, std::max(reach, .25f), blow, true}); };
  const bool venom = std::find(b.gifts.begin(), b.gifts.end(), "venom") != b.gifts.end();
  switch (b.head.mouth) {
    case Mouth::Jaws: weapon("beast_bite", BeastAct::Bite, nose, .55f + .5f * b.head.teeth + .25f * b.head.jaw + .15f * float(b.head.count - 1)); break;
    case Mouth::Beak: weapon("beast_peck", BeastAct::Peck, nose, .8f + .2f * b.head.jaw); break;
    case Mouth::Mandibles: weapon("beast_mandibles", BeastAct::Bite, nose, .9f + .2f * b.head.jaw); break;
    case Mouth::Maw: weapon("beast_bite", BeastAct::Bite, nose, 1.1f); break;
    default: break;
  }
  if (const BeastPart* p = part(PartKind::NoseHorn) ? part(PartKind::NoseHorn) : part(PartKind::Tusks) ? part(PartKind::Tusks) : part(PartKind::Antlers) ? part(PartKind::Antlers) : part(PartKind::Horns))
    weapon("beast_horns", BeastAct::Gore, nose + p->size * k * .4f, .8f + std::min(p->size * k / std::max(h, .01f), 3.f) * .17f);
  bool tentacle = false, hoof = false;
  for (auto& l : b.limbs) {
    const float armReach = std::max(l.length * k * .8f, nose * .8f), big = std::min(l.endSize / std::max(b.head.size, .001f), 2.f);
    if (l.kind == LimbKind::Tentacle && !tentacle) { tentacle = true; weapon("beast_tentacles", BeastAct::Lash, l.length * k * .7f, 1.25f); }
    const bool arm = l.kind == LimbKind::Arm;
    if (l.kind != LimbKind::Arm && l.kind != LimbKind::Leg) continue;
    if (l.end == LimbEnd::Claw || l.end == LimbEnd::Talon) weapon("beast_claws", BeastAct::Claw, arm ? armReach : nose, (arm ? .95f : .6f) + .2f * big);
    if (l.end == LimbEnd::Paw && !arm && b.paint.surface == 1 && b.temper == "fierce" && l.at > .5f) weapon("beast_claws", BeastAct::Claw, nose, .75f);
    if (l.end == LimbEnd::Tendrils && !tentacle) { tentacle = true; weapon("beast_tentacles", BeastAct::Lash, armReach + l.endSize * k * 1.5f, 1.1f); }
    if (l.end == LimbEnd::Blade) weapon("beast_scythes", BeastAct::Claw, armReach + l.endSize * k * 2, 1.2f);
    if (l.end == LimbEnd::Pincer) weapon("beast_pincers", BeastAct::Claw, armReach, 1.05f + .1f * big);
    if (l.end == LimbEnd::Club || (l.end == LimbEnd::Hand && l.at > .5f)) weapon("beast_fists", arm || sk.legs < 4 ? BeastAct::Claw : BeastAct::Slam, arm ? armReach : nose, 1.15f);
    if (l.end == LimbEnd::Hoof || l.end == LimbEnd::Pad) hoof = hoof || !arm;
  }
  if (hoof && sk.legs >= 4) weapon("beast_hooves", BeastAct::Slam, nose, .78f);
  const BeastPart* sting = part(PartKind::Stinger);
  if (sting) weapon("beast_sting", BeastAct::TailSweep, nose, 1.0f);
  if (n.weapons.empty()) weapon("beast_body", BeastAct::Gore, nose, .8f);
  std::stable_sort(n.weapons.begin(), n.weapons.end(), [](auto& x, auto& y) { return x.blow > y.blow; });
  // The same weapon twice is one weapon, used more often.
  for (size_t i = 0; i < n.weapons.size(); i++) for (size_t j = n.weapons.size(); j-- > i + 1;) if (n.weapons[j].from == n.weapons[i].from) { n.weapons[i].blow += .05f; n.weapons.erase(n.weapons.begin() + long(j)); }

  // ---- powers ----
  const float reach = std::pow(std::max(b.size, sk.length * k * .6f) / 1.5f, .75f), blow = std::pow(float(n.might) / 13, 1.15f);
  auto power = [&](const std::string& from, BeastAct act, float r) {
    for (auto& p : n.powers) if (p.from == from) return;
    if (n.powers.size() < 4) n.powers.push_back({from, {}, act, std::clamp(r, .35f, 9.f), std::clamp(blow, .3f, 7.f), false});
  };
  for (auto& g : b.gifts) {
    if (db.traits.find(g) != nh::kNone) n.traits.push_back(g);
    else if (const nh::DefId p = db.powers.find(g); p != nh::kNone) power(g, actOfPower(db.powers[p]), std::min(reach, 3.f));   // further, and one blast covers the whole screen
  }
  float tail = 0;                                     // how much of the body trails behind the hips
  if (sk.hips > 0) tail = float(sk.hips) / float(sk.spine) * sk.length * k;
  if (sk.legs >= 4 && (part(PartKind::NoseHorn) || part(PartKind::Horns) || part(PartKind::Tusks) || part(PartKind::Antlers) || hoof)) power("beast_charge", BeastAct::Gore, std::min(reach, 3.f));
  else if (sk.legs && n.mass < 3000 && b.temper != "timid" && (n.weapons[0].from == "beast_bite" || n.weapons[0].from == "beast_claws" || n.weapons[0].from == "beast_scythes")) power("beast_pounce", BeastAct::Claw, std::min(reach, 2.5f));
  if (venom && !sting) power("beast_spit", BeastAct::Breath, std::min(reach, 3.f));
  if (part(PartKind::TailClub) || part(PartKind::TailBlade) || (tail > 1.2f && n.mass > 150 && sk.legs)) power("beast_tail", BeastAct::TailSweep, std::max(tail / 2.6f, 1.f));
  if (!sk.legs && !n.waterOnly && !tentacle) power("beast_grab", BeastAct::Bite, std::max(nose / 2, .5f));
  if (n.mass > 2500 && sk.legs) power("beast_stomp", BeastAct::Slam, reach);
  if (n.flies && !insect && wing * k > 2) power("beast_wings", BeastAct::Roar, std::pow(wing * k / 3, .7f));
  if (n.mass > 120 && b.head.mouth != Mouth::None && b.head.mouth != Mouth::Mandibles && b.temper == "fierce") power("beast_roar", BeastAct::Roar, reach);
  if (n.size >= 9) n.traits.push_back("colossal");
  if (b.temper == "fierce" && n.size <= 3 && db.traits.find("pack_tactics") != nh::kNone) n.traits.push_back("pack_tactics");

  for (auto& w : n.weapons) { const nh::DefId id = db.weapons.find(w.from); if (id != nh::kNone) w.name = db.weapons[id].name; }
  for (auto& p : n.powers) { const nh::DefId id = db.powers.find(p.from); if (id != nh::kNone) p.name = db.powers[id].name; }
  return n;
}

std::string enlistBeast(nh::Database& db, Defs& defs, std::vector<DataBlock>& looks, const Beast& b, const BeastNature& n) {
  const std::string base = "beast_" + b.id;
  // Overwrites the copy made for an earlier version of the same creature.
  auto put = [](auto& table, auto def) { const nh::DefId old = table.find(def.id); if (old == nh::kNone) return table.add(std::move(def)); table[old] = std::move(def); return old; };
  const nh::DefId human = db.units.find("base_human");
  nh::UnitDef u;
  if (human != nh::kNone) u.base = db.units[human].base;
  u.id = base;
  for (int i = 2; db.units.find(u.id) != nh::kNone; i++) u.id = base + "_v" + std::to_string(i);
  u.name = b.name; u.lore = b.text;

  auto set = [&](Stat s, int v) { u.base.set(s, v); };
  set(Stat::Hp, n.hp); set(Stat::Might, n.might); set(Stat::Hide, n.hide); set(Stat::Size, n.size);
  set(Stat::Evade, n.evade); set(Stat::Resolve, n.resolve); set(Stat::Armor, 0); set(Stat::HeadArmor, 0);
  set(Stat::Fight, n.fight + std::min(int(n.weapons.size()) - 1, 3));
  set(Stat::Speed, std::max(1, int(n.speed * 10))); set(Stat::FlySpeed, int(n.flySpeed * 10)); set(Stat::SwimSpeed, int(n.swimSpeed * 10));
  if (n.size >= 6) { set(Stat::Recover, 5); set(Stat::Strain, 1); }

  bool arms = false, wings = false;
  float legs = 0;
  for (auto& l : b.limbs) { arms |= l.kind == LimbKind::Arm; wings |= l.kind == LimbKind::Wing; legs += l.kind == LimbKind::Leg ? (l.pair ? 2.f : 1.f) : 0.f; }
  const char* form = n.size >= 9 ? (wings ? "winged_kaiju" : "kaiju") : legs == 0 ? (n.waterOnly ? "aquatic" : "serpent") : legs == 2 && arms ? "humanoid" : wings ? "winged" : "beast";
  u.body = db.bodies.find(form);
  u.flags = nh::bit(nh::Flag::Animal) | nh::bit(nh::Flag::Swimmer);
  if (n.size >= 9) u.flags |= nh::bit(nh::Flag::Kaiju);
  if (n.mass > 2500) u.flags |= nh::bit(nh::Flag::Trample);
  if (n.gills || n.waterOnly) u.flags |= nh::bit(nh::Flag::Gills);
  if (n.flies) u.flags |= nh::bit(nh::Flag::Flyer);
  u.height = b.size; u.radius = std::max(.35f * b.size / 1.8f, .1f); u.sight = 60;
  u.value = std::max(1, n.hp / 4 + n.might);
  for (auto& t : n.traits) if (const nh::DefId id = db.traits.find(t); id != nh::kNone) u.traits.push_back(id);

  // The first weapon is the basic attack. The others make it quicker to strike again.
  if (!n.weapons.empty()) {
    const auto& a = n.weapons[0];
    if (const nh::DefId from = db.weapons.find(a.from); from != nh::kNone) {
      nh::WeaponDef w = db.weapons[from];
      w.id = base + "." + a.from;
      w.reach = a.reach;
      w.damage = int(std::lround(float(w.damage) * a.blow));
      w.rate *= std::clamp(std::pow(float(n.size) / 3, .35f), .8f, 1.6f) / (1 + .12f * float(std::min(int(n.weapons.size()) - 1, 3)));
      w.knock *= std::clamp(std::pow(float(n.might) / 13, .8f), .5f, 4.f);
      w.structure = n.mass > 600 ? std::min(float(n.might) * 2.1f, 160.f) : 0;
      const bool venom = std::find(b.gifts.begin(), b.gifts.end(), "venom") != b.gifts.end();
      if (const nh::DefId poison = db.statuses.find("poisoned"); venom && poison != nh::kNone && a.from != "beast_sting") { nh::Effect e; e.op = nh::Op::ApplyStatus; e.ref = poison; e.seconds.base = db.statuses[poison].seconds; e.amount.base = 1; w.effects.push_back(e); }
      u.weapons.push_back(put(db.weapons, w));
    }
  }
  looks.erase(std::remove_if(looks.begin(), looks.end(), [&](auto& l) { return l.id.rfind(base + ".", 0) == 0; }), looks.end());
  const float tall = b.size / 1.8f;
  for (auto& a : n.powers) {
    const nh::DefId from = db.powers.find(a.from);
    if (from == nh::kNone) continue;
    nh::PowerDef p = db.powers[from];
    p.id = base + "." + a.from;
    p.needs.clear();
    p.range.base *= a.reach; p.radius.base *= a.reach;
    for (auto& e : p.effects) {
      if (e.op == nh::Op::Damage || e.op == nh::Op::Structure) e.amount.base *= a.blow;
      if (e.op == nh::Op::Knock || e.op == nh::Op::Launch) e.amount.base = std::min(e.amount.base * std::sqrt(a.blow), 60.f);
      if (e.op == nh::Op::MakeField) e.radius.base *= std::sqrt(a.reach);
    }
    DataBlock look;
    look.type = "power"; look.id = look.where = p.id;
    look.values = {{"rule", p.id}, {"windup", number(std::clamp(p.cast * std::sqrt(std::max(tall, .5f)), .1f, .7f))}};
    if (a.act == BeastAct::Roar && p.delivery == nh::Delivery::Nova) look.values.push_back({"force", "0"});
    if (a.from == "beast_tail" || a.from == "beast_stomp") { look.values.push_back({"color", "#c0b090"}); look.values.push_back({"heavy", "false"}); }
    looks.push_back(std::move(look));
    u.powers.push_back(put(db.powers, p));
  }
  nh::Flags able = 0;
  for (auto id : u.traits) able |= db.traits[id].grants;
  const nh::DefId rules = db.addUnit(std::move(u));

  UnitDef d;
  d.id = "beast:" + b.id; d.name = b.name; d.role = "Creature"; d.body = "creature:" + b.id;
  d.rules = db.units[rules].id;
  d.height = b.size;
  d.density = n.mass / (85 * tall * tall * tall);
  d.boss = n.size >= 8;
  d.speed = n.speed; d.turn = std::clamp(13 / std::pow(std::max(n.mass / 80, .2f), .17f), 2.5f, 18.f); d.accel = d.turn * 3.2f;
  d.flies = n.flies; d.hover = n.hover;
  if (n.flies) { d.flySpeed = n.flySpeed; d.cruise = std::clamp(5 + b.size * 1.1f, 5.f, 26.f); d.flyTurn = std::clamp(3.4f / std::pow(std::max(n.mass / 10, .5f), .1f), 1.1f, 4.f); d.flyAccel = d.flySpeed * .9f; }
  d.swimSpeed = n.swimSpeed; d.aquatic = n.waterOnly;
  if (n.waterOnly) { d.length = n.length; d.beam = n.beam; d.draught = .8f; }
  d.dive = n.gills || n.waterOnly ? 10.f : n.flies ? 0.f : std::clamp(b.size * .8f, 1.f, 6.f);
  // Gifts such as leaper and super_speed bring their way of crossing the map. Only those that suit any
  // body: lines, boards and jets want hands or a back to strap things to.
  for (auto& [name, style] : defs.styles) {
    if (n.waterOnly || (style.motion != Motion::Leap && style.motion != Motion::Sprint && style.motion != Motion::Teleport)) continue;
    const nh::DefId t = db.travels.find(style.rule);
    if (t == nh::kNone || !db.travels[t].needs || (db.travels[t].needs & able) != db.travels[t].needs) continue;
    if (std::none_of(d.travel.begin(), d.travel.end(), [&](auto& x) { return x.rule == style.rule; })) d.travel.push_back(style);
  }
  d.sight = n.size >= 8 ? 200.f : 30.f; d.sightAngle = b.head.eyeSide > .7f ? 4.4f : 2.4f;   // eyes at the sides see nearly all round
  defs.units[d.id] = d;
  return d.id;
}

BeastAct actFor(const BeastNature& n, const std::string& rule) {
  for (auto* list : {&n.weapons, &n.powers}) for (auto& a : *list) if (rule.size() > a.from.size() && rule.compare(rule.size() - a.from.size(), a.from.size(), a.from) == 0) return a.act;
  return BeastAct::None;
}

}  // namespace neo
