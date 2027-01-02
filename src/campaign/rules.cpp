// Reads campaign.txt, and saves and loads how a campaign stands.
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include "campaign/campaign.h"
#include "game/defs.h"

namespace neo {
namespace {

std::vector<std::string> cut(const std::string& s, char by) {
  std::vector<std::string> out;
  for (size_t at = 0, c; at <= s.size(); at = c + 1) { c = std::min(s.find(by, at), s.size()); if (std::string w = trim(s.substr(at, c - at)); !w.empty()) out.push_back(w); }
  return out;
}
template <class T> int placeOf(const std::vector<T>& v, const std::string& id) { for (size_t i = 0; i < v.size(); i++) if (v[i].id == id) return int(i); return -1; }
template <class T> const T* in(const std::vector<T>& v, const std::string& id) { const int i = placeOf(v, id); return i < 0 ? nullptr : &v[size_t(i)]; }

const char* const kEffects[] = {"funds", "sparks", "work", "influence", "calm", "strength", "heroes", "thrift", "recover", "scout", "steady", "drill", "welcome", "lockers", "reach", "mend", "sturdy", "repair", "future", "kin", "rule",
                                "unrest", "influence_all", "unrest_all", "heal", "scan", "asleep", "fort", "rout",
                                "lend", "lendhero", "sell", "clues", "strike", "sabotage",
                                "splice", "vat", "collar", "store", "mix", "stable"};   // the laboratory, lab.cpp
const char* const kAbout[] = {"troop:", "regard:", "duel:"};   // with an id after them

}  // namespace

std::vector<Effect> readEffects(const std::string& s, const std::string& where, std::vector<std::string>& errors) {
  std::vector<Effect> out;
  for (auto& one : cut(s, ',')) {
    const size_t sp = one.find_last_of(' ');
    const std::string key = trim(one.substr(0, sp));
    if (sp == std::string::npos || (std::none_of(std::begin(kAbout), std::end(kAbout), [&](const char* k) { return key.rfind(k, 0) == 0; }) && std::none_of(std::begin(kEffects), std::end(kEffects), [&](const char* k) { return key == k; }))) { errors.push_back(where + ": unknown effect '" + one + "'"); continue; }
    out.push_back({key, float(std::atof(one.c_str() + sp + 1))});
  }
  return out;
}

int CampaignRules::district(const std::string& id) const { return placeOf(districts, id); }
int CampaignRules::faction(const std::string& id) const { return placeOf(factions, id); }
const Troop* CampaignRules::troop(const std::string& id) const { return id.find('+') == std::string::npos ? in(troops, id) : outfit(id); }
const Project* CampaignRules::project(const std::string& id) const { return in(projects, id); }
const Operation* CampaignRules::operation(const std::string& id) const { return in(operations, id); }
int CampaignRules::threat(const std::string& id) const { return placeOf(threats, id); }
const Site* CampaignRules::site(const std::string& id) const { return in(sites, id); }
const Deal* CampaignRules::deal(const std::string& id) const { return in(deals, id); }
const Mission* CampaignRules::mission(const std::string& id) const { return in(missions, id); }
const Villain* CampaignRules::villain(const std::string& id) const { return in(villains, id); }

std::string CampaignRules::words(std::string s) const {
  auto swap = [&](const std::string& from, const std::string& to) { if (from != to) for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to); };
  auto caps = [](std::string t) { for (char& c : t) if (c >= 'a' && c <= 'z') c = char(c - 32); return t; };
  swap("districts", places); swap("district", place); swap("the city", area); swap("THE CITY", caps(area));
  swap("{name}", city);
  return s;
}

CampaignRules readCampaign(const std::vector<DataBlock>& shared, const std::vector<DataBlock>& scale, std::vector<std::string>& errors) {
  CampaignRules r;   // only for its words
  for (auto& b : scale) if (b.type == "campaign") { r.place = b.str("place", r.place); r.places = b.str("places", r.place + "s"); r.area = b.str("area", r.area); r.city = b.str("city", r.city); }
  std::vector<DataBlock> data = shared;
  for (auto& b : data) for (auto& kv : b.values) if (kv.first == "name" || kv.first == "title" || kv.first == "text" || kv.first == "trait" || kv.first == "choice" || kv.first == "cost") kv.second = r.words(kv.second);
  for (auto& b : scale) {
    auto old = std::find_if(data.begin(), data.end(), [&](auto& o) { return o.type == b.type && o.id == b.id; });
    if (old == data.end()) { data.push_back(b); continue; }
    for (auto& kv : b.values) { auto same = std::find_if(old->values.begin(), old->values.end(), [&](auto& o) { return o.first == kv.first; }); if (same == old->values.end()) old->values.push_back(kv); else same->second = kv.second; }
  }
  return readRules(std::move(data), errors);
}

std::string Side::us() const { return name.rfind("The ", 0) == 0 ? "the " + name.substr(4) : name; }
void Side::tidy() {
  const Side usual;
  for (auto [s, other] : {std::pair<std::string*, const std::string*>{&name, &usual.name}, {&base, &usual.base}}) {
    s->erase(std::remove_if(s->begin(), s->end(), [](char c) { return !(std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '\'' || c == '-' || c == '.' || c == '&'); }), s->end());
    *s = trim(s->substr(0, kLongest));
    if (std::none_of(s->begin(), s->end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)); })) *s = *other;
  }
}

