#include "creator/hero.h"
#include <algorithm>
#include <cctype>
#include <fstream>
#include <set>
#include <sstream>
#include "client/parts.h"
#include "core/random.h"

namespace neo {
namespace fs = std::filesystem;
using nh::combat::kNone;
namespace {

constexpr size_t kMaxFile = 64 * 1024;   // heroes get passed around, so do not trust their size

std::string cleanLine(const std::string& s, size_t longest) {
  std::string o;
  for (char c : s) if (c >= 32 && c < 127 && o.size() < longest) o += c;
  return trim(o);
}
bool safeId(const std::string& s) { return !s.empty() && s.size() <= 48 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") == std::string::npos; }

// The keys a hero's file may set. Anything else could reach the unit's rules, which the points pay for.
bool lookKey(const std::string& k) {
  static const std::set<std::string> keys = {
      "skin", "hair", "eyes", "torso", "legs", "gloves", "boots", "accent", "mask", "second", "emblem_color", "paint", "skirt", "cape", "cape_lining",
      "mask_style", "pattern", "leg_pattern", "arm_pattern", "cut", "belt", "backing", "brow", "beard", "marks", "glove_style", "boot_style", "skirt_style", "cape_style",
      "skirt_length", "skirt_flare", "finish_torso", "finish_legs", "finish_gloves", "finish_boots", "finish_mask", "finish_skirt", "lipstick", "glow_eyes", "glow_emblem", "glow_trim",
      "leg_cover", "sleeves", "glove_start", "boot_start", "trunks", "emblem", "emblem_size", "hair_style", "hair_out", "headgear", "headgear_color", "ears", "ears_color",
      "shoulders_part", "shoulders_color", "back_part", "back_color", "weapon", "weapon_color", "offhand", "offhand_color", "tail_part", "tail_color", "aura", "power_fx"};
  return keys.count(k) || (k.rfind("shape.", 0) == 0 && k.size() < 40);
}

bool readSmall(const fs::path& p, std::string& out) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return false;
  out.resize(kMaxFile + 1);
  in.read(out.data(), std::streamsize(out.size()));
  out.resize(size_t(in.gcount()));
  return out.size() <= kMaxFile;
}
// Written beside the old file and swapped in, so a crash or a full disk never costs a hero.
bool writeWhole(const fs::path& p, const std::string& text) {
  std::error_code e;
  fs::create_directories(p.parent_path(), e);
  fs::path tmp = p;
  tmp += ".new";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << text;
    out.flush();
    if (!out) { out.close(); fs::remove(tmp, e); return false; }
  }
  fs::rename(tmp, p, e);
  if (!e) return true;
  std::error_code ignored;
  fs::remove(tmp, ignored);
  return false;
}

template <class T> const T& pick(Rng& rng, const std::vector<T>& v) { return v[size_t(rng.range(0, int(v.size()) - 1))]; }

const DataBlock* themeOf(const Rulebook& r, const Hero& h) {
  int best = 0;
  for (int i = 0; i < int(nh::combat::Source::Count); i++) if (h.build.sources[i] > h.build.sources[best]) best = i;
  const DataBlock* t = h.build.sources[best] > 0 ? findBlock(r.catalog.themes, nh::combat::name(nh::combat::Source(best))) : nullptr;
  return t ? t : &r.catalog.themes[0];
}

}  // namespace

const DataBlock* findBlock(const std::vector<DataBlock>& in, const std::string& id) { for (auto& b : in) if (b.id == id) return &b; return nullptr; }

std::string saveHero(const Rulebook& r, const Hero& h) {
  nh::combat::Build b = h.build;
  b.name = cleanLine(b.name, 24); b.alias = cleanLine(b.alias, 32); b.lore = cleanLine(b.lore, 240); b.origin = cleanLine(b.origin, 24);
  for (auto& p : b.powers) p.nickname = cleanLine(p.nickname, 24);
  std::string s = nh::combat::save(r.combat, b);
  s += "x.form=" + h.form + "\nx.body=" + h.body + "\nx.travel=" + h.travel + "\nx.personality=" + h.personality + "\n";
  for (auto& kv : h.look.values) s += "x.look." + kv.first + "=" + kv.second + "\n";
  return s;
}

