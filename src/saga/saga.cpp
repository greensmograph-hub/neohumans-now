#include "saga/saga.h"
#include <algorithm>

namespace neo {
namespace {

std::vector<std::string> cut(const std::string& s, char by) {
  std::vector<std::string> out;
  for (size_t at = 0, c; at <= s.size(); at = c + 1) { c = std::min(s.find(by, at), s.size()); if (std::string w = trim(s.substr(at, c - at)); !w.empty()) out.push_back(w); }
  return out;
}
bool lower(char c) { return c >= 'a' && c <= 'z'; }
bool upper(char c) { return c >= 'A' && c <= 'Z'; }
std::string small(std::string s) { for (char& c : s) if (upper(c)) c = char(c + 32); return s; }
std::string large(std::string s) { for (char& c : s) if (lower(c)) c = char(c - 32); return s; }
std::string capital(std::string s) { if (!s.empty() && lower(s[0])) s[0] = char(s[0] - 32); return s; }

struct Maker {
  Writer& w;
  std::string tag;                       // in every unit's id, so that two stories never share one
  std::vector<DataBlock> out;

  DataBlock& add(const std::string& type, const std::string& id) { out.push_back({type, id, "saga " + type + " " + id, {}}); return out.back(); }
  static void set(DataBlock& b, const std::string& k, const std::string& v) { for (auto& kv : b.values) if (kv.first == k) { kv.second = v; return; } b.values.push_back({k, v}); }

  // Three colors, as {c1}, {c2} and {c3}.
  void colors(const std::string& three, Words& words) { const auto c = cut(three, ' '); for (size_t i = 0; i < 3; i++) words["c" + std::to_string(i + 1)] = i < c.size() ? c[i] : "#808080"; }