CampaignRules readRules(std::vector<DataBlock> raw, std::vector<std::string>& errors) {
  CampaignRules r;
  Side side;
  for (auto& b : raw) if (b.type == "side") { side.name = b.str("name"); side.base = b.str("base"); side.color = b.color("color", side.color); }
  side.tidy();
  r.us = side.us(); r.base = side.base;
  std::vector<DataBlock> data = raw;   // kept as it was, for another side to lead it
  std::string start = r.us;
  if (!start.empty() && start[0] >= 'a' && start[0] <= 'z') start[0] = char(start[0] - 32);
  for (auto& b : data) for (auto& kv : b.values) for (auto& [gap, with] : {std::pair<const char*, const std::string*>{"{us}", &r.us}, {"{Us}", &start}, {"{base}", &r.base}}) for (size_t at = 0; (at = kv.second.find(gap, at)) != std::string::npos; at += with->size()) kv.second.replace(at, std::strlen(gap), *with);
  for (auto& b : data) if (b.type == "campaign") { r.place = b.str("place", r.place); r.places = b.str("places", r.place + "s"); r.area = b.str("area", r.area); r.city = b.str("city", r.city); }
  for (auto& b : data) {
    auto known = [&](std::initializer_list<const char*> keys) { for (auto& kv : b.values) if (std::none_of(keys.begin(), keys.end(), [&](const char* k) { return kv.first == k; })) errors.push_back(b.where + ": unknown key '" + kv.first + "'"); };
    const std::string name = b.str("name", b.id), text = b.str("text");
    if (readArmy(b, r, errors) || readPeople(b, r, errors)) continue;
    if (b.type == "campaign") {
      known({"name", "scale", "blurb", "city", "place", "places", "area", "look", "order", "landmarks", "text", "grade", "ahead", "guards", "riches", "heroes", "funds", "sparks", "chains", "finale", "clues", "patience", "takeover"});
      r.id = b.id; r.name = name; r.text = text; r.scale = b.str("scale", r.scale); r.blurb = b.str("blurb"); r.look = b.str("look", r.look); r.order = b.integer("order", 1);
      r.landmarksToWin = std::max(1, b.integer("landmarks", 6));
      r.chains = std::clamp(b.integer("chains", 1), 1, 4); r.finale = b.flag("finale"); r.clues = std::max(1, b.integer("clues", r.clues)); r.patience = std::max(1, b.integer("patience", r.patience)); r.takeover = std::max(2, b.integer("takeover", r.landmarksToWin + 2));
      r.grade = b.integer("grade"); r.ahead = b.integer("ahead"); r.guards = std::clamp(b.integer("guards"), 0, 4); r.riches = b.num("riches", 1); r.mostHeroes = std::clamp(b.integer("heroes", 8), 1, 16); r.funds = b.num("funds"); r.sparks = b.num("sparks");
    } else if (b.type == "threat") {
      known({"name", "unit", "omen", "arrival", "land", "from", "strength", "reward", "grade", "grows", "height", "glow"});
      Threat t;
      t.id = b.id; t.name = name; t.unit = b.str("unit", b.id); t.omen = b.str("omen"); t.arrival = b.str("arrival"); t.land = b.str("land"); t.from = b.integer("from", t.from);
      t.strength = std::max(1.f, b.num("strength", t.strength)); t.reward = b.num("reward", t.reward); t.grade = b.integer("grade"); t.grows = b.integer("grows"); t.height = b.num("height", t.height); t.glow = b.color("glow", t.glow);
      r.threats.push_back(std::move(t));
    } else if (b.type == "faction") {
      known({"name", "motto", "text", "trait", "home", "color", "greed", "daring", "preach", "thrift", "grit", "mend", "street", "hidden", "role", "house", "belief", "deals", "bids", "habitat", "people"});
      Faction f;
      f.people = b.str("people");
      f.id = b.id; f.name = name; f.text = text; f.motto = b.str("motto"); f.trait = b.str("trait"); f.home = b.str("home"); f.color = b.color("color", rgb(0x808080)); f.street = b.flag("street"); f.hidden = b.flag("hidden"); f.habitat = b.str("habitat");
      f.greed = b.num("greed", 1); f.daring = b.num("daring", 1); f.preach = b.num("preach", 1); f.thrift = b.num("thrift", 1); f.grit = b.num("grit", 1); f.mend = b.num("mend");
      f.role = b.str("role"); f.house = b.flag("house"); f.belief = pathFrom(b.str("belief")); f.deals = cut(b.str("deals"), ' '); f.bids = std::clamp(b.integer("bids"), 0, 100);
      r.factions.push_back(std::move(f));
    } else if (b.type == "deal") {
      known({"name", "text", "nights", "regard", "scandal", "effects", "nightly"});
      r.deals.push_back({b.id, name, text, std::max(0, b.integer("nights")), b.integer("regard", -30), std::clamp(b.integer("scandal"), 0, 100), readEffects(b.str("effects"), b.where, errors), readEffects(b.str("nightly"), b.where, errors)});
    } else if (b.type == "mission") {
      known({"title", "text", "foes", "strength", "nights", "from", "win", "lose", "good", "bad", "prey"});
      r.missions.push_back({b.id, b.str("title"), text, b.str("foes", "none"), b.str("good"), b.str("bad"), std::max(1.f, b.num("strength", 20)), std::max(1, b.integer("nights", 2)), b.integer("from", 1), readEffects(b.str("win"), b.where, errors), readEffects(b.str("lose"), b.where, errors), b.str("prey")});
    } else if (b.type == "preset") {
      known({"name", "text", "goal", "chains", "finale", "teams", "hirelings", "nations", "takeover", "friction", "rivals", "countdown", "collapse", "enough"});
      Preset q;
      q.id = b.id; q.name = name; q.text = text;
      const std::string goal = b.str("goal", "ladders");
      if (goal == "unity") q.goal = Preset::Unity; else if (goal == "none") q.goal = Preset::None; else if (goal == "escape") q.goal = Preset::Escape; else if (goal != "ladders") errors.push_back(b.where + ": unknown goal '" + goal + "'");
      q.chains = std::clamp(b.integer("chains", -1), -1, 4); q.finale = b.find("finale") ? b.flag("finale") : -1; q.teams = b.integer("teams", -1); q.hirelings = b.integer("hirelings", -1); q.nations = b.integer("nations", -1);
      q.takeover = b.flag("takeover", true); q.friction = std::max(.1f, b.num("friction", 1)); q.rivals = std::max(1, b.integer("rivals", 1));
      q.countdown = b.integer("countdown"); q.firstCollapse = b.integer("collapse", 8); q.enough = std::clamp(b.integer("enough", 30), 1, 100);
      if (q.goal == Preset::Escape && q.countdown <= q.firstCollapse) errors.push_back(b.where + ": an escape needs a countdown that ends after the first collapse");
      r.presets.push_back(q);
    } else if (b.type == "ark") {
      known({"name", "text", "funds", "sparks", "nights", "landmarks"});
      r.ark.push_back({b.id, name, text, b.num("funds", 30), b.num("sparks", 10), std::max(1, b.integer("nights", 3)), std::max(0, b.integer("landmarks", 1))});
    } else if (b.type == "troop") {
      known({"name", "text", "faction", "units", "cost", "strength", "from", "needs", "champion", "villain", "rides", "queen"});
      r.troops.push_back({b.id, name, text, b.str("faction"), cut(b.str("units"), ' '), b.num("cost", 10), b.num("strength", 5), b.integer("from"), b.str("needs"), b.flag("champion"), b.str("villain"), b.flag("rides")});
      if ((r.troops.back().queen = b.flag("queen"), r.troops.back().champion |= r.troops.back().queen, r.troops.back().units.empty())) errors.push_back(b.where + ": a squad needs units");
    } else if (b.type == "villain") {
      Villain v;
      v.id = b.id; v.name = name; v.unit = b.str("unit"); v.title = b.str("title");
      for (auto& kv : b.values) v.says[kv.first] = kv.second;
      r.villains.push_back(std::move(v));
    } else if (b.type == "chain") {
      known({"gangs", "army", "lieutenant", "mastermind", "plot", "aim", "every", "recruits", "effects", "step"});
      Chain k;
      k.id = b.id; k.gangs = b.list("gangs"); k.army = b.str("army"); k.lieutenant = b.str("lieutenant"); k.mastermind = b.str("mastermind"); k.plot = b.str("plot"); k.aim = b.str("aim");
      k.every = std::max(1, b.integer("every", 4)); k.recruits = std::clamp(b.integer("recruits"), 0, 4); k.effects = readEffects(b.str("effects"), b.where, errors);
      for (auto& kv : b.values) if (kv.first == "step") k.steps.push_back(kv.second);
      r.chainsIn.push_back(std::move(k));
    } else if (b.type == "cast") r.cast = b.list("in");
    else if (b.type == "side") continue;
    else if (b.type == "unit") continue;   // for the game, see enlist()
    else if (b.type == "district") {
      known({"name", "text", "map", "x", "y", "income", "sparks", "near", "landmark", "landmarkText", "guards", "shape", "size", "snow", "habitat", "coast"});
      District d;
      d.id = b.id; d.name = name; d.text = text; d.map = b.str("map", "city"); d.x = b.num("x"); d.y = b.num("y"); d.income = b.num("income", 8); d.sparks = b.num("sparks");
      d.near = b.list("near"); d.landmark = b.str("landmark"); d.landmarkText = b.str("landmarkText"); d.guards = b.str("guards"); d.shape = b.str("shape"); d.size = std::max(1.f, b.num("size", d.size)); d.snow = b.flag("snow"); d.habitat = b.str("habitat"); d.coast = b.flag("coast");
      r.districts.push_back(std::move(d));
    } else if (b.type == "site") { known({"name", "text", "effects"}); r.sites.push_back({b.id, name, text, readEffects(b.str("effects"), b.where, errors)}); }
    else if (b.type == "project") { known({"name", "text", "school", "level", "cost", "effects", "wing", "path", "needs"}); r.projects.push_back({b.id, name, text, b.str("school"), b.integer("level", 1), b.num("cost", 10), readEffects(b.str("effects"), b.where, errors), b.str("wing"), pathFrom(b.str("path")), b.integer("needs")}); }
    else if (b.type == "operation") { known({"name", "text", "needs", "at", "cost", "effects"}); r.operations.push_back({b.id, name, text, b.str("needs"), b.str("at"), b.num("cost", 5), readEffects(b.str("effects"), b.where, errors)}); }
    else if (b.type == "happening") {
      known({"title", "text", "from", "choice", "stand", "team"});
      Happening h{b.id, b.str("title"), text, std::max(1, b.integer("from", 1)), {}, pathFrom(b.str("stand"))};
      for (auto& [k, v] : b.values) if (k == "choice") {
        const auto p = cut(v, '|');
        if (p.size() == 3) h.choices.push_back({p[0], p[1], readEffects(p[2], b.where, errors)}); else errors.push_back(b.where + ": choice needs button | what comes of it | effects");
      }
      if (h.choices.empty()) errors.push_back(b.where + ": a happening needs a choice");
      h.team = b.str("team");
      r.happenings.push_back(std::move(h));
    } else if (!readInstitution(b, r, errors) && !readLab(b, r, errors)) errors.push_back(b.where + ": unknown block type '" + b.type + "'");
  }
  // Names that lead nowhere.
  checkLab(r, errors);
  checkArmy(r, errors);
  auto bad = [&](const std::string& who, const std::string& what, const std::string& id) { errors.push_back("campaign, " + who + ": there is no " + what + " '" + id + "'"); };
  for (auto& f : r.factions) if (!f.hidden && r.district(f.home) < 0) bad(f.id, "district", f.home);
  for (auto& f : r.factions) if (!f.people.empty() && !r.people(f.people)) bad(f.id, "people", f.people);
  for (auto& f : r.factions) for (auto& d : f.deals) if (!r.deal(d)) bad(f.id, "deal", d);
  for (auto& h : r.happenings) if (!h.team.empty() && r.faction(h.team) < 1) bad(h.id, "faction", h.team);
  for (auto& f : r.cast) if (r.faction(f) < 1) bad("cast", "faction", f);
  for (auto& k : r.chainsIn) {
    if (r.faction(k.army) < 1) bad("chain " + k.id, "faction", k.army);
    for (auto& g : k.gangs) if (r.faction(g) < 1) bad("chain " + k.id, "faction", g);
    for (auto* t : {&k.lieutenant, &k.mastermind}) if (!r.troop(*t) || !r.villain(r.troop(*t)->villain)) bad("chain " + k.id, "villain", *t);
  }
  for (auto& t : r.threats) if (!t.land.empty() && r.district(t.land) < 0) bad(t.id, "district", t.land);
  for (auto& t : r.troops) { if (!t.faction.empty() && r.faction(t.faction) < 0) bad(t.id, "faction", t.faction); if (!t.needs.empty() && t.needs != "captives" && t.needs != "lab" && !r.project(t.needs)) bad(t.id, "project", t.needs); }
  for (auto& o : r.operations) if (!o.needs.empty() && !r.project(o.needs)) bad(o.id, "project", o.needs);
  for (auto& p : r.projects) if (!p.wing.empty() && !r.wing(p.wing)) bad(p.id, "wing", p.wing);
  for (auto& w : r.works) if (!w.study.empty() && !r.project(w.study)) bad(w.id, "project", w.study);
  auto troops = [&](const std::string& who, const std::vector<Effect>& e) { for (auto& [k, v] : e) if (k.rfind("troop:", 0) == 0 && !r.troop(k.substr(6))) bad(who, "troop", k.substr(6)); };
  for (auto& o : r.operations) troops(o.id, o.effects);
  for (auto& h : r.happenings) for (auto& c : h.choices) troops(h.id, c.effects);
  r.links.resize(r.districts.size());
  for (size_t i = 0; i < r.districts.size(); i++) {
    for (auto& g : cut(r.districts[i].guards, ',')) if (!r.troop(g)) bad(r.districts[i].id, "troop", g);
    for (auto& n : r.districts[i].near) {
      const int k = r.district(n);
      if (k < 0) { bad(r.districts[i].id, "district", n); continue; }
      for (auto [a, c] : {std::pair<int, int>{int(i), k}, {k, int(i)}}) if (auto& l = r.links[size_t(a)]; std::find(l.begin(), l.end(), c) == l.end()) l.push_back(c);
    }
  }
  for (auto& l : r.links) std::sort(l.begin(), l.end());
  if (!r.factions.empty()) r.factions[0].color = side.color;
  r.data = std::move(raw);
  return r;
}