bool loadHero(const Rulebook& r, const std::string& text, Hero& out, std::string& error) {
  Hero h;
  if (text.size() > kMaxFile) { error = "This file is too large to be a hero."; return false; }
  if (!nh::combat::load(r.combat, text, h.build, &error)) return false;
  auto& b = h.build;
  b.name = cleanLine(b.name, 24); b.alias = cleanLine(b.alias, 32); b.lore = cleanLine(b.lore, 240); b.origin = cleanLine(b.origin, 24);
  for (auto& p : b.powers) p.nickname = cleanLine(p.nickname, 24);
  if (b.powers.size() > 12) b.powers.resize(12);
  if (!(b.look.heightMetres >= 1.f && b.look.heightMetres <= 2.5f)) b.look.heightMetres = 1.8f;   // also catches nan
  int most = 0;
  for (auto& l : r.catalog.levels) most = std::max(most, l.integer("points"));
  b.budget = std::clamp(b.budget, 1, most);
  if (!safeId(b.id)) b.id.clear();
  std::istringstream in(text);
  std::string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (line.rfind("x.", 0) != 0 || eq == std::string::npos) continue;
    const std::string k = line.substr(2, eq - 2), v = cleanLine(line.substr(eq + 1), 80);
    if (k == "form") h.form = v;
    else if (k == "body") h.body = v;
    else if (k == "travel") h.travel = v;
    else if (k == "personality" && safeId(v)) h.personality = v;
    else if (k.rfind("look.", 0) == 0 && lookKey(k.substr(5))) setValue(h.look, k.substr(5), v);
  }
  if (!findBlock(r.catalog.forms, h.form)) h.form = r.catalog.forms[0].id;
  if (!r.catalog.body(h.body)) h.body = r.catalog.bodies[0].id;
  if (!findBlock(r.catalog.travels, h.travel)) h.travel = r.catalog.travels[0].id;
  b.body = findBlock(r.catalog.forms, h.form)->str("rules", "humanoid");
  out = std::move(h);
  return true;
}

void wearOutfit(Hero& h, const DataBlock& outfit) {
  // Everything about the cut goes; colors, face, hair and body stay.
  static const std::set<std::string> keep = {"brow", "beard", "emblem", "emblem_size", "hair_style", "hair_out", "lipstick", "aura", "power_fx"};
  std::vector<std::pair<std::string, std::string>> left;
  for (auto& kv : h.look.values) {
    const bool color = !kv.second.empty() && kv.second[0] == '#';
    if (color || keep.count(kv.first) || kv.first.rfind("shape.", 0) == 0) left.push_back(kv);
  }
  h.look.values = std::move(left);
  for (auto& kv : outfit.values) if (lookKey(kv.first) && (kv.second.empty() || kv.second[0] != '#')) setValue(h.look, kv.first, kv.second);
}

static void dye(Hero& h, Color main, Color second, Color trim) {
  const std::string a = colorText(main), b = colorText(second), c = colorText(trim);
  for (const char* k : {"torso", "legs", "mask"}) setValue(h.look, k, a);
  for (const char* k : {"gloves", "boots", "second", "cape", "skirt"}) setValue(h.look, k, b);
  for (const char* k : {"accent", "emblem_color"}) setValue(h.look, k, c);
}