  // Somebody with a name: the unit, from the recipe's own keys.
  std::string person(const DataBlock& from, const std::string& id, const Words& words, const std::string& name) {
    DataBlock u{"unit", tag + id, "saga unit " + id, {}};
    static const char* const skins[] = {"#6e4028", "#8a5a3c", "#b97a56", "#c89070", "#e0b898", "#4a2c1c"};
    static const char* const hairs[] = {"#1c1410", "#30241c", "#5a3a20", "#8a8a88", "#c8a060", "#7a2a18"};
    auto put = [&](const std::string& k, const std::string& v) { set(u, k, v); };
    put("name", name); put("role", w.fill(w.one(from, "title"), words)); put("boss", "true"); put("sight", "60"); put("speed", "7");
    put("skin", skins[w.rng.range(0, 5)]); put("hair", hairs[w.rng.range(0, 5)]); put("hair_style", "short");
    for (const char* k : {"torso", "legs"}) put(k, words.at("c1"));
    for (const char* k : {"gloves", "boots", "mask", "second"}) put(k, words.at("c2"));
    for (const char* k : {"accent", "emblem_color", "shoulders_color"}) put(k, words.at("c3"));
    put("mask_style", "none");
    put("rules", from.str("rules"));
    for (auto& [k, v] : from.values) {
      const std::string made = w.fill(w.choice(v), words);
      if (k == "body" || k == "height" || k == "speed" || k == "weapon") put(k, made);
      else if (k == "mask") put("mask_style", made);
      else if (k.rfind("look.", 0) == 0) put(k.substr(5), made);
    }
    // Four powers at most: the first is theirs, and the others differ from story to story.
    auto p = from.list("powers");
    while (p.size() > 4) p.erase(p.begin() + w.rng.range(1, int(p.size()) - 1));
    std::string all;
    for (auto& x : p) all += (all.empty() ? "" : ", ") + x;
    put("powers", all);
    out.push_back(u);
    return u.id;
  }
  // Somebody without one: another unit in new colors.
  std::string extra(const std::string& like, const std::string& id, const std::string& name, const Words& words, const std::string& mask) {
    DataBlock& u = add("unit", tag + id);
    set(u, "like", like); set(u, "name", name);
    set(u, "torso", words.at("c1")); set(u, "legs", words.at("c2")); set(u, "gloves", words.at("c2")); set(u, "boots", words.at("c2"));
    set(u, "accent", words.at("c3")); set(u, "mask", words.at("c3")); set(u, "shoulders_color", words.at("c3"));
    if (!mask.empty()) set(u, "mask_style", mask);
    return tag + id;
  }
  DataBlock& troop(const std::string& id, const std::string& name, const std::string& faction, const std::string& units, int cost, int strength, int from, bool champion, const std::string& text) {
    DataBlock& t = add("troop", id);
    set(t, "name", name); set(t, "faction", faction); set(t, "units", units); set(t, "cost", std::to_string(cost)); set(t, "strength", std::to_string(strength)); set(t, "from", std::to_string(from));
    if (champion) set(t, "champion", "true");
    if (!text.empty()) set(t, "text", text);
    return t;
  }
};

const char* const kCopied[] = {"greed", "daring", "preach", "thrift", "grit", "mend", "habitat", "people"};

struct Gang { std::string id, name, captain, captainUnit; Words people; };

// A street gang: its people, and their captain.
Gang makeGang(Maker& m, const std::string& id) {
  Writer& w = m.w;
  const DataBlock& style = w.any("gang");
  Gang g;
  g.id = id;
  g.name = w.fill(w.one(style, "name"), {});
  Words words{{"gang", g.name}};
  m.colors(w.choice(w.any("gangcolors").str("pick")), words);
  const std::string mask = w.choice(style.str("mask"));
  const std::string who = g.name.rfind("the ", 0) == 0 ? g.name.substr(4) : g.name;
  g.people["bruiser"] = m.extra("thug", id + "_bruiser", who, words, mask);
  g.people["shooter"] = m.extra("gunner", id + "_shooter", who + " Shooter", words, mask);
  g.people["special"] = m.extra(style.str("special", "grenadier"), id + "_special", who + " Bomber", words, mask);
  g.people["heavy"] = m.extra("enforcer", id + "_heavy", who + " Heavy", words, mask);
  const DataBlock& cap = *w.block("captain", style.str("captain"));
  g.captain = w.fill(w.one(cap, "name"), words);
  g.captainUnit = m.person(cap, id + "_captain", words, g.captain);
  g.people["captain"] = g.captainUnit;
  DataBlock f{"faction", id, "saga faction " + id, {}};
  f.values = {{"name", capital(g.name)}, {"motto", w.one(style, "motto")}, {"text", w.one(style, "text")}, {"trait", style.str("trait")}, {"color", words["c1"] == "#e0e0e0" ? words["c3"] : words["c1"]}, {"street", "true"}};
  for (const char* k : kCopied) if (const std::string* v = style.find(k)) f.values.push_back({k, *v});
  m.out.push_back(f);
  auto units = [&](const char* k) { return w.fill(style.str(k), g.people); };
  m.troop(id + "_crew", who + " Crew", id, units("crew"), 10, 5, 0, false, "");
  m.troop(id + "_muscle", who + " Muscle", id, units("muscle"), 18, 8, 3, false, "");
  m.troop(id + "_heavies", who + " Heavies", id, units("heavies"), 27, 12, 6, false, "");
  m.troop(id + "_captain", g.captain, id, g.captainUnit + w.fill(" {bruiser} {shooter} {heavy} {shooter} {bruiser}", g.people), 34, 14, 4, true, w.fill(w.one(cap, "text"), words));
  return g;
}

// A hero institution, or neutrals with a price list: people who do not hide, two kinds of squads, and two
// heroes who each lead one. Champions of these are never killed, see Campaign::left().
void makeOutfit(Maker& m, const char* kind, const std::string& id) {
  Writer& w = m.w;
  const DataBlock& from = w.any(kind);
  const bool team = std::string(kind) == "team";
  const std::string name = w.fill(w.one(from, "name"), {});
  Words words{{"gang", name}};
  m.colors(w.choice(from.str("pick")), words);
  const std::string line = m.extra(from.str("line"), id + "_line", w.fill(from.str("linename"), {}), words, team ? "domino" : ""), guard = m.extra(from.str("guard"), id + "_guard", w.fill(from.str("guardname"), {}), words, "");
  DataBlock f{"faction", id, "saga faction " + id, {}};
  f.values = {{"name", capital(name)}, {"motto", w.one(from, "motto")}, {"text", w.one(from, "text")}, {"trait", from.str("trait")}, {"color", words["c1"]}, {"role", kind}};
  if (team) { f.values.push_back({"house", "true"}); if (const std::string b = from.str("belief"); b != "none") f.values.push_back({"belief", b}); }
  for (const char* k : {"deals", "bids"}) if (const std::string* v = from.find(k)) f.values.push_back({k, *v});
  for (const char* k : kCopied) if (const std::string* v = from.find(k)) f.values.push_back({k, *v});
  m.out.push_back(f);
  auto many = [&](const char* pattern) { std::string o; for (const char* c = pattern; *c; c++) o += (o.empty() ? "" : " ") + (*c == 'l' ? line : guard); return o; };
  m.troop(id + "_line", from.str("linename") + " Patrol", id, many("llllll"), 11, 5, 0, false, "");
  m.troop(id + "_guard", from.str("guardname"), id, many("gllgll"), 20, 9, 3, false, "");
  m.troop(id + "_strong", from.str("guardname") + " Reserve", id, many("glglgl"), 29, 13, 8, false, "");
  auto recipes = cut(from.str("heroes"), ' ');
  for (int i = 0; i < 2 && !recipes.empty(); i++) {
    const size_t k = size_t(w.rng.range(0, int(recipes.size()) - 1));
    const DataBlock& who = *w.block("hero", recipes[k]);
    recipes.erase(recipes.begin() + long(k));
    Words own = words;
    m.colors(w.choice(who.str("colors")), own);
    const std::string n = std::to_string(i + 1), hero = w.fill(w.one(who, "name"), own), unit = m.person(who, id + "_hero" + n, own, hero);
    if (!i) words["captain"] = hero;
    m.troop(id + "_hero" + n, hero, id, unit + " " + many("llgl"), 36 + 8 * i, 17 + 4 * i, 3 + 4 * i, true, w.fill(w.one(who, "text"), own));
  }
  // Every flashpoint that fits what they believe, as something that can happen with them.
  if (team) for (const DataBlock* p : w.all("flashpoint")) {
    if (const std::string t = p->str("team"); t != "any" && t != from.str("belief")) continue;
    DataBlock h{"happening", id + "_" + p->id, "saga flashpoint " + p->id, {}};
    h.values = {{"title", w.fill(p->str("title"), words)}, {"text", w.fill(p->str("text"), words)}, {"from", "4"}, {"team", id}};
    for (auto& [k, v] : p->values) if (k == "choice") {
      std::string c = w.fill(v, words);
      const size_t cutAt = c.rfind('|');
      for (const char* e : {"regard ", "duel "}) for (size_t at = cutAt; (at = c.find(e, at)) != std::string::npos; at += 8) c.insert(at + std::string(e).size() - 1, ":" + id);
      h.values.push_back({k, c});
    }
    m.out.push_back(h);
  }
}

// The squads of a people, one to a line: name | units | cost | strength | from | champion or queen, or nothing | text
void squads(Maker& m, const DataBlock& from, const std::string& id, const Words& words) {
  int n = 0;
  for (auto& kv : from.values) if (kv.first == "squad") {
    auto p = cut(kv.second, '|');
    p.resize(7);
    DataBlock& t = m.troop(id + "_s" + std::to_string(n++), m.w.fill(p[0], words), id, p[1], std::atoi(p[2].c_str()), std::atoi(p[3].c_str()), std::atoi(p[4].c_str()), p[5] == "champion", p[6]);
    if (p[5] == "queen") t.values.push_back({"queen", "true"});
  }
}
// A people that is not human. Most keep to themselves; some will deal with anybody.
void makeNation(Maker& m, const DataBlock& from, const std::string& id) {
  Writer& w = m.w;
  const std::string name = w.fill(w.one(from, "name"), {});
  DataBlock f{"faction", id, "saga faction " + id, {}};
  f.values = {{"name", capital(name)}, {"motto", w.one(from, "motto")}, {"text", w.one(from, "text")}, {"trait", from.str("trait")}, {"color", w.choice(from.str("pick"))}};
  if (const std::string* v = from.find("deals")) f.values.push_back({"deals", *v});
  for (const char* k : kCopied) if (const std::string* v = from.find(k)) f.values.push_back({k, *v});
  if (w.rng.chance(from.num("neutral") * .01f)) { f.values.push_back({"role", "hireling"}); f.values.push_back({"bids", from.str("bids", "10")}); }
  m.out.push_back(f);
  squads(m, from, id, {{"gang", name}});
}

// One of the armies a mastermind may have, out of those in this book: the mission's has only people in it.
const DataBlock& armyOf(Writer& w, const DataBlock& boss) {
  std::vector<const DataBlock*> all;
  for (auto& id : cut(boss.str("army"), '|')) if (const DataBlock* b = w.block("army", id)) all.push_back(b);
  return all.empty() ? w.any("army") : *all[size_t(w.rng.range(0, int(all.size()) - 1))];
}

struct Boss { std::string unit, name, title; const DataBlock* from = nullptr; };

// The soldiers of a mastermind. Their people are {line} and {elite}.
Words makeArmy(Maker& m, const DataBlock& army, const std::string& id, std::string& name) {
  Writer& w = m.w;
  Words words, people;
  name = w.fill(w.one(army, "name"), {});
  m.colors(w.choice(army.str("pick")), words);
  // Either people in uniform, or creatures as they are.
  auto one = [&](const char* k, const char* tag, const char* called, const char* mask) { const std::string u = army.str(k); return u.find(':') != std::string::npos ? u : m.extra(u, id + tag, army.str(called), words, mask); };
  people["line"] = one("like", "_line", "linename", "");
  people["elite"] = one("elite", "_elite", "elitename", "helmet");
  DataBlock f{"faction", id, "saga faction " + id, {}};
  f.values = {{"name", capital(name)}, {"motto", army.str("motto")}, {"text", army.str("text")}, {"trait", army.str("trait")}, {"color", words["c3"]}, {"hidden", "true"}, {"grit", "1.05"}};
  for (const char* k : {"habitat", "people"}) if (const std::string* v = army.find(k)) f.values.push_back({k, *v});
  m.out.push_back(f);
  const std::string line = army.str("linename"), elite = army.str("elitename");
  m.troop(id + "_line", line + " Platoon", id, w.fill("{line} {line} {line} {line} {line} {line} {line}", people), 20, 9, 0, false, "");
  m.troop(id + "_mixed", elite + " Column", id, w.fill("{elite} {line} {line} {line} {elite} {line} {line} {line}", people), 30, 13, 4, false, "");
  m.troop(id + "_elite", elite + "s", id, w.fill("{elite} {elite} {elite} {line} {elite} {elite} {elite} {line}", people), 38, 16, 12, false, "");
  return people;
}

Boss makeBoss(Maker& m, const char* rank, const std::string& id, Words words) {
  Writer& w = m.w;
  Boss b;
  b.from = &w.any(rank);
  m.colors(w.choice(b.from->str("colors")), words);
  b.name = w.fill(w.one(*b.from, "name"), words);
  words["name"] = b.name;
  b.unit = m.person(*b.from, id, words, b.name);
  for (auto& u : m.out) if (u.id == b.unit) b.title = u.str("role");
  return b;
}
// What they say when, kept with its gaps: {boss} and {district} are only known later.
void sayings(Maker& m, DataBlock& v, const Boss& b) {
  v.values.push_back({"name", b.name}); v.values.push_back({"unit", b.unit}); v.values.push_back({"title", b.title});
  for (const char* k : {"text", "rumor", "arrival", "taunt", "fall", "turn", "ending", "omen"}) if (const std::string s = m.w.one(*b.from, k); !s.empty()) v.values.push_back({k, m.w.fill(s, {})});
}

}  // namespace

// ------------------------------------------------------------------ the writer
const DataBlock* Writer::block(const std::string& type, const std::string& id) const { for (auto& b : book_) if (b.type == type && b.id == id) return &b; return nullptr; }
std::vector<const DataBlock*> Writer::all(const std::string& type) const { std::vector<const DataBlock*> out; for (auto& b : book_) if (b.type == type) out.push_back(&b); return out; }
const DataBlock& Writer::any(const std::string& type) {
  std::vector<const DataBlock*> all, fresh;
  for (auto& b : book_) if (b.type == type) { all.push_back(&b); if (!used_.count(type + " " + b.id)) fresh.push_back(&b); }
  static const DataBlock none;
  if (all.empty()) return none;
  auto& from = fresh.empty() ? all : fresh;
  const DataBlock& b = *from[size_t(rng.range(0, int(from.size()) - 1))];
  used_.insert(type + " " + b.id);
  return b;
}
std::string Writer::one(const DataBlock& b, const std::string& key) {
  std::vector<const std::string*> all;
  for (auto& kv : b.values) if (kv.first == key) all.push_back(&kv.second);
  return all.empty() ? "" : *all[size_t(rng.range(0, int(all.size()) - 1))];
}
std::string Writer::choice(const std::string& list) {
  if (list.find('|') == std::string::npos) return list;
  const auto all = cut(list, '|');
  return all.empty() ? "" : all[size_t(rng.range(0, int(all.size()) - 1))];
}
std::string Writer::fill(const std::string& text, const Words& words) {
  std::string out;
  for (size_t i = 0; i < text.size(); i++) {
    const char open = text[i], close = open == '{' ? '}' : open == '<' ? '>' : 0;
    const size_t end = close ? text.find(close, i) : std::string::npos;
    if (end == std::string::npos) { out += open; continue; }
    const std::string key = text.substr(i + 1, end - i - 1);
    i = end;
    if (close == '}') {
      const auto it = words.find(small(key));
      if (it == words.end()) out += "{" + key + "}";   // for somebody later
      else out += key.size() > 1 && upper(key[1]) ? large(it->second) : upper(key[0]) ? capital(it->second) : it->second;
      continue;
    }
    if (key.find('/') != std::string::npos) { const auto all = cut(key, '/'); out += all[size_t(rng.range(0, int(all.size()) - 1))]; continue; }
    const DataBlock* list = block("words", key);
    if (!list) { out += "<" + key + ">"; continue; }
    std::vector<std::string> all = cut(list->str("list"), '|'), fresh;
    for (auto& x : all) if (!used_.count(key + "=" + x)) fresh.push_back(x);
    if (fresh.empty()) fresh = all;
    const std::string word = fresh[size_t(rng.range(0, int(fresh.size()) - 1))];
    used_.insert(key + "=" + word);
    out += word;
  }
  return out;
}

Issue writeIssue(Writer& w, const std::string& kind, const Words& words) {
  Issue i;
  const DataBlock* b = w.block("issue", kind);
  if (!b) return i;
  i.title = w.fill(w.one(*b, "title"), words);
  i.face = b->str("face");
  i.text.push_back(w.fill(w.fill(w.one(*b, "text"), words), words));   // twice, since {rumor} may have gaps of its own
  for (auto& kv : b->values) if (kv.first == "more") i.text.push_back(w.fill(w.fill(kv.second, words), words));
  return i;
}

// ------------------------------------------------------------------ casting a campaign
std::vector<DataBlock> castCampaign(const std::vector<DataBlock>& book, const Casting& c) {
  Writer w(book, c.seed);
  Maker m{w, "s" + std::to_string(c.seed) + "_", {}};
  const int chains = std::max(0, c.chains), sides = std::max(1, chains);
  // A few hero institutions and neutrals, if there is room. At least one gang stays for every mastermind, and
  // of the rest about half are street gangs and half the old outfits, one or two of which may be on somebody's
  // payroll without saying so.
  const int room = std::max(0, c.rivals - chains);
  const int teams = std::min(room, c.teams >= 0 ? c.teams : c.rivals >= 6 ? 2 : c.rivals >= 2 ? 1 : 0);
  const int hirelings = std::min(room - teams, c.hirelings >= 0 ? c.hirelings : c.rivals >= 4 ? 1 : 0);
  const int others = std::max(0, c.rivals - teams);   // neutrals come on top
  const int gangs = std::max(chains, std::min(others, (others + 1) / 2));
  int outfits = std::clamp(others - gangs, 0, int(c.outfits.size()));
  std::vector<std::string> in, members[8];
  std::vector<std::vector<std::string>> homes = c.homes;
  homes.resize(size_t(sides));
  auto settle = [&](const std::string& id, int side) {
    for (int k = 0; k < sides && homes[size_t(side)].empty(); k++) side = (side + 1) % sides;   // that end is full
    for (auto& f : m.out) if (f.type == "faction" && f.id == id) if (auto& from = homes[size_t(side)]; !from.empty()) {
      const std::string home = from[size_t(w.rng.range(0, int(from.size()) - 1))];
      Maker::set(f, "home", home);
      for (auto& h : homes) h.erase(std::remove(h.begin(), h.end(), home), h.end());
    }
  };
  for (int i = 0; i < gangs; i++) {
    const int chain = i % sides;
    const std::string id = "gang" + std::to_string(i);
    makeGang(m, id);
    settle(id, chain);
    in.push_back(id); members[chain].push_back(id);
  }
  for (int i = 0; i < teams + hirelings; i++) {
    const std::string id = i < teams ? "team" + std::to_string(i) : "hire" + std::to_string(i - teams);
    makeOutfit(m, i < teams ? "team" : "hireling", id);
    settle(id, i % sides);
    in.push_back(id);
  }
  std::vector<std::string> pool = c.outfits;
  int secret = chains && (outfits > 1 || (outfits && w.rng.chance(.4f))) ? 1 : 0;
  if (chains > 1 && outfits > 2) secret = 2;
  int nations = c.nations >= 0 ? c.nations : 0;
  if (c.nations < 0) for (int i = 0; i < std::min(outfits, 3); i++) nations += w.rng.chance(.55f);
  for (int i = 0; outfits > 0 && i < nations && !w.all("nation").empty(); i++, outfits--) {
    const DataBlock& from = w.any("nation");
    const std::string id = "nation" + std::to_string(i), lives = from.str("lives");
    makeNation(m, from, id);
    int side = i % sides;
    // At home in its own kind of country, if any is left.
    std::vector<std::pair<int, std::string>> fit;
    for (int k = 0; k < sides; k++) for (auto& h : homes[size_t(k)]) if (const auto l = c.lands.find(h); l != c.lands.end() && (" " + lives + " ").find(" " + l->second + " ") != std::string::npos) fit.push_back({k, h});
    if (!fit.empty()) {
      const auto& [k, h] = fit[size_t(w.rng.range(0, int(fit.size()) - 1))];
      side = k;
      for (auto& f : m.out) if (f.type == "faction" && f.id == id) Maker::set(f, "home", h);
      const std::string home = h;
      for (auto& list : homes) list.erase(std::remove(list.begin(), list.end(), home), list.end());
    } else settle(id, side);
    in.push_back(id);
    if (secret > 0) members[--secret % sides].push_back(id);
  }
  for (; outfits > 0 && !pool.empty(); outfits--) {
    const size_t k = size_t(w.rng.range(0, int(pool.size()) - 1));
    in.push_back(pool[k]);
    if (secret > 0) members[--secret % sides].push_back(pool[k]);
    pool.erase(pool.begin() + long(k));
  }
  for (int i = 0; i < chains; i++) {
    const std::string n = std::to_string(i), army = "army" + n;
    const Boss boss = makeBoss(m, "mastermind", "boss" + n, c.words), lt = makeBoss(m, "lieutenant", "lt" + n, c.words);
    std::string armyName;
    const Words people = makeArmy(m, armyOf(w, *boss.from), army, armyName);
    m.troop("lt" + n, lt.name, army, lt.unit + w.fill(" {elite} {line} {line} {line} {line} {elite}", people), 60, 24, 9999, true, "").values.push_back({"villain", "lt" + n});
    m.troop("boss" + n, boss.name, army, boss.unit + w.fill(" {elite} {elite} {line} {line} {line} {elite} {elite}", people), 90, 34, 9999, true, "").values.push_back({"villain", "boss" + n});
    sayings(m, m.add("villain", "lt" + n), lt);
    sayings(m, m.add("villain", "boss" + n), boss);
    const auto plots = boss.from->list("plots");
    const DataBlock* plot = plots.empty() ? nullptr : w.block("plot", plots[size_t(w.rng.range(0, int(plots.size()) - 1))]);
    DataBlock k{"chain", n, "saga chain " + n, {}};
    std::string all;
    for (auto& g : members[i]) all += (all.empty() ? "" : ", ") + g;
    k.values = {{"gangs", all}, {"army", army}, {"lieutenant", "lt" + n}, {"mastermind", "boss" + n}};
    if (plot) { k.values.push_back({"plot", w.fill(w.one(*plot, "name"), {})}); for (auto& kv : plot->values) if (kv.first != "name") k.values.push_back(kv); }
    m.out.push_back(k);
  }
  if (c.finale) {
    const DataBlock& from = w.any("finale");
    Boss b;
    b.from = &from;
    Words words = c.words;
    if (const auto beasts = cut(from.str("beasts"), ' '); !beasts.empty()) { b.unit = "beast:" + beasts[size_t(w.rng.range(0, int(beasts.size()) - 1))]; b.name = w.fill(w.one(from, "name"), words); b.title = from.str("title"); }
    else {
      m.colors(w.choice(from.str("colors")), words);
      b.name = w.fill(w.one(from, "name"), words);
      b.unit = m.person(from, "finale", words, b.name);
      b.title = w.fill(from.str("title"), words);
    }
    DataBlock t{"threat", "finale", "saga threat", {}};
    t.values = {{"name", b.name}, {"unit", b.unit}, {"from", "9999"}, {"strength", from.str("strength")}, {"height", from.str("map")}, {"glow", from.str("glow")}, {"reward", "30"}, {"grade", "3"}, {"grows", "4"}};
    m.out.push_back(t);
    sayings(m, m.add("villain", "finale"), b);
  }
  DataBlock& cast = m.add("cast", "rivals");
  std::string all;
  for (auto& f : in) all += (all.empty() ? "" : ", ") + f;
  cast.values.push_back({"in", all});
  return m.out;
}

// ------------------------------------------------------------------ casting the story mission
std::vector<DataBlock> castMission(const std::vector<DataBlock>& book, uint32_t seed) {
  Writer w(book, seed * 2654435761ull + 77);
  Maker m{w, "m" + std::to_string(seed) + "_", {}};
  const Gang one = makeGang(m, "one"), two = makeGang(m, "two");
  const Boss boss = makeBoss(m, "mastermind", "boss", {}), lt = makeBoss(m, "lieutenant", "lt", {});
  std::string armyName;
  const Words people = makeArmy(m, armyOf(w, *boss.from), "army", armyName);
  m.out.erase(std::remove_if(m.out.begin(), m.out.end(), [](auto& b) { return b.type != "unit"; }), m.out.end());
  const auto plots = boss.from->list("plots");
  const DataBlock& plot = *w.block("plot", plots[size_t(w.rng.range(0, int(plots.size()) - 1))]);
  Words words{{"gang", one.name}, {"other", two.name}, {"captain", one.captain}, {"second", two.captain}, {"lt", lt.name}, {"boss", boss.name}, {"army", armyName},
              {"plot", w.fill(plot.str("name"), {})}, {"aim", plot.str("aim")}, {"city", "Saltgate"}, {"us", "the Beacon Institute"}, {"base", "Beacon House"}, {"district", "Downtown"}, {"bosstitle", boss.title}, {"lttitle", lt.title}};
  for (auto& [k, v] : one.people) words["a_" + k] = v;
  for (auto& [k, v] : two.people) words["b_" + k] = v;
  words["line"] = people.at("line"); words["elite"] = people.at("elite"); words["lt_unit"] = lt.unit; words["boss_unit"] = boss.unit;
  for (const char* k : {"rumor", "arrival", "fall", "taunt", "turn"}) for (auto* b : {&lt, &boss}) if (const std::string s = w.one(*b->from, k); !s.empty()) words[(b == &lt ? "lt_" : "boss_") + std::string(k)] = w.fill(s, words);
  // Every part of the series in turn, and one of the scenes written for it.
  std::vector<std::string> parts;
  for (auto& b : book) if (b.type == "scene") if (const std::string p = b.str("part"); std::find(parts.begin(), parts.end(), p) == parts.end()) parts.push_back(p);
  m.add("series", "story").values.push_back({"name", capital(words["plot"])});
  for (auto& part : parts) {
    std::vector<const DataBlock*> may;
    for (auto& b : book) if (b.type == "scene" && b.str("part") == part) may.push_back(&b);
    const DataBlock& from = *may[size_t(w.rng.range(0, int(may.size()) - 1))];
    DataBlock c{"chapter", from.id, from.where, {}};
    for (auto& [k, v] : from.values) c.values.push_back({k, w.fill(w.fill(k == "title" || k == "objective" || k == "fail" ? w.choice(v) : v, words), words)});
    m.out.push_back(c);
  }
  return m.out;
}

std::string saveBlock(const DataBlock& b, const std::string& prefix) {
  std::string o = "\n[" + prefix + b.type + " " + b.id + "]\n";
  for (auto& [k, v] : b.values) if (!v.empty()) o += k + " = " + v + "\n";
  return o;
}

}  // namespace neo