CampaignRules withMade(const CampaignRules& scale, const std::vector<DataBlock>& made, std::vector<std::string>& errors) {
  std::vector<DataBlock> all = scale.data;
  all.insert(all.end(), made.begin(), made.end());
  CampaignRules r = readRules(all, errors);
  r.data = scale.data; r.book = scale.book; r.made = made;
  return withPreset(std::move(r), scale.preset.id);
}
CampaignRules withPreset(CampaignRules r, const std::string& id) {
  if (r.presets.empty()) return r;
  const auto p = std::find_if(r.presets.begin(), r.presets.end(), [&](auto& x) { return x.id == id; });
  r.preset = p == r.presets.end() ? r.presets[0] : *p;
  if (r.preset.chains >= 0) r.chains = r.preset.chains;
  if (r.preset.finale >= 0) r.finale = r.preset.finale > 0;
  return r;
}

CampaignRules castRules(const CampaignRules& plain, uint32_t seed, int rivals, std::vector<std::string>& errors, const std::string& preset, const Side& side) {
  const CampaignRules scale = withPreset(plain, preset.empty() ? plain.preset.id : preset);
  Casting c;
  c.seed = seed; c.rivals = std::max({rivals, scale.chains, scale.preset.rivals}); c.teams = scale.preset.teams; c.hirelings = scale.preset.hirelings; c.chains = scale.chains; c.finale = scale.finale; c.nations = scale.preset.nations;
  for (auto& d : scale.districts) c.lands[d.id] = d.map;
  Side us = side;
  us.tidy();
  c.words = {{"city", scale.city}, {"us", us.us()}, {"base", us.base}, {"place", scale.place}, {"area", scale.area}};
  // Gangs start where no outfit has its home and not on the player's doorstep. Each ladder has its own end
  // of the map: the districts are dealt out from west to east.
  const int mine = scale.district(scale.factions.empty() ? "" : scale.factions[0].home);
  std::vector<int> free;
  for (size_t i = 0; i < scale.districts.size(); i++) {
    bool taken = int(i) == mine || (mine >= 0 && std::find(scale.links[i].begin(), scale.links[i].end(), mine) != scale.links[i].end());
    for (auto& f : scale.factions) taken = taken || f.home == scale.districts[i].id;
    if (!taken) free.push_back(int(i));
  }
  std::stable_sort(free.begin(), free.end(), [&](int a, int b) { return scale.districts[size_t(a)].x < scale.districts[size_t(b)].x; });
  const size_t ends = size_t(std::max(1, scale.chains));
  c.homes.resize(ends);
  for (size_t k = 0; k < free.size(); k++) c.homes[k * ends / free.size()].push_back(scale.districts[size_t(free[k])].id);
  for (size_t i = 1; i < scale.factions.size(); i++) if (!scale.factions[i].hidden && !scale.factions[i].street) c.outfits.push_back(scale.factions[i].id);
  auto made = castCampaign(scale.book, c);
  char color[12];
  std::snprintf(color, sizeof color, "#%02x%02x%02x", us.color.r, us.color.g, us.color.b);
  made.insert(made.begin(), {"side", "player", "the player's side", {{"name", us.name}, {"base", us.base}, {"color", color}}});
  return withMade(scale, made, errors);
}