void randomLook(const Rulebook& r, Hero& h, uint32_t seed) {
  const Catalog& cat = r.catalog;
  Rng rng(seed);
  const DataBlock& theme = *themeOf(r, h);
  h.look.values.clear();
  setValue(h.look, "hair_style", "short");
  const DataBlock* outfit = rng.chance(.65f) ? findBlock(cat.outfits, pick(rng, theme.list("outfits"))) : nullptr;
  wearOutfit(h, outfit ? *outfit : pick(rng, cat.outfits));
  // Colors: one of the theme's three-color sets, sometimes turned round.
  std::istringstream set(pick(rng, theme.list("colors")));
  Color c[3];
  for (Color& k : c) { DataBlock one; std::string v; set >> v; one.values = {{"c", v}}; k = one.color("c", rgb(0x808080)); }
  if (rng.chance(.25f)) std::swap(c[0], c[1]);
  dye(h, c[0], c[1], c[2]);
  if (rng.chance(.4f)) setValue(h.look, "legs", colorText(c[1]));
  if (rng.chance(.3f)) setValue(h.look, "mask", colorText(c[1]));
  auto hue = [&](const char* palette, int common, float odd) { auto& p = cat.palettes.at(palette); return colorText(p[size_t(rng.chance(odd) ? rng.range(0, int(p.size()) - 1) : rng.range(0, std::min(common, int(p.size())) - 1))]); };
  setValue(h.look, "skin", hue("skin", 11, .1f));
  setValue(h.look, "hair", hue("hair", 11, .2f));
  setValue(h.look, "eyes", hue("eyes", 8, .1f));
  setValue(h.look, "emblem", pick(rng, theme.list("emblems")));
  if (rng.chance(.35f)) setValue(h.look, "pattern", pick(rng, cat.names("pattern")));
  if (rng.chance(.35f)) setValue(h.look, "mask_style", pick(rng, cat.names("mask")));
  if (rng.chance(.5f)) setValue(h.look, "belt", pick(rng, cat.names("belt")));
  if (rng.chance(.4f)) setValue(h.look, "backing", pick(rng, cat.names("backing")));
  if (const std::string* hs = h.look.find("hair_style"); !hs || *hs != "fire") setValue(h.look, "hair_style", pick(rng, Parts::names("hair_style")));
  if (h.look.str("hair_style") == "fire") setValue(h.look, "hair", "#ff7020");
  setValue(h.look, "brow", pick(rng, std::vector<std::string>{"soft", "stern", "angry", "heavy"}));
  // A body, nudged so that no two are quite alike.
  const std::vector<std::string> people = {"heroic_m", "heroic_f", "lean", "average_m", "average_f", "curvy", "stretch", "elder"}, bulky = {"brute", "titan_f", "slab", "heavy", "heroic_m", "heroic_f"};
  h.body = pick(rng, h.build.stats[int(nh::combat::Stat::Might)] >= 6 || h.build.size > 3 ? bulky : people);
  if (!cat.body(h.body)) h.body = cat.bodies[0].id;
  const float sex = cat.body(h.body)->num("sex", .5f);
  for (const char* s : {"shape.nose_width", "shape.nose_length", "shape.jaw", "shape.chin", "shape.cheekbones", "shape.head_width", "shape.lips", "shape.eye_size", "shape.shoulders", "shape.waist"})
    setValue(h.look, s, std::to_string(rng.range(-.5f, .5f)).substr(0, 5));
  if (sex > .7f && rng.chance(.4f)) setValue(h.look, "beard", pick(rng, cat.names("beard")));
  if (sex < .3f && rng.chance(.4f)) setValue(h.look, "lipstick", "true");
  h.build.look.heightMetres = rng.range(1.55f, 1.98f) + .05f * (sex - .5f);
}

Hero newHero(const Rulebook& r) {
  Hero h;
  h.build.budget = r.catalog.levels[0].integer("points", 100);
  h.build.origin = "accident";
  wearOutfit(h, r.catalog.outfits[0]);
  dye(h, rgb(0x2464c8), rgb(0xd83028), rgb(0xf4b820));
  for (auto& kv : std::vector<std::pair<std::string, std::string>>{{"hair_style", "side part"}, {"brow", "stern"}, {"emblem", "star"}, {"skin", "#c08460"}, {"hair", "#1c1410"}, {"eyes", "#4a7a9a"}}) setValue(h.look, kv.first, kv.second);
  return h;
}

bool travelExists(const Rulebook& r, const DataBlock& t) {
  const auto traits = t.list("traits"), gear = t.list("gear");
  if (traits.empty() && gear.empty()) return true;
  for (auto& s : traits) if (r.combat.traits.find(s) != kNone) return true;
  for (auto& s : gear) if (r.combat.gear.find(s) != kNone) return true;
  return false;
}
bool canTravel(const Rulebook& r, const Hero& h, const DataBlock& t) {
  const auto traits = t.list("traits"), gear = t.list("gear");
  if (traits.empty() && gear.empty()) return true;
  auto has = [](const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); };
  for (auto i : h.build.traits) if (i < r.combat.traits.size() && has(traits, r.combat.traits[i].id)) return true;
  for (auto i : h.build.gear) if (i < r.combat.gear.size() && has(gear, r.combat.gear[i].id)) return true;
  return false;
}