bool enlist(Defs& defs, const CampaignRules& rules, std::vector<std::string>& errors) {
  const size_t before = errors.size();
  for (auto& b : rules.made) if (b.type == "unit" && !defs.find(b.id)) addUnit(defs, b, errors);
  return errors.size() == before;
}

std::vector<CampaignRules> readCampaigns(const std::string& folder, std::vector<std::string>& errors) {
  auto shared = loadData(folder + "/campaign.txt", errors), book = loadData(folder + "/saga.txt", errors);
  for (const char* more : {"/needs.txt", "/institution.txt", "/army.txt", "/deals.txt", "/presets.txt", "/peoples.txt", "/lab.txt"}) for (auto& b : loadData(folder + more, errors)) (b.type == "words" || b.type == "nation" || b.type == "army" ? book : shared).push_back(std::move(b));
  for (auto& b : loadData(folder + "/saga_factions.txt", errors)) book.push_back(std::move(b));
  std::vector<std::string> files;
  std::error_code e;
  for (auto& f : std::filesystem::directory_iterator(folder, e)) if (const std::string n = f.path().filename().string(); n.rfind("campaign_", 0) == 0 && f.path().extension() == ".txt") files.push_back(f.path().string());
  std::sort(files.begin(), files.end());
  std::vector<CampaignRules> out;
  for (auto& f : files) { out.push_back(withPreset(readCampaign(shared, loadData(f, errors), errors), "")); out.back().book = book; }
  std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.order < b.order; });
  if (out.empty()) errors.push_back("there is no campaign_*.txt in " + folder);
  return out;
}