Hero randomHero(const Rulebook& r, uint32_t seed, int budget, bool villain) {
  Hero h;
  static const std::vector<std::string> tempers = {"steady", "hothead", "protector", "showoff", "careful", "loner", "joker"};
  h.personality = tempers[hash32(seed * 977u) % tempers.size()];
  h.build = nh::combat::randomBuild(r.combat, seed, budget, villain);
  h.build.id.clear();
  randomLook(r, h, seed * 31 + 7);
  // The fastest way of moving that its traits and gear allow: the list runs from slow to fast.
  for (auto& t : r.catalog.travels) if (canTravel(r, h, t)) h.travel = t.id;
  return h;
}

nh::combat::Ledger check(const Rulebook& r, const Hero& h) {
  auto l = nh::combat::audit(r.combat, h.build);
  if (const DataBlock* t = findBlock(r.catalog.travels, h.travel); t && !canTravel(r, h, *t)) {
    const auto traits = t->list("traits");
    const auto id = traits.empty() ? kNone : r.combat.traits.find(traits[0]);
    l.problems.push_back(t->str("name", t->id) + " needs the " + (id == kNone ? std::string("right") : r.combat.traits[id].name) + " trait.");
  }
  return l;
}

float heroHeight(const Hero& h) { return h.build.look.heightMetres * nh::combat::bodyScale(h.build.size); }
std::string rigOf(const Rulebook& r, const Hero& h) { const DataBlock* f = findBlock(r.catalog.forms, h.form); return f && f->find("rig") ? f->str("rig") : h.body; }

DataBlock wornLook(const Rulebook& r, const Hero& h) {
  DataBlock look = h.look;
  auto wear = [&](const std::string& id) {
    const DataBlock* w = r.catalog.wornGear(id);
    if (!w) return;
    // Gear shows up in an empty hand or on a bare back; a part the player chose for the look stays.
    for (auto& kv : w->values) if (const std::string now = look.str(kv.first); now.empty() || now == "none") setValue(look, kv.first, kv.second);
  };
  for (auto g : h.build.gear) if (g < r.combat.gear.size()) wear(r.combat.gear[g].id);
  for (auto t : h.build.traits) if (t < r.combat.traits.size()) wear(r.combat.traits[t].id);   // a machine arm shows
  return look;
}

std::string enlist(const Rulebook& r, Defs& defs, const Hero& h, std::string& error) {
  const auto ledger = check(r, h);
  if (!ledger.ok()) { error = h.build.name + ": " + (ledger.problems.empty() ? "over budget." : ledger.problems[0]); return ""; }
  nh::combat::Build b = h.build;
  b.id = "hero_" + (b.id.empty() ? std::string("draft") : b.id);
  b.look.bulk = clamp01(.3f + .25f * float(b.stats[int(nh::combat::Stat::Might)]) / 10);
  const auto id = nh::combat::compile(r.combat, b);   // a later version of the same hero gets a fresh id
  if (id == kNone) { error = "The combat rules refused " + h.build.name + "."; return ""; }
  const nh::combat::UnitDef& c = r.combat.units[id];
  using nh::combat::Stat;
  DataBlock u = wornLook(r, h);
  u.type = "unit"; u.id = "hero:" + h.build.id; u.where = h.build.name;
  auto set = [&](const char* k, const std::string& v) { setValue(u, k, v); };
  auto num = [&](const char* k, float v) { set(k, std::to_string(v)); };
  const DataBlock* t = findBlock(r.catalog.travels, h.travel);
  set("name", h.build.name); set("role", h.build.alias); set("hero", "true"); set("body", rigOf(r, h)); set("rules", c.id);
  num("height", c.height);
  num("speed", float(c.stats[Stat::Speed]) * .1f * 1.2f);
  set("personality", h.personality);
  set("flies", t && t->flag("flies") ? "true" : "false");
  num("fly_speed", float(std::max(c.stats[Stat::FlySpeed], int(120))) * .1f);
  std::vector<std::string> errors;
  Defs one = loadDefs({u}, errors);
  if (!errors.empty()) { error = errors[0]; return ""; }
  UnitDef& made = one.units.at(u.id);
  if (t) for (auto& s : t->list("engine")) if (auto i = defs.styles.find(s); i != defs.styles.end()) made.travel.push_back(i->second);   // those this engine knows
  defs.units[u.id] = made;
  return u.id;
}

// ---- saved heroes ----
void Roster::load(const Rulebook& r, const fs::path& folder, const fs::path& starters) {
  folder_ = folder;
  entries_.clear(); problems_.clear(); team.clear();
  auto read = [&](const fs::path& dir, bool starter) {
    std::error_code e;
    std::vector<fs::path> files;
    for (fs::directory_iterator i(dir, e), end; !e && i != end; i.increment(e)) if (i->path().extension() == ".hero") files.push_back(i->path());
    std::sort(files.begin(), files.end());
    for (auto& f : files) {
      std::string text, error = "could not be read";
      Entry n;
      n.starter = starter;
      const auto wide = f.stem().u8string();          // never throws, whatever the file is called
      const std::string stem(wide.begin(), wide.end());
      if (!safeId(stem)) { problems_.push_back("A hero file has a name with more than a-z, 0-9 and _ in it."); continue; }
      if (!readSmall(f, text) || !loadHero(r, text, n.hero, error)) { problems_.push_back(stem + ": " + error); continue; }
      n.id = starter ? "starter_" + stem : stem;
      n.hero.build.id = n.id;      // the file's name decides, so a copied file is a new hero
      entries_.push_back(std::move(n));
    }
  };
  read(folder, false);
  read(starters, true);
  std::string text, id;
  if (readSmall(folder / "team.txt", text)) { std::istringstream in(text); while (in >> id) if (find(id) && team.size() < 4 && std::find(team.begin(), team.end(), id) == team.end()) team.push_back(id); }
}

const Roster::Entry* Roster::find(const std::string& id) const { for (auto& e : entries_) if (e.id == id) return &e; return nullptr; }

bool Roster::save(const Rulebook& r, Hero& h, std::string& error) {
  const Entry* was = find(h.build.id);
  std::string id = h.build.id;
  if (id.empty() || (was && was->starter)) {
    std::string base;
    for (char c : h.build.name) { c = char(std::tolower(static_cast<unsigned char>(c))); if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) base += c; else if (!base.empty() && base.back() != '_') base += '_'; }
    while (!base.empty() && base.back() == '_') base.pop_back();
    if (base.empty()) base = "hero";
    if (base == "con" || base == "prn" || base == "aux" || base == "nul" || base.rfind("com", 0) == 0 || base.rfind("lpt", 0) == 0 || base.rfind("starter_", 0) == 0) base = "the_" + base;   // names Windows keeps for itself
    id = base;
    std::error_code e;
    for (int n = 2; find(id) || fs::exists(folder_ / (id + ".hero"), e); n++) id = base + "_" + std::to_string(n);
  }
  Hero copy = h;
  copy.build.id = id;
  if (!writeWhole(folder_ / (id + ".hero"), saveHero(r, copy))) { error = "Could not write to " + folder_.string(); return false; }
  h.build.id = id;
  for (auto& e : entries_) if (e.id == id) { e.hero = h; return true; }
  entries_.insert(std::find_if(entries_.begin(), entries_.end(), [](auto& e) { return e.starter; }), Entry{id, h, false});
  return true;
}

bool Roster::remove(const std::string& id) {
  const Entry* e = find(id);
  if (!e || e->starter) return false;
  std::error_code err;
  fs::remove(folder_ / (id + ".hero"), err);
  if (err) return false;
  entries_.erase(entries_.begin() + (e - entries_.data()));
  team.erase(std::remove(team.begin(), team.end(), id), team.end());
  saveTeam();
  return true;
}
void Roster::saveTeam() const { std::string s; for (auto& t : team) s += t + "\n"; writeWhole(folder_ / "team.txt", s); }

}  // namespace neo