// ------------------------------------------------------------------ files
namespace {
std::string join(const std::vector<std::string>& v) { std::string s; for (auto& x : v) s += (s.empty() ? "" : ", ") + x; return s; }
std::string join(const std::vector<int>& v) { std::string s; for (int x : v) s += (s.empty() ? "" : ", ") + std::to_string(x); return s; }
std::vector<int> numbers(const std::vector<std::string>& v) { std::vector<int> out; for (auto& x : v) out.push_back(std::atoi(x.c_str())); return out; }
std::string real(float v) { char b[32]; std::snprintf(b, sizeof b, "%.9g", double(v)); return b; }
}  // namespace

std::string saveCampaign(const CampaignState& s, const CampaignRules& r) {
  std::string o = "[night " + std::to_string(s.night) + "]\ncampaign = " + r.id + "\n";
  auto put = [&](const char* k, const std::string& v) { if (!v.empty()) o += std::string(k) + " = " + v + "\n"; };
  auto n = [&](const char* k, int v) { o += std::string(k) + " = " + std::to_string(v) + "\n"; };
  auto f = [&](const char* k, float v) { o += std::string(k) + " = " + real(v) + "\n"; };
  n("seed_high", int(s.seed >> 16)); n("seed_low", int(s.seed & 0xffff));   // numbers are read back as floats, exact to 24 bits
  n("rivals", s.rivals); n("daring", s.daring); n("grip", s.grip); n("flashed", s.flashed); n("phase", int(s.phase));
  n("dice_high", int(s.dice >> 48)); n("dice_mid", int((s.dice >> 24) & 0xffffff)); n("dice_low", int(s.dice & 0xffffff));
  put("done", join(s.done)); put("project", s.project); f("work", s.work); put("happening", s.happening); put("told", join(s.told)); put("spent", join(s.spent));
  put("samples", join(s.samples));
  if (s.vat.left > 0) { put("vat", join(s.vat.samples)); n("vat_left", s.vat.left); n("vat_creature", s.vat.creature); n("vat_forced", s.vat.forced); }
  n("scan", s.scan); n("won", s.won); n("lost", s.lost); put("ending", s.ending); n("read", s.read); put("beats", join(s.beats)); put("preset", r.preset.id); put("way", s.way);
  if (r.preset.goal == Preset::Escape) { n("ark", s.ark); n("ark_left", s.arkLeft); f("aboard", s.aboard); f("perished", s.perished); }
  for (auto& b : r.made) o += saveBlock(b, "made_");
  for (size_t i = 0; i < s.chains.size(); i++) {
    const ChainState& x = s.chains[i];
    o += "\n[ladder " + r.chainsIn[i].id + "]\n";
    n("stage", int(x.stage)); f("clues", x.clues); n("since", x.since); n("lair", x.lair); n("turned", x.turned); n("grudge", x.grudge);
  }
  for (auto& x : s.issues) { o += "\n[issue " + std::to_string(x.number) + "]\n"; n("night", x.night); put("title", x.what.title); put("face", x.what.face); for (auto& t : x.what.text) put("text", t); }
  for (size_t i = 0; i < s.threats.size(); i++) {
    const ThreatState& x = s.threats[i];
    o += "\n[threat " + r.threats[i].id + "]\n";
    n("stage", int(x.stage)); n("at", x.at); n("night", x.night); f("health", x.health);
  }
  for (size_t i = 0; i < s.factions.size(); i++) {
    const FactionState& x = s.factions[i];
    o += "\n[side " + r.factions[i].id + "]\n";
    n("in", x.in); f("funds", x.funds); f("sparks", x.sparks); n("truce", x.truce); n("grudge", x.grudge); n("asleep", x.asleep); put("champions", join(x.champions)); n("chain", x.chain); n("known", x.known); f("regard", x.regard); n("until", x.until); if (x.mourning) n("mourning", x.mourning);
    const House& h = x.house;
    put("wings", join(h.wings)); put("wing", h.wing); put("stand", h.stand); put("path", h.path); put("belief", h.belief);
    if (h.sway[0] || h.sway[1] || h.sway[2]) { n("sway_future", h.sway[0]); n("sway_kin", h.sway[1]); n("sway_rule", h.sway[2]); }
  }
  for (size_t i = 0; i < s.districts.size(); i++) {
    const DistrictState& x = s.districts[i];
    o += "\n[place " + r.districts[i].id + "]\n";
    n("owner", x.owner); put("squads", join(x.squads)); n("believer", x.believer); n("influence", x.influence); n("unrest", x.unrest); n("fort", x.fort);
    put("site", x.site); n("found", x.found); n("seen", x.seen); put("remembered", join(x.remembered)); n("remembered_owner", x.rememberedOwner); n("crews", x.crews); n("job", int(x.job));
    if (x.damage) n("damage", x.damage);
    if (x.raised) n("raised", x.raised);
    put("scars", writeScars(x.scars)); put("plan", x.plan);
    std::string lots;
    for (auto& w : x.lots) lots += (lots.empty() ? "" : ", ") + (w.empty() ? std::string("-") : w);
    put("lots", lots);
    lots.clear();
    for (int g : x.ground) lots += (lots.empty() ? "" : ", ") + std::to_string(g);
    if (!lots.empty()) put("ground", lots);
    n("people", x.people); if (x.lot) n("lot", x.lot); if (x.waited) n("waited", x.waited);
    if (x.mark) { n("mark", x.mark); n("marker", x.marker); }
    if (x.gone) n("gone", 1);
    if (x.cracking) n("cracking", 1);
    if (x.souls > 0) f("souls", x.souls);
  }
  for (auto& h : s.heroes) {
    o += "\n[hero " + h.unit + "]\n";
    n("at", h.at); n("task", int(h.task)); n("to", h.to); n("bring", h.bring); n("away", h.away); n("level", h.level); n("quick", h.quick); put("name", h.name);
  }
  for (auto& m : s.marches) { o += "\n[march next]\n"; n("from", m.from); n("to", m.to); put("squads", join(m.squads)); }
  for (auto& x : s.deals) { o += "\n[treaty " + x.id + "]\n"; n("faction", x.faction); n("until", x.until); n("kept", x.kept); }
  for (auto& x : s.missions) { o += "\n[job " + x.id + "]\n"; n("at", x.at); n("until", x.until); put("squads", join(x.squads)); }
  for (auto& a : s.pending) { o += "\n[attack next]\n"; n("faction", a.faction); n("from", a.from); n("to", a.to); put("squads", join(a.squads)); put("heroes", join(a.heroes)); n("threat", a.threat); put("mission", a.mission); }
  if (s.phase == Phase::Battle) {
    const Battle& b = s.battle;
    o += "\n[battle now]\n";
    n("at", b.at); n("attacker", b.attacker); n("defender", b.defender); n("from", b.from); n("threat", b.threat); put("ours", join(b.ours)); put("theirs", join(b.theirs)); put("heroes", join(b.heroes)); n("fort", b.fort); n("grade", b.grade); n("friends", b.friends); put("mission", b.mission);
  }
  for (auto& x : s.subjects) { o += "\n[subject next]\n"; put("samples", join(x.samples)); n("seed", x.seed); n("quirk", x.quirk); }
  for (auto& x : s.news) { o += "\n[news item]\n"; n("tone", x.tone); n("at", x.at); put("text", x.text); }
  return o;
}

bool loadCampaign(const CampaignRules& scale, const std::vector<DataBlock>& data, Campaign& out) {
  std::vector<DataBlock> made;
  for (auto& b : data) if (b.type.rfind("made_", 0) == 0) { made.push_back(b); made.back().type = b.type.substr(5); }
  // Only what the writer makes: a save must not bring districts or projects of its own.
  for (auto& b : made) { static const char* const kinds[] = {"side", "unit", "faction", "troop", "villain", "chain", "threat", "happening", "cast"}; if (std::none_of(std::begin(kinds), std::end(kinds), [&](const char* k) { return b.type == k; })) return false; }
  std::vector<std::string> errors;
  std::string preset;
  for (auto& b : data) if (b.type == "night") preset = b.str("preset");
  const CampaignRules r = withMade(withPreset(scale, preset), made, errors);
  if (!errors.empty() || int(r.chainsIn.size()) != r.chains || r.threats.size() != size_t(r.finale) || (!preset.empty() && r.preset.id != preset)) return false;
  {
    Defs tried;   // the people in it have to be whole as well; who they are copied from is checked when they are enlisted
    for (auto& b : made) if (b.type == "unit" && !b.find("like")) addUnit(tried, b, errors);
    if (!errors.empty()) return false;
  }
  CampaignState s;
  s.chains.resize(r.chainsIn.size());
  s.districts.resize(r.districts.size());
  s.factions.resize(r.factions.size());
  s.threats.resize(r.threats.size());
  size_t places = 0, sides = 0;
  bool head = false, ok = true;
  const int nd = int(r.districts.size()), nf = int(r.factions.size());
  auto within = [&](int v, int lo, int hi) { if (v < lo || v > hi) ok = false; return std::clamp(v, lo, std::max(lo, hi)); };
  auto squads = [&](const DataBlock& b, const char* key) { auto v = b.list(key); for (auto& t : v) ok = ok && r.troop(t); return v; };
  for (auto& b : data) {
    if (b.type == "night") {
      head = true;
      ok = ok && b.str("campaign", r.id) == r.id;
      s.night = within(std::atoi(b.id.c_str()), 1, 9999); s.seed = uint32_t(b.integer("seed_high") & 0xffff) << 16 | uint32_t(b.integer("seed_low", 1) & 0xffff); s.rivals = within(b.integer("rivals", 4), 1, 9); s.grip = within(b.integer("grip"), 0, 99); s.flashed = b.integer("flashed"); s.daring = within(b.integer("daring", 1), 0, 2); s.phase = Phase(within(b.integer("phase"), 0, 3));
      s.dice = uint64_t(b.integer("dice_high")) << 48 | uint64_t(b.integer("dice_mid") & 0xffffff) << 24 | uint64_t(b.integer("dice_low") & 0xffffff);
      s.done = b.list("done"); s.project = b.str("project"); s.work = b.num("work"); s.happening = b.str("happening"); s.told = b.list("told"); s.spent = b.list("spent");
      for (auto& p : s.done) ok = ok && r.project(p);
      s.samples = b.list("samples"); s.vat = {b.list("vat"), within(b.integer("vat_left"), 0, 99), b.flag("vat_creature"), b.flag("vat_forced")};
      for (auto* v : {&s.samples, &s.vat.samples}) for (auto& x : *v) ok = ok && r.sample(x);
      if (!s.project.empty()) ok = ok && r.project(s.project);
      if (!s.happening.empty()) ok = ok && std::any_of(r.happenings.begin(), r.happenings.end(), [&](const Happening& h) { return h.id == s.happening; });
      s.scan = b.integer("scan"); s.won = b.integer("won"); s.lost = b.integer("lost"); s.ending = b.str("ending"); s.read = std::max(0, b.integer("read")); s.beats = b.list("beats"); s.way = b.str("way"); ok = ok && (s.way.empty() || r.way(s.way));
      s.ark = within(b.integer("ark"), 0, int(r.ark.size())); s.arkLeft = within(b.integer("ark_left", -1), -1, 99); s.aboard = std::clamp(b.num("aboard"), 0.f, 1e6f); s.perished = std::clamp(b.num("perished"), 0.f, 1e6f);
    } else if (b.type == "ladder") {
      size_t i = 0;
      while (i < r.chainsIn.size() && r.chainsIn[i].id != b.id) i++;
      if (i == r.chainsIn.size()) { ok = false; continue; }
      s.chains[i] = {ChainState::Stage(within(b.integer("stage"), 0, 4)), std::clamp(b.num("clues"), 0.f, 999.f), b.integer("since"), within(b.integer("lair", -1), -1, nd - 1), b.flag("turned"), within(b.integer("grudge"), 0, 99)};
    } else if (b.type == "issue") {
      ComicIssue x;
      x.number = std::max(1, std::atoi(b.id.c_str())); x.night = b.integer("night", 1); x.what.title = b.str("title"); x.what.face = b.str("face");
      for (auto& kv : b.values) if (kv.first == "text") x.what.text.push_back(kv.second);
      s.issues.push_back(std::move(x));
    } else if (b.type == "threat") {
      const int i = r.threat(b.id);
      if (i < 0) { ok = false; continue; }
      s.threats[size_t(i)] = {ThreatState::Stage(within(b.integer("stage"), 0, 3)), within(b.integer("at", -1), -1, nd - 1), b.integer("night"), std::clamp(b.num("health", 1), .05f, 1.f)};
    } else if (b.type == "side") {
      const int i = r.faction(b.id);
      if (i < 0) { ok = false; continue; }
      sides++;
      House h;
      h.wings = b.list("wings"); h.wing = b.str("wing"); h.stand = b.str("stand"); h.path = b.str("path"); h.belief = b.str("belief");
      ok = ok && (h.stand.empty() || std::any_of(r.stands.begin(), r.stands.end(), [&](const Stand& x) { return x.id == h.stand; }));
      for (auto& w : h.wings) ok = ok && r.wing(w);
      ok = ok && (h.wing.empty() || r.wing(h.wing)) && (h.path.empty() || pathFrom(h.path) != Path::None);
      h.sway[0] = within(b.integer("sway_future"), 0, 99); h.sway[1] = within(b.integer("sway_kin"), 0, 99); h.sway[2] = within(b.integer("sway_rule"), 0, 99);
      s.factions[size_t(i)] = {h, b.flag("in"), b.num("funds"), b.num("sparks"), b.integer("truce"), b.integer("grudge"), b.integer("asleep"), b.integer("mourning"), b.list("champions"), within(b.integer("chain", -1), -1, int(r.chainsIn.size()) - 1), b.flag("known"), std::clamp(b.num("regard"), -100.f, 100.f), std::max(0, b.integer("until"))};
    } else if (b.type == "place") {
      const int i = r.district(b.id);
      if (i < 0) { ok = false; continue; }
      places++;
      DistrictState& d = s.districts[size_t(i)];
      d.owner = within(b.integer("owner", -1), -1, nf - 1); d.squads = squads(b, "squads"); d.believer = within(b.integer("believer", -1), -1, nf - 1); d.influence = within(b.integer("influence"), 0, kMostInfluence);
      d.unrest = within(b.integer("unrest"), 0, 100); d.fort = within(b.integer("fort"), 0, kMostFort); d.site = b.str("site"); d.found = b.flag("found"); d.seen = b.integer("seen");
      if (!d.site.empty()) ok = ok && r.site(d.site);
      d.remembered = squads(b, "remembered"); d.rememberedOwner = within(b.integer("remembered_owner", -1), -1, nf - 1); d.crews = within(b.integer("crews"), 0, kMostCrews); d.job = Job(within(b.integer("job"), 0, 2));
      d.damage = within(b.integer("damage"), 0, 100); d.raised = within(b.integer("raised"), 0, 100); d.scars = readScars(b.list("scars")); d.plan = b.str("plan"); d.lots = b.list("lots");
      if (d.lots.empty()) d.lots.push_back("");   // from before there were any
      for (auto& w : d.lots) { if (w == "-") w.clear(); ok = ok && (w.empty() || r.work(w)); }
      for (auto& g : b.list("ground")) d.ground.push_back(std::atoi(g.c_str()));
      ok = ok && int(d.lots.size()) <= kMostLots;
      d.lot = within(b.integer("lot"), 0, int(d.lots.size()) - 1); d.people = within(b.integer("people", 50), 0, 100); d.waited = within(b.integer("waited"), 0, 9999);
        d.mark = within(b.integer("mark"), 0, kDeepest); d.marker = d.mark ? within(b.integer("marker"), 1, nf - 1) : kNobody;
      d.gone = b.flag("gone"); d.cracking = b.flag("cracking"); d.souls = std::clamp(b.num("souls"), 0.f, 9999.f);
      ok = ok && (d.plan.empty() || r.work(d.plan));
    } else if (b.type == "subject") {
      s.subjects.push_back({b.list("samples"), b.integer("seed") & 0xffffff, b.flag("quirk")});
      for (auto& x : s.subjects.back().samples) ok = ok && r.sample(x);
    } else if (b.type == "treaty") { s.deals.push_back({b.id, within(b.integer("faction", 1), 1, nf - 1), b.integer("until"), within(b.integer("kept"), 0, 999)}); ok = ok && r.deal(b.id); }
    else if (b.type == "job") { s.missions.push_back({b.id, within(b.integer("at"), 0, nd - 1), b.integer("until"), squads(b, "squads")}); ok = ok && r.mission(b.id); }
    else if (b.type == "hero") {
      HeroState h;
      h.unit = b.id; h.at = within(b.integer("at"), 0, nd - 1); h.task = Task(within(b.integer("task"), 0, int(Task::Mission))); h.to = within(b.integer("to", -1), -1, nd - 1); h.bring = b.flag("bring");
      h.away = within(b.integer("away"), 0, 99); h.level = within(b.integer("level", 1), 1, 99); h.quick = b.flag("quick"); h.name = b.str("name");
      s.heroes.push_back(h);
    } else if (b.type == "march") s.marches.push_back({within(b.integer("from", -1), 0, nd - 1), within(b.integer("to", -1), 0, nd - 1), squads(b, "squads")});
    else if (b.type == "attack") s.pending.push_back({within(b.integer("faction"), kThreat, nf - 1), within(b.integer("from", -1), -1, nd - 1), within(b.integer("to"), 0, nd - 1), squads(b, "squads"), numbers(b.list("heroes")), within(b.integer("threat", b.integer("faction") == kThreat ? 0 : -1), -1, int(r.threats.size()) - 1), b.str("mission")});
    else if (b.type == "battle") {
      Battle& x = s.battle;
      x.at = within(b.integer("at"), 0, nd - 1); x.attacker = within(b.integer("attacker"), kThreat, nf - 1); x.defender = within(b.integer("defender", -1), -1, nf - 1); x.from = within(b.integer("from", -1), -1, nd - 1); x.threat = within(b.integer("threat", b.flag("kaiju") ? 0 : -1), -1, int(r.threats.size()) - 1);
      x.ours = squads(b, "ours"); x.theirs = squads(b, "theirs"); x.heroes = numbers(b.list("heroes")); x.fort = within(b.integer("fort"), 0, kMostFort); x.grade = within(b.integer("grade"), 0, 20); x.friends = within(b.integer("friends"), 0, int(x.ours.size())); x.mission = b.str("mission"); ok = ok && (x.mission.empty() || r.mission(x.mission));
    } else if (b.type == "news") s.news.push_back({b.str("text"), b.integer("tone"), b.integer("at", -1)});
  }
  auto real = [&](const std::vector<int>& v) { for (int h : v) ok = ok && h >= 0 && h < int(s.heroes.size()); };
  real(s.battle.heroes);
  for (auto& a : s.pending) { real(a.heroes); ok = ok && (a.mission.empty() || r.mission(a.mission)); }
  for (auto& a : s.pending) ok = ok && (a.faction == kThreat) == (a.threat >= 0);
  for (auto& t : s.threats) ok = ok && (t.stage != ThreatState::Awake || t.at >= 0);
  if (s.phase == Phase::Battle) ok = ok && (s.battle.attacker != kThreat || s.battle.threat >= 0);
  if (!ok || !head || places != r.districts.size() || sides != r.factions.size() || (s.phase == Phase::Battle && s.battle.at < 0)) return false;
  s.read = std::min(s.read, int(s.issues.size()));
  out.rules = r;
  out.s = std::move(s);
  out.sever();
  return true;
}

}  // namespace neo
