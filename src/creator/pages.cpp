// The pages of the hero creator, one function each. A page only lists rows; creator.cpp draws them.
#include <random>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include "creator/creator.h"

namespace neo {
using namespace nh::combat;
using Nh = nh::combat::Database;
namespace {
std::string titled(std::string s) { if (!s.empty()) s[0] = char(std::toupper(static_cast<unsigned char>(s[0]))); for (char& c : s) if (c == '_') c = ' '; return s; }
std::string signedText(int v) { return v > 0 ? "+" + std::to_string(v) : std::to_string(v); }
std::string points(int v) { return v < 0 ? "pays " + std::to_string(-v) : std::to_string(v); }

void toHsv(Color c, float out[3]) {
  const float r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f, hi = std::max({r, g, b}), lo = std::min({r, g, b}), d = hi - lo;
  if (d > .001f) out[0] = std::fmod((hi == r ? (g - b) / d : hi == g ? 2 + (b - r) / d : 4 + (r - g) / d) / 6 + 1, 1.f);
  out[1] = hi > 0 ? d / hi : 0; out[2] = hi;
}
Color fromHsv(const float v[3]) {
  const float h = v[0] * 6;
  auto ch = [&](float shift) { const float k = std::fmod(shift + h, 6.f); return uint8_t(std::lround(255 * (v[2] - v[2] * v[1] * std::clamp(std::min(k, 4 - k), 0.f, 1.f)))); };
  Color c;
  c.r = ch(5); c.g = ch(3); c.b = ch(1);
  return c;
}
const char* const kSlots[] = {"Hands", "Head", "Body", "Back", "Belt"};
}  // namespace

// ---- rows that pages share ----
void Creator::heading(Rows& rows, const std::string& s) { rows.push_back({15, [this, s](Rect r) { ui_.text(r.x, r.y + 5, s, ink::Gold); ui_.rect({r.x + float(s.size()) * 6 + 4, r.y + 9, r.w - float(s.size()) * 6 - 4, .5f}, ink::Edge); }}); }
void Creator::note(Rows& rows, const std::string& s, Color c) { for (auto& l : Ui::wrap(s, 30)) rows.push_back({9, [this, l, c](Rect r) { ui_.text(r.x, r.y + 1, l, c); }}); }

Color Creator::colorOf(const std::string& k) const {
  if (hero_.look.find(k)) return hero_.look.color(k, rgb(0x808080));
  const Costume& c = look_.costume;
  auto from = [&](const char* key, Color fall) { return hero_.look.color(key, fall); };
  const Color second = from("second", from("legs", c.legs)), accent = from("accent", c.accent);
  // The same stand-ins as Looks::make, so a chip shows what is really drawn.
  if (k == "skin") return c.skin;
  if (k == "hair") return c.hair;
  if (k == "torso") return c.torso;
  if (k == "legs") return c.legs;
  if (k == "gloves") return c.gloves;
  if (k == "boots") return c.boots;
  if (k == "accent") return c.accent;
  if (k == "mask") return c.mask;
  if (k == "emblem_color") return accent;
  if (k == "skirt" || k == "second" || k == "shoulders_color" || k == "back_color" || k == "weapon_color") return second;
  if (k == "headgear_color") return from("mask", c.mask);
  if (k == "ears_color") return look_.partA;
  if (k == "offhand_color") return from("torso", c.torso);
  if (k == "tail_color") return from("hair", c.hair);
  if (k == "cape") return rgb(0xa02020);
  if (k == "cape_lining") return mix(from("cape", rgb(0xa02020)), rgb(0), .35f);
  if (k == "paint") return rgb(0xf0f0e8);
  if (k == "eyes") return rgb(0x4a6a8a);
  return rgb(0x808080);
}
std::string Creator::valueOf(const std::string& key, const std::string& normal) const {
  const std::string* v = hero_.look.find(key);
  return v && !v->empty() ? *v : normal;
}
void Creator::colorRow(Rows& rows, const std::string& label, const std::string& key) {
  rows.push_back({14, [=, this](Rect r) {
    const bool on = colorKey_ == key;
    if (on) ui_.rect(r, ink::Hot);
    ui_.textIn({r.x + 2, r.y, r.w - 40, r.h}, label, on ? ink::Gold : ink::Text);
    ui_.rect(r.right(34).inset(2), colorOf(key)); ui_.frame(r.right(34).inset(2), ui_.hover(r) ? rgb(0xffffff) : ink::Edge);
    if (ui_.clicked(r)) { colorKey_ = on ? "" : key; colorLabel_ = label; listKey_.clear(); }
  }});
}
void Creator::styleRow(Rows& rows, const std::string& label, const std::string& key, const std::vector<std::string>& names, const std::string& normal, const std::string& colorKey) {
  rows.push_back({14, [=, this](Rect r) {
    if (names.empty()) return;
    const std::string now = valueOf(key, normal);
    Rect box = r;
    if (!colorKey.empty()) {
      const Rect chip{r.x + r.w - 13, r.y + 1, 12, 12};
      if (ui_.swatch(chip, colorOf(colorKey), colorKey_ == colorKey)) { colorKey_ = colorKey_ == colorKey ? "" : colorKey; colorLabel_ = label; listKey_.clear(); }
      box.w -= 15;
    }
    const int hit = ui_.chooser(box, label, titled(now), listKey_ == key);
    if (hit == 2) { const bool was = listKey_ == key; listKey_ = was ? "" : key; listLabel_ = label; listNames_ = names; listNormal_ = normal; colorKey_.clear(); sideScroll_ = 0; }
    else if (hit) {
      const auto it = std::find(names.begin(), names.end(), now);
      const int n = int(names.size()), at = it == names.end() ? 0 : int(it - names.begin());
      setValue(hero_.look, key, names[size_t((at + hit + n) % n)]);
    }
  }});
}
void Creator::numberRow(Rows& rows, const std::string& label, const std::string& key, float lo, float hi, float rest) {
  rows.push_back({13, [=, this](Rect r) {
    float v = hero_.look.num(key, rest);
    if (ui_.slider(r, label, v, lo, hi, rest)) { char t[24]; std::snprintf(t, sizeof t, "%.3f", double(v)); setValue(hero_.look, key, t); }
  }});
}
void Creator::flagRow(Rows& rows, const std::string& label, const std::string& key) {
  rows.push_back({13, [=, this](Rect r) {
    const bool on = hero_.look.flag(key);
    const Rect box{r.x, r.y + 2, 9, 9};
    ui_.rect(box, ink::Field); ui_.frame(box, ui_.hover(r) ? rgb(0xffffff) : ink::Edge);
    if (on) ui_.rect(box.inset(2), ink::Gold);
    ui_.textIn({r.x + 14, r.y, r.w - 14, r.h}, label);
    if (ui_.clicked(r)) setValue(hero_.look, key, on ? "false" : "true");
  }});
}

void Creator::pageRows(Rows& rows) {
  switch (page_) {
    case Heroes: heroesPage(rows); break;
    case TeamPage: teamPage(rows); break;
    case Origin: originPage(rows); break;
    case Body: bodyPage(rows); break;
    case Face: facePage(rows); break;
    case CostumePage: costumePage(rows); break;
    case PartsPage: partsPage(rows); break;
    case Colors: colorsPage(rows); break;
    case EmblemPage: emblemPage(rows); break;
    case Powers: powersPage(rows); break;
    case Creator::Traits: traitsPage(rows); break;
    case GearPage: gearPage(rows); break;
    case Stats: statsPage(rows); break;
    default: break;
  }
}

// ---- pages ----
// The tutorial, in three parts.
void Creator::learnRows(Rows& rows) {
  heading(rows, "Learn to play");
  rows.push_back({18, [this](Rect r) {
    struct Part { const char* id; const char* name; const char* tip; };
    static constexpr Part parts[] = {{"basics", "Basics", "New here? Start with this. Camera, moving, fighting and helping each other up, in a few minutes."},
                                     {"powers", "Powers", "Powers, throwing cars, breaking walls and driving."},
                                     {"campaign", "Campaign", "A guide on the campaign map. It goes along with the campaign you have, or a new and calm one."}};
    const float w = (r.w - 8) / 3;
    bool first = true;   // the next one to take is lit
    for (size_t i = 0; i < 3; i++) {
      const Rect b{r.x + float(i) * (w + 4), r.y + 1, w, 15};
      const bool done = client_.trained.count(parts[i].id) > 0, lit = !done && first;
      if (!done) first = false;
      if (ui_.hover(b)) ui_.tip(std::string(parts[i].tip) + (done ? " Done." : ""));
      if (ui_.button(b, parts[i].name, lit)) { remember(); travelTeam_ = false; wantLesson = parts[i].id; }
    }
  }});
}

void Creator::heroesPage(Rows& rows) {
  rows.push_back({18, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    if (ui_.button({r.x, r.y + 1, w, 14}, "New hero")) { edit(newHero(book())); saved_.clear(); open("origin"); }
    if (ui_.button({r.x + w + 4, r.y + 1, w, 14}, "Surprise me")) { edit(randomHero(book(), ++dice_, hero_.build.budget, hero_.build.villain)); saved_.clear(); }
  }});
  // On top until it is done. After that it makes room for the heroes.
  const bool learned = client_.trained.count("basics") && client_.trained.count("powers") && client_.trained.count("campaign");
  if (!learned) learnRows(rows);
  heading(rows, "Campaign");
  rows.push_back({18, [this](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 15};
    if (ui_.hover(b)) ui_.tip("Six sides fight over a city, a coast or the whole world, one night at a time. You plan on the map, and fight the battles your heroes are in. Starts with the heroes ticked below.");
    std::string error;
    remember();
    if (ui_.button(b, campaignNight ? "Continue: night " + std::to_string(campaignNight) : "New campaign", true)) { travelTeam_ = false; if (enlistTeam(error)) wantCampaign = true; else say(error, true); }
  }});
  const auto& chapters = client_.unitDefs().story;
  const int at = client_.saved.chapter;
  heading(rows, at >= 0 ? "Story: " + client_.unitDefs().storyName : "Story");
  if (at >= 0 && at < int(chapters.size())) rows.push_back({18, [this, at](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 15};
    if (ui_.hover(b)) ui_.tip("Goes on from the start of this issue, with the heroes ticked below.");
    if (ui_.button(b, "Continue: #" + std::to_string(at + 1) + " " + client_.unitDefs().story[size_t(at)].title)) startStory(true);
  }});
  rows.push_back({18, [this, at](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect b{r.x, r.y + 1, w, 15}, s{r.x + w + 4, r.y + 1, w, 15};
    if (ui_.hover(b)) ui_.tip("A comic in eight issues: a street gang, whoever runs it, and whoever runs them. New villains and a new plot every time. Saves at every issue.");
    if (ui_.button(b, startOver_ ? "Sure? Replace" : "New story")) { if (at > 0 && !startOver_) startOver_ = true; else startStory(false); }
    if (ui_.hover(s)) ui_.tip("Manage multiple save slots: save, load, copy, rename, or delete.");
    if (ui_.button(s, "Manage saves")) wantSaves = true;
  }});
  // Every battle the game has, so that nobody needs to know a key for it.
  heading(rows, "Battle");
  struct Place { const char* name; bool bay; Biome biome; const char* tip; };
  static constexpr Place places[] = {
      {"City", false, Biome::City, "A bank job downtown."}, {"Bay", true, Biome::City, "Gunboats, a submarine, and what they woke up."},
      {"Forest", false, Biome::Forest, "A camp in the woods."}, {"Desert", false, Biome::Desert, "A camp among the dunes."},
      {"Peaks", false, Biome::Mountains, "A camp high in the snow."}, {"Coast", false, Biome::Coast, "A camp by the sea."}};
  for (size_t i = 0; i < std::size(places); i += 3) rows.push_back({17, [this, i](Rect r) {
    const float w = (r.w - 8) / 3;
    for (size_t k = i; k < i + 3; k++) {
      const Place& p = places[k];
      const Rect b{r.x + float(k - i) * (w + 4), r.y + 1, w, 14};
      if (ui_.hover(b)) ui_.tip(p.tip);
      if (ui_.button(b, p.name, client_.harbour == p.bay && client_.map.biome == p.biome)) { client_.harbour = p.bay; client_.map.biome = p.biome; }
    }
  }});
  rows.push_back({17, [this](Rect r) {     // always there, so that the buttons below stay put
    const bool wild = client_.map.biome != Biome::City;
    if (ui_.button({r.x, r.y + 1, r.w, 14}, "City street along the edge", wild && client_.map.cityEdge, wild)) client_.map.cityEdge = !client_.map.cityEdge;
  }});
  // Whose place it is: people's, or one of the habitats, at home there or only holding it.
  rows.push_back({17, [this](Rect r) {
    const Habitats& all = client_.unitDefs().habitats;
    const auto now = all.find(client_.map.habitat);
    const bool other = now != all.end(), can = !client_.harbour;
    const float w = (r.w - 4) * .5f;
    const Rect who{r.x, r.y + 1, w, 14}, how{r.x + w + 4, r.y + 1, w, 14};
    if (ui_.hover(who)) ui_.tip(!can ? "The bay battle is always in the human city." : other ? "Home of " + now->second.people + ". " + now->second.text : "Who lives there. Press for the next.");
    if (ui_.button(who, other ? now->second.name : std::string("Human"), other && can, can)) { const auto next = other ? std::next(now) : all.begin(); client_.map.habitat = next == all.end() ? "" : next->first; }
    if (ui_.hover(how)) ui_.tip("Built by them, or a human place that they have taken over.");
    if (ui_.button(how, client_.map.home ? "Built by them" : "Taken over", false, other && can)) client_.map.home = !client_.map.home;
  }});
  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect story{r.x, r.y + 1, w, 14}, custom{r.x + w + 4, r.y + 1, w, 14};
    if (ui_.hover(story)) ui_.tip("The default staged mission (bank job, bay fleet, or wilds ambush).");
    if (ui_.hover(custom)) ui_.tip("Sandbox test mode: generate any map type and pick your own enemy spawns on the right.");
    if (ui_.button(story, "Staged", !client_.customBattle)) client_.customBattle = false;
    if (ui_.button(custom, "Custom test", client_.customBattle)) { client_.customBattle = true; sideScroll_ = 0; }
  }});
  if (client_.customBattle) rows.push_back({16, [this](Rect r) {
    const float nw = 34;
    const Rect step{r.x, r.y + 1, r.w - nw - 3, 13}, rnd{r.x + r.w - nw, r.y + 1, nw, 13};
    const int hit = ui_.stepper(step, "Map seed", std::to_string(client_.customSeed), client_.customSeed > 1, client_.customSeed < 9999);
    if (hit) client_.customSeed = uint32_t(int(client_.customSeed) + hit);
    if (ui_.hover(rnd)) ui_.tip("Pick a random map seed.");
    if (ui_.button(rnd, "New")) client_.customSeed = uint32_t((++dice_ * 2654435761u) % 9998u + 1u);
  }});
  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const Rect mine{r.x, r.y + 1, w, 14}, show{r.x + w + 4, r.y + 1, w, 14};
    if (ui_.hover(mine)) ui_.tip("The heroes ticked below.");
    if (ui_.hover(show)) ui_.tip("Six ready heroes, each with a different way of crossing the map: swinging, free running, ice, jets and leaps.");
    if (ui_.button(mine, "My team", !travelTeam_)) travelTeam_ = false;
    if (ui_.button(show, "Movement six", travelTeam_)) travelTeam_ = true;
  }});
  if (client_.hasBattle() && !client_.game().inSkirmish()) rows.push_back({18, [this](Rect r) { if (ui_.button({r.x, r.y + 1, r.w, 14}, "Back to the fight")) wantReturn = true; }});
  auto list = [&](bool starter) {
    for (auto& e : roster_.entries()) if (e.starter == starter) {
      const std::string id = e.id;
      rows.push_back({24, [this, id](Rect r) {
        const auto* e = roster_.find(id);
        if (!e) return;
        const bool on = hero_.build.id == id;
        const Rect box{r.x, r.y + 1, r.w, 22}, tick{r.x + r.w - 15, r.y + 7, 10, 10};
        ui_.rect(box, on ? rgb(0x3c3422) : ui_.hover(box) ? ink::Hot : ink::Field);
        ui_.frame(box, on ? ink::Gold : ink::Edge);
        ui_.rect({r.x + 3, r.y + 4, 7, 16}, e->hero.look.color("torso", rgb(0x808080))); ui_.rect({r.x + 10, r.y + 4, 4, 16}, e->hero.look.color("accent", rgb(0xf0c040)));
        ui_.textIn({r.x + 18, r.y + 2, r.w - 36, 10}, e->hero.build.name, ink::Text);
        ui_.textIn({r.x + 18, r.y + 12, r.w - 36, 10}, e->hero.build.alias, ink::Dim);
        auto& team = roster_.team;
        const auto at = std::find(team.begin(), team.end(), id);
        ui_.rect(tick, rgb(0x0c1114)); ui_.frame(tick, ink::Edge);
        if (at != team.end()) ui_.rect(tick.inset(2), ink::Good);
        const Rect grab{tick.x - 4, r.y + 1, 19, 22};
        if (ui_.hover(grab)) ui_.tip("Goes into battle. Pick up to four.");
        if (ui_.clicked(grab)) {
          if (at != team.end()) team.erase(at); else if (team.size() < 4) team.push_back(id); else say("The team is full: four heroes at most.", true);
          travelTeam_ = false;
          roster_.saveTeam();
        } else if (ui_.clicked({r.x, r.y + 1, r.w - 20, 22}) && !on) {
          if (now_ != saved_ && past_.size()) say("Left the unsaved changes to " + hero_.build.name + " behind.");
          edit(e->hero);
        }
      }});
    }
  };
  const auto& all = roster_.entries();
  heading(rows, "Your heroes");
  if (std::none_of(all.begin(), all.end(), [](auto& e) { return !e.starter; })) note(rows, "None yet. Start from a new hero, a surprise, or one of these.");
  list(false);
  heading(rows, "Ready-made");
  list(true);
  if (learned) learnRows(rows);
}

void Creator::originPage(Rows& rows) {
  auto text = [&](const char* label, const char* name, std::string& v, size_t longest, const char* hint) {
    rows.push_back({10, [=, this](Rect r) { ui_.text(r.x, r.y + 2, label, ink::Dim); }});
    rows.push_back({17, [=, this, &v](Rect r) { ui_.field({r.x, r.y + 1, r.w, 13}, name, v, longest, hint); }});
  };
  Build& b = hero_.build;
  text("Hero name", "name", b.name, 24, "Click to type");
  text("Real name", "alias", b.alias, 32, "Who they are at home");
  text("Story", "lore", b.lore, 240, "What made them do this?");
  rows.push_back({16, [this](Rect r) {
    const auto it = client_.combatData().wordLists.find("origins");
    if (it == client_.combatData().wordLists.end() || it->second.empty()) return;
    const auto& v = it->second;
    const auto at = std::find(v.begin(), v.end(), hero_.build.origin);
    const int hit = ui_.chooser({r.x, r.y + 1, r.w, 14}, "Origin", titled(hero_.build.origin));
    if (hit) hero_.build.origin = v[size_t((int(at == v.end() ? v.begin() - v.begin() : at - v.begin()) + (hit < 0 ? -1 : 1) + int(v.size())) % int(v.size()))];
  }});
  rows.push_back({17, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    if (ui_.button({r.x, r.y + 1, w, 13}, "Hero", !hero_.build.villain)) hero_.build.villain = false;
    if (ui_.button({r.x + w + 4, r.y + 1, w, 13}, "Villain", hero_.build.villain)) hero_.build.villain = true;
  }});
  rows.push_back({16, [this](Rect r) {
    const auto& v = client_.unitDefs().team.personalities;
    if (v.empty()) return;
    const auto at = std::find_if(v.begin(), v.end(), [&](auto& p) { return p.id == hero_.personality; });
    const int now = at == v.end() ? 0 : int(at - v.begin()), n = int(v.size());
    const Rect b{r.x, r.y + 1, r.w, 14};
    if (ui_.hover(b)) ui_.tip(v[size_t(now)].text);
    if (const int hit = ui_.chooser(b, "Character", v[size_t(now)].name)) hero_.personality = v[size_t((now + (hit < 0 ? -1 : 1) + n) % n)].id;
  }});
  heading(rows, "Power level");
  const auto& levels = client_.looks().catalog().levels;
  for (size_t i = 0; i < levels.size(); i += 2) rows.push_back({16, [this, i](Rect r) {
    const auto& levels = client_.looks().catalog().levels;
    for (size_t k = i; k < i + 2 && k < levels.size(); k++) {
      const int p = levels[k].integer("points");
      if (ui_.button({r.x + float(k - i) * (r.w + 4) / 2, r.y + 1, (r.w - 4) / 2, 13}, levels[k].str("name") + " " + std::to_string(p), hero_.build.budget == p)) hero_.build.budget = p;
    }
  }});
  heading(rows, "Kind");
  for (auto& f : client_.looks().catalog().forms) rows.push_back({16, [this, &f](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 13};
    if (ui_.hover(b)) ui_.tip(f.str("text"));
    if (ui_.button(b, f.str("name", f.id), hero_.form == f.id)) { hero_.form = f.id; hero_.build.body = f.str("rules", "humanoid"); fresh_ = true; }
  }});
  heading(rows, "Gets about by");
  for (auto& t : client_.looks().catalog().travels) if (travelExists(book(), t)) rows.push_back({16, [this, &t](Rect r) {
    const Rect b{r.x, r.y + 1, r.w, 13};
    const bool can = canTravel(book(), hero_, t);
    std::string price;
    if (!can) if (const auto traits = t.list("traits"); !traits.empty()) if (const DefId d = client_.combatData().traits.find(traits[0]); d != kNone) price = "  (" + std::to_string(client_.combatData().traits[d].cost) + " points)";
    if (ui_.hover(b)) ui_.tip(t.str("text"));
    if (ui_.button(b, t.str("name", t.id) + price, hero_.travel == t.id)) setTravel(t);
  }});
}

void Creator::setTravel(const DataBlock& t) {
  hero_.travel = t.id;
  if (canTravel(book(), hero_, t)) return;
  const auto traits = t.list("traits");
  if (traits.empty()) return;
  const DefId d = client_.combatData().traits.find(traits[0]);
  if (d == kNone) { say("That one comes from gear. See the Gear page."); return; }
  hero_.build.traits.push_back(d);
  say("Added the " + client_.combatData().traits[d].name + " trait.");
}

void Creator::bodyPage(Rows& rows) {
  heading(rows, "Size");
  rows.push_back({14, [this](Rect r) {
    Build& b = hero_.build;
    static const char* const names[] = {"Insect", "Doll", "Toddler", "Child", "Small", "Person", "Large", "Huge", "Towering", "Giant"};
    const int hit = ui_.stepper(r, std::string("Size: ") + names[std::clamp(b.size + 2, 0, 9)], std::to_string(b.size), b.size > -2, b.size < 7);
    if (ui_.hover({r.x, r.y, r.w - 54, r.h})) ui_.tip("Changes strength, health, reach and how easily the hero is hit or thrown. 6 points a step away from person size.");
    b.size += hit;
  }});
  rows.push_back({14, [this](Rect r) { ui_.slider(r, "Height", hero_.build.look.heightMetres, 1.2f, 2.5f, 1.8f); }});
  if (!human()) { note(rows, "\nThis kind of hero has no build to shape. Its colors are on the Colors page."); return; }
  heading(rows, "Start from");
  const auto& bodies = client_.looks().catalog().bodies;
  for (size_t i = 0; i < bodies.size(); i += 2) rows.push_back({15, [this, i](Rect r) {
    const auto& bodies = client_.looks().catalog().bodies;
    for (size_t k = i; k < i + 2 && k < bodies.size(); k++) if (ui_.button({r.x + float(k - i) * (r.w + 4) / 2, r.y + 1, (r.w - 4) / 2, 13}, bodies[k].str("name", bodies[k].id), hero_.body == bodies[k].id)) {
      hero_.body = bodies[k].id;
      auto& v = hero_.look.values;      // a fresh start for the build; the face is kept
      const auto& sliders = client_.looks().shapes().sliders();
      v.erase(std::remove_if(v.begin(), v.end(), [&](auto& kv) {
        if (kv.first.rfind("shape.", 0) != 0) return false;
        for (auto& s : sliders) if (kv.first.substr(6) == s.name) return s.group == "Torso" || s.group == "Limbs";
        return true;
      }), v.end());
    }
  }});
  heading(rows, "Build");
  // Each slider rests where the chosen body has it.
  auto macro = [&](const char* label, const char* key, float most) {
    const DataBlock* p = client_.looks().catalog().body(hero_.body);
    const BodyShape plain = client_.looks().shapeOf(hero_.body, {});
    const std::string k = key;
    const float rest = k == "sex" ? plain.sex : k == "age" ? plain.age : k == "muscle" ? plain.muscle : k == "weight" ? plain.weight : k == "proportion" ? plain.proportion : plain.bust;
    (void)p;
    numberRow(rows, label, "shape." + k, 0, most, rest);
  };
  macro("Female - male", "sex", 1); macro("Muscle", "muscle", 1.25f); macro("Weight", "weight", 1.25f); macro("Heroic", "proportion", 1); macro("Age", "age", 1); macro("Bust", "bust", 1);
  for (const char* group : {"Torso", "Limbs"}) {
    heading(rows, group);
    for (auto& s : client_.looks().shapes().sliders()) if (s.group == group) { const DataBlock* p = client_.looks().catalog().body(hero_.body); numberRow(rows, s.label, "shape." + s.name, -1, 1, p ? p->num(s.name) : 0); }
  }
}

void Creator::facePage(Rows& rows) {
  if (!human()) { note(rows, "This kind of hero has no face to shape."); return; }
  const Catalog& c = client_.looks().catalog();
  styleRow(rows, "Hair", "hair_style", Parts::names("hair_style"), "none", "hair");
  flagRow(rows, "Hair shows over masks and hats", "hair_out");
  styleRow(rows, "Brows", "brow", c.names("brow"), c.names("brow")[1]);
  styleRow(rows, "Beard", "beard", c.names("beard"), "none");
  styleRow(rows, "Face paint", "marks", c.names("marks"), "none", "paint");
  styleRow(rows, "Ears", "ears", Parts::names("ears"), "none", "ears_color");
  colorRow(rows, "Skin", "skin");
  colorRow(rows, "Eyes", "eyes");
  flagRow(rows, "Glowing eyes", "glow_eyes");
  flagRow(rows, "Lipstick", "lipstick");
  for (const char* group : {"Head", "Features"}) {
    heading(rows, group);
    for (auto& s : client_.looks().shapes().sliders()) if (s.group == group) { const DataBlock* p = c.body(hero_.body); numberRow(rows, s.label, "shape." + s.name, -1, 1, p ? p->num(s.name) : 0); }
  }
}

void Creator::costumePage(Rows& rows) {
  if (!human()) { note(rows, "This kind of hero wears no costume. Its colors are on the Colors page."); return; }
  const Catalog& c = client_.looks().catalog();
  heading(rows, "Start from");
  for (size_t i = 0; i < c.outfits.size(); i += 2) rows.push_back({15, [this, i](Rect r) {
    const auto& o = client_.looks().catalog().outfits;
    for (size_t k = i; k < i + 2 && k < o.size(); k++) if (ui_.button({r.x + float(k - i) * (r.w + 4) / 2, r.y + 1, (r.w - 4) / 2, 13}, o[k].str("name", o[k].id))) { wearOutfit(hero_, o[k]); fresh_ = true; }
  }});
  const auto& finish = c.names("finish");
  heading(rows, "Top");
  styleRow(rows, "Pattern", "pattern", c.names("pattern"), "plain", "torso");
  styleRow(rows, "Cut", "cut", c.names("cut"), c.names("cut")[0]);
  styleRow(rows, "Arms", "arm_pattern", c.names("pattern"), "plain");
  numberRow(rows, "Sleeves", "sleeves", 0, 1, 1);
  styleRow(rows, "Material", "finish_torso", finish, finish[0]);
  colorRow(rows, "Second color", "second");
  colorRow(rows, "Trim", "accent");
  flagRow(rows, "Glowing trim", "glow_trim");
  styleRow(rows, "Element aura", "aura", c.names("aura"), "none");
  heading(rows, "Belt and legs");
  styleRow(rows, "Belt", "belt", c.names("belt"), c.names("belt")[1]);
  styleRow(rows, "Pattern", "leg_pattern", c.names("pattern"), "plain", "legs");
  numberRow(rows, "Leg cover", "leg_cover", 0, 1, 1);
  flagRow(rows, "Trunks", "trunks");
  styleRow(rows, "Material", "finish_legs", finish, finish[0]);
  heading(rows, "Skirt or coat");
  numberRow(rows, "Length", "skirt_length", 0, 1, 0);
  numberRow(rows, "Flare", "skirt_flare", 0, 1, .1f);
  styleRow(rows, "Style", "skirt_style", c.names("skirt_style"), c.names("skirt_style")[0], "skirt");
  styleRow(rows, "Material", "finish_skirt", finish, finish[0]);
  heading(rows, "Mask");
  styleRow(rows, "Mask", "mask_style", c.names("mask"), "none", "mask");
  styleRow(rows, "Material", "finish_mask", finish, finish[0]);
  heading(rows, "Gloves");
  styleRow(rows, "Style", "glove_style", c.names("glove_style"), c.names("glove_style")[0], "gloves");
  numberRow(rows, "Start at", "glove_start", 0, 1.02f, .6f);
  styleRow(rows, "Material", "finish_gloves", finish, finish[0]);
  heading(rows, "Boots");
  styleRow(rows, "Style", "boot_style", c.names("boot_style"), c.names("boot_style")[0], "boots");
  numberRow(rows, "Start at", "boot_start", 0, 1.02f, .62f);
  styleRow(rows, "Material", "finish_boots", finish, finish[0]);
  heading(rows, "Cape");
  styleRow(rows, "Cape", "cape_style", c.names("cape_style"), "none", "cape");
  colorRow(rows, "Lining", "cape_lining");
}

void Creator::partsPage(Rows& rows) {
  if (!human()) { note(rows, "This kind of hero takes no extra parts."); return; }
  note(rows, "Just for looks. What a hero can do comes from Powers, Traits and Gear.");
  for (auto& p : std::vector<std::array<const char*, 3>>{{"Headgear", "headgear", "headgear_color"}, {"Ears", "ears", "ears_color"}, {"Shoulders", "shoulders_part", "shoulders_color"}, {"Back", "back_part", "back_color"},
                                                         {"Right hand", "weapon", "weapon_color"}, {"Left hand", "offhand", "offhand_color"}, {"Tail", "tail_part", "tail_color"}}) {
    heading(rows, p[0]);
    styleRow(rows, "", p[1], Parts::names(p[1]), "none", p[2]);
  }
}

void Creator::colorsPage(Rows& rows) {
  heading(rows, "Schemes");
  const auto& themes = client_.looks().catalog().themes;
  for (size_t i = 0; i < themes.size(); i += 2) rows.push_back({14, [this, i](Rect r) {
    const auto& themes = client_.looks().catalog().themes;
    for (size_t t = i; t < i + 2 && t < themes.size(); t++) {
      const auto sets = themes[t].list("colors");
      const float w = r.w / 6;
      for (size_t k = 0; k < sets.size() && k < 3; k++) {
        const Rect b{r.x + (float(t - i) * 3 + float(k)) * w, r.y + 1, w - 2, 11};
        DataBlock c;
        for (size_t j = 0; j < 3; j++) { c.values.emplace_back(std::string(1, char('a' + j)), trim(sets[k].substr(std::min(j * 8, sets[k].size()), 8))); ui_.rect({b.x + float(j) * b.w / 3, b.y, b.w / 3, b.h}, c.color(c.values.back().first, rgb(0))); }
        ui_.frame(b, ui_.hover(b) ? rgb(0xffffff) : ink::Edge);
        if (ui_.clicked(b)) {
          for (const char* key : {"torso", "legs", "mask"}) setValue(hero_.look, key, c.values[0].second);
          for (const char* key : {"gloves", "boots", "second", "cape", "skirt"}) setValue(hero_.look, key, c.values[1].second);
          for (const char* key : {"accent", "emblem_color"}) setValue(hero_.look, key, c.values[2].second);
        }
      }
    }
  }});
  heading(rows, "Costume");
  if (!human()) { colorRow(rows, "Main", "torso"); colorRow(rows, "Detail", "accent"); return; }
  for (auto& p : std::vector<std::pair<const char*, const char*>>{{"Top", "torso"}, {"Second color", "second"}, {"Trim", "accent"}, {"Legs", "legs"}, {"Gloves", "gloves"}, {"Boots", "boots"}, {"Mask", "mask"}, {"Emblem", "emblem_color"}, {"Skirt", "skirt"}, {"Cape", "cape"}, {"Cape lining", "cape_lining"}}) colorRow(rows, p.first, p.second);
  heading(rows, "Person");
  for (auto& p : std::vector<std::pair<const char*, const char*>>{{"Skin", "skin"}, {"Hair", "hair"}, {"Eyes", "eyes"}, {"Face paint", "paint"}}) colorRow(rows, p.first, p.second);
  heading(rows, "Parts");
  for (auto& p : std::vector<std::pair<const char*, const char*>>{{"Headgear", "headgear_color"}, {"Ears", "ears_color"}, {"Shoulders", "shoulders_color"}, {"Back", "back_color"}, {"Right hand", "weapon_color"}, {"Left hand", "offhand_color"}, {"Tail", "tail_color"}}) colorRow(rows, p.first, p.second);
}

static Bitmap16 emblemNow(const Catalog& c, const std::string& v) {
  Bitmap16 b{};
  if (!emblemFromText(v, b)) for (auto& e : c.emblems) if (e.name == v) b = e.picture;
  return b;
}
void Creator::emblemPage(Rows& rows) {
  if (!human()) { note(rows, "This kind of hero has no chest to put an emblem on."); return; }
  note(rows, "Draw here, or start from one below.");
  rows.push_back({136, [this](Rect r) {
    Bitmap16 b = emblemNow(client_.looks().catalog(), hero_.look.str("emblem"));
    const Rect at{r.x + std::floor((r.w - 128) / 2), r.y + 4, 128, 128};
    const Color on = colorOf("emblem_color"), off = mix(colorOf("torso"), rgb(0x101010), .35f);
    for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) ui_.rect({at.x + float(x) * 8, at.y + float(y) * 8, 7.5f, 7.5f}, b[size_t(y)] >> x & 1 ? on : off);
    ui_.frame({at.x - 1, at.y - 1, 130, 130}, ink::Edge);
    const Vec2 m = ui_.mouse();
    const int cx = int((m.x - at.x) / 8), cy = int((m.y - at.y) / 8);
    const bool inside = at.has(m.x, m.y) && cx < 16 && cy < 16;
    ui_.clicked(at);                     // takes the mouse, so the drag is not someone else's
    if (ui_.pressedIn(at) && inside) brush_ = b[size_t(cy)] >> cx & 1 ? 0 : 1;
    if (brush_ >= 0 && inside) {
      const uint16_t bit = uint16_t(1u << cx);
      const Bitmap16 was = b;
      b[size_t(cy)] = uint16_t(brush_ ? b[size_t(cy)] | bit : b[size_t(cy)] & ~bit);
      if (b != was) setValue(hero_.look, "emblem", emblemText(b));
    }
    if (!ui_.buttonDown()) brush_ = -1;
  }});
  rows.push_back({17, [this](Rect r) {
    Bitmap16 b = emblemNow(client_.looks().catalog(), hero_.look.str("emblem")), o{};
    const float w = (r.w - 8) / 3;
    bool did = false;
    if (ui_.button({r.x, r.y + 1, w, 13}, "Clear")) did = true;
    if (ui_.button({r.x + w + 4, r.y + 1, w, 13}, "Mirror")) { did = true; for (size_t y = 0; y < 16; y++) for (int x = 0; x < 8; x++) if (b[y] >> x & 1) o[y] |= uint16_t(1u << x | 1u << (15 - x)); }
    if (ui_.button({r.x + 2 * w + 8, r.y + 1, w, 13}, "Invert")) { did = true; for (size_t y = 0; y < 16; y++) o[y] = uint16_t(~b[y]); }
    if (did) setValue(hero_.look, "emblem", emblemText(o));
  }});
  numberRow(rows, "Size", "emblem_size", .02f, .08f, .042f);
  const Catalog& c = client_.looks().catalog();
  styleRow(rows, "Behind it", "backing", c.names("backing"), "none", "emblem_color");
  flagRow(rows, "Glowing", "glow_emblem");
  heading(rows, "Library");
  for (size_t i = 0; i < c.emblems.size(); i += 8) rows.push_back({21, [this, i](Rect r) {
    const Catalog& c = client_.looks().catalog();
    for (size_t k = i; k < i + 8 && k < c.emblems.size(); k++) {
      const Rect b{r.x + float(k - i) * 21, r.y + 1, 19, 19};
      ui_.rect(b, hero_.look.str("emblem") == c.emblems[k].name ? rgb(0x6a5420) : ui_.hover(b) ? ink::Hot : ink::Field);
      // Runs of set pixels, so a whole library stays a handful of rectangles.
      for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) if (c.emblems[k].picture[size_t(y)] >> x & 1) { int e = x; while (e < 15 && c.emblems[k].picture[size_t(y)] >> (e + 1) & 1) e++; ui_.rect({b.x + 1.5f + float(x), b.y + 1.5f + float(y), float(e - x + 1), 1}, ink::Text); x = e; }
      if (ui_.hover(b)) ui_.tip(titled(c.emblems[k].name));
      if (ui_.clicked(b)) setValue(hero_.look, "emblem", c.emblems[k].name);
    }
  }});
}

void Creator::powersPage(Rows& rows) {
  heading(rows, "Power sources");
  for (int i = 0; i < int(Source::Count); i += 2) rows.push_back({14, [this, i](Rect r) {
    for (int k = i; k < i + 2; k++) {
      const Rect b{r.x + float(k - i) * (r.w / 2 + 1), r.y, r.w / 2 - 2, r.h};
      int8_t& lv = hero_.build.sources[k];
      const Rect label{b.x, b.y, b.w - 36, b.h};
      if (source_ == k) ui_.rect(label, rgb(0x6a5420));
      ui_.textIn({label.x + 2, label.y, label.w, label.h}, titled(name(Source(k))), lv > 0 ? ink::Text : ink::Dim);
      if (ui_.hover(label)) ui_.tip(client_.looks().catalog().hints.count(name(Source(k))) ? client_.looks().catalog().hints.at(name(Source(k))) + " Click to see its powers." : "");
      if (ui_.clicked(label)) source_ = source_ == k ? -1 : k;
      const Rect less{b.x + b.w - 35, b.y + 1, 11, 12}, more{b.x + b.w - 11, b.y + 1, 11, 12};
      if (ui_.hover(more) && lv < 8) ui_.tip(std::to_string(sourceCost(lv + 1) - sourceCost(lv)) + " points for the next level.");
      if (ui_.button(less, "-", false, lv > 0)) lv--;
      ui_.textIn({b.x + b.w - 24, b.y, 13, b.h}, std::to_string(int(lv)), lv > 0 ? ink::Gold : ink::Dim, 0);
      if (ui_.button(more, "+", false, lv < 8)) { lv++; source_ = k; }
    }
  }});
  heading(rows, "Power aesthetics");
  styleRow(rows, "Power theme", "power_fx", client_.looks().catalog().names("power_fx"), "as_power");
  heading(rows, source_ >= 0 ? titled(name(Source(source_))) + " powers" : source_ == -2 ? "Skills and brawn" : "All powers");
  rows.push_back({15, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    if (ui_.button({r.x, r.y, w, 12}, "All", source_ == -1)) source_ = -1;
    if (ui_.button({r.x + w + 4, r.y, w, 12}, "No source", source_ == -2)) source_ = -2;
  }});
  const Nh& db = client_.combatData();
  for (size_t i = 0; i < db.powers.size(); i++) {
    const nh::combat::PowerDef& p = db.powers[DefId(i)];
    if (p.id.find('.') != std::string::npos || p.id == "help_up") continue;
    if (source_ == -2 ? !p.needs.empty() : source_ >= 0 && std::none_of(p.needs.begin(), p.needs.end(), [&](auto& n) { return n.first == Source(source_); })) continue;
    rows.push_back({14, [this, i](Rect r) {
      const Nh& db = client_.combatData();
      const DefId id = DefId(i);
      const nh::combat::PowerDef& p = db.powers[id];
      auto& picks = hero_.build.powers;
      const auto at = std::find_if(picks.begin(), picks.end(), [&](auto& k) { return k.power == id; });
      const bool have = at != picks.end();
      bool open = true;
      for (auto& n : p.needs) open &= hero_.build.sources[int(n.first)] >= n.second;
      const Rect row{r.x, r.y, r.w - 14, 13};
      if (looked_ == id) ui_.rect(row, ink::Hot); else if (ui_.hover(row)) ui_.rect(row, ink::Field);
      ui_.textIn({r.x + 2, r.y, r.w - 62, 13}, p.name, have ? ink::Gold : open ? ink::Text : ink::Dim);
      std::string need;
      if (!p.needs.empty()) need = std::to_string(int(p.needs[0].second));
      if (source_ == -1 && !p.needs.empty()) need = std::string(name(p.needs[0].first)).substr(0, 3) + need;
      ui_.textIn({r.x + r.w - 62, r.y, 30, 13}, need, open ? ink::Dim : ink::Bad, 1);
      ui_.textIn({r.x + r.w - 32, r.y, 15, 13}, std::to_string(db.powerCost(p)), ink::Dim, 1);
      if (ui_.hover({r.x + r.w - 62, r.y, 30, 13}) && !p.needs.empty()) ui_.tip("Source level needed.");
      if (ui_.hover({r.x + r.w - 32, r.y, 18, 13})) ui_.tip("Price in points.");
      if (ui_.clicked(row)) { looked_ = id; picked_ = have ? int(at - picks.begin()) : -1; colorKey_.clear(); listKey_.clear(); }
      if (ui_.button({r.x + r.w - 12, r.y, 12, 12}, have ? "-" : "+", have, have || picks.size() < 12)) {
        if (have) { picks.erase(at); picked_ = -1; }
        else {
          PowerPick k;
          k.power = id;
          picks.push_back(k);
          // Buying a power buys the source level it needs, since one without the other is no use.
          for (auto& n : p.needs) hero_.build.sources[int(n.first)] = std::max(hero_.build.sources[int(n.first)], n.second);
          picked_ = int(picks.size()) - 1;
        }
        looked_ = id;
      }
    }});
  }
}

void Creator::traitsPage(Rows& rows) {
  const Nh& db = client_.combatData();
  auto list = [&](bool flaws) {
    for (size_t i = 0; i < db.traits.size(); i++) {
      if (!db.traits[DefId(i)].cost || (db.traits[DefId(i)].cost < 0) != flaws) continue;
      rows.push_back({14, [this, i](Rect r) {
        const Nh& db = client_.combatData();
        const TraitDef& t = db.traits[DefId(i)];
        auto& v = hero_.build.traits;
        const auto at = std::find(v.begin(), v.end(), DefId(i));
        const bool have = at != v.end();
        bool open = true;
        for (auto& n : t.needs) open &= hero_.build.sources[int(n.first)] >= n.second;
        if (have) ui_.rect({r.x, r.y, r.w, 13}, rgb(0x3c3422));
        if (ui_.hover(r)) {
          ui_.rect({r.x, r.y, r.w, 13}, ink::Hot);
          std::string tip = (t.text.empty() ? "" : t.text + "\n") + describeKit(db, t);
          for (auto& n : t.needs) tip += "\nNeeds " + titled(name(n.first)) + " " + std::to_string(int(n.second)) + ".";
          ui_.tip(tip);
        }
        ui_.textIn({r.x + 2, r.y, r.w - 50, 13}, t.name, have ? ink::Gold : open ? ink::Text : ink::Dim);
        ui_.textIn({r.x + r.w - 50, r.y, 46, 13}, points(t.cost), t.cost < 0 ? ink::Good : ink::Dim, 1);
        if (ui_.clicked(r)) { if (have) v.erase(at); else v.push_back(DefId(i)); }
      }});
    }
  };
  heading(rows, "Traits");
  list(false);
  heading(rows, "Flaws");
  note(rows, "Each flaw pays points back, up to 30 in all.");
  list(true);
}

void Creator::gearPage(Rows& rows) {
  const Nh& db = client_.combatData();
  for (int slot = 0; slot < 5; slot++) {
    const DefId body = db.bodies.find(hero_.build.body);
    const int room = body == kNone ? 0 : db.bodies[body].slots[slot];
    int used = 0;
    for (auto g : hero_.build.gear) if (int(db.gear[g].slot) == slot) used += slot == 0 && db.gear[g].weapon != kNone ? std::max(1, db.weapons[db.gear[g].weapon].hands) : 1;
    heading(rows, std::string(kSlots[slot]) + "  " + std::to_string(used) + " of " + std::to_string(room));
    for (size_t i = 0; i < db.gear.size(); i++) {
      if (int(db.gear[DefId(i)].slot) != slot || !db.gear[DefId(i)].cost) continue;
      rows.push_back({14, [this, i](Rect r) {
        const Nh& db = client_.combatData();
        const GearDef& g = db.gear[DefId(i)];
        auto& v = hero_.build.gear;
        const auto at = std::find(v.begin(), v.end(), DefId(i));
        const bool have = at != v.end();
        if (have) ui_.rect({r.x, r.y, r.w, 13}, rgb(0x3c3422));
        if (ui_.hover(r)) {
          ui_.rect({r.x, r.y, r.w, 13}, ink::Hot);
          std::string tip = (g.text.empty() ? "" : g.text + "\n") + describeKit(db, g);
          if (g.weapon != kNone) {
            const WeaponDef& w = db.weapons[g.weapon];
            tip += "\n" + std::to_string(w.damage) + " " + name(w.element) + " damage, " + (w.range > 0 ? "range " + std::to_string(int(w.range)) + " m" : "close combat") + (w.hands > 1 ? ", two hands" : "") + ".";
          }
          ui_.tip(tip);
        }
        ui_.textIn({r.x + 2, r.y, r.w - 30, 13}, g.name, have ? ink::Gold : ink::Text);
        ui_.textIn({r.x + r.w - 30, r.y, 26, 13}, points(g.cost), ink::Dim, 1);
        if (ui_.clicked(r)) { if (have) v.erase(at); else v.push_back(DefId(i)); }
      }});
    }
  }
}

void Creator::statsPage(Rows& rows) {
  note(rows, "Changes from a trained hero's numbers. Going below pays half back.");
  for (int i = 0; i < kStatCount; i++) {
    if (statCost(Stat(i), 100) == 0) continue;          // not for sale
    rows.push_back({14, [this, i](Rect r) {
      int8_t& v = hero_.build.stats[i];
      const Stat s = Stat(i);
      const int step = s == Stat::Hp || s == Stat::Speed ? 5 : 1;
      // The rules know the limits; ask them instead of keeping a second copy here.
      auto legal = [&](int to) {
        if (to < -127 || to > 127) return false;
        Build b;
        b.name = "x"; b.budget = 1 << 20; b.body = hero_.build.body; b.stats[i] = int8_t(to);
        return audit(client_.combatData(), b).ok();
      };
      const auto& hints = client_.looks().catalog().hints;
      if (ui_.hover({r.x, r.y, r.w - 54, r.h})) ui_.tip((hints.count(name(s)) ? hints.at(name(s)) + "\n" : "") + "Next step: " + std::to_string(statCost(s, v + step) - statCost(s, v)) + " points.");
      const int hit = ui_.stepper(r, label(s), signedText(v), legal(v - step), legal(v + step));
      v = int8_t(v + hit * step);
    }});
  }
}

// ---- the panel on the right ----
void Creator::sidePanel(Rect r) {
  if (!colorKey_.empty()) colorDetail(r);
  else if (!listKey_.empty()) listDetail(r);
  else if (page_ == Heroes && client_.customBattle) customDetail(r);
  else if (page_ == Heroes) rosterDetail(r);
  else if (page_ == TeamPage) careerDetail(r);
  else if (page_ == Powers) powerDetail(r);
  else summary(r);
}

void Creator::colorDetail(Rect r) {
  ui_.text(r.x, r.y, colorLabel_, ink::Gold);
  const Color now = colorOf(colorKey_);
  ui_.rect({r.x + r.w - 40, r.y - 2, 40, 12}, now); ui_.frame({r.x + r.w - 40, r.y - 2, 40, 12}, ink::Edge);
  const auto& palettes = client_.looks().catalog().palettes;
  const bool person = colorKey_ == "skin" || colorKey_ == "hair" || colorKey_ == "eyes";
  const auto it = palettes.find(person ? colorKey_ : "cloth");
  float y = r.y + 16;
  if (it != palettes.end()) {
    const float w = r.w / 8;
    for (size_t i = 0; i < it->second.size(); i++) {
      const Color c = it->second[i];
      if (ui_.swatch({r.x + float(i % 8) * w, y + float(i / 8) * 17, w - 3, 14}, c, colorText(c) == colorText(now))) setValue(hero_.look, colorKey_, colorText(c));
    }
    y += float((it->second.size() + 7) / 8) * 17 + 4;
  }
  // Hue has no meaning for a gray, so the sliders remember it while they are in use.
  if (hueOf_ != colorKey_ + colorText(now)) { toHsv(now, hue_); hueOf_ = colorKey_ + colorText(now); }
  ui_.text(r.x, y, "Or mix your own", ink::Dim);
  static const char* const names[] = {"Hue", "Strength", "Brightness"};
  for (int i = 0; i < 3; i++) if (ui_.slider({r.x, y + 12 + float(i) * 14, r.w, 13}, names[i], hue_[i], 0, i ? 1 : .999f, i ? 1 : 0)) {
    const std::string c = colorText(fromHsv(hue_));
    setValue(hero_.look, colorKey_, c);
    hueOf_ = colorKey_ + c;
  }
  if (ui_.button({r.x, y + 60, r.w, 13}, "Use on whole costume")) for (const char* k : {"torso", "legs", "gloves", "boots", "mask", "second", "cape", "skirt"}) setValue(hero_.look, k, colorText(now));
  if (ui_.button({r.x, r.y + r.h - 14, r.w, 13}, "Done")) colorKey_.clear();
}

void Creator::listDetail(Rect r) {
  ui_.text(r.x, r.y, listLabel_.empty() ? "Choose" : listLabel_, ink::Gold);
  Rows rows;
  const std::string now = valueOf(listKey_, listNormal_);
  for (auto& n : listNames_) rows.push_back({14, [this, n, now](Rect q) { if (ui_.button({q.x, q.y, q.w, 13}, titled(n), n == now)) setValue(hero_.look, listKey_, n); }});
  ui_.column({r.x, r.y + 13, r.w, r.h - 30}, sideScroll_, rows);
  if (ui_.button({r.x, r.y + r.h - 14, r.w, 13}, "Done")) listKey_.clear();
}

void Creator::rosterDetail(Rect r) {
  const Build& b = hero_.build;
  float y = r.y;
  ui_.textIn({r.x, y, r.w, 9}, b.name.empty() ? "Nameless" : b.name, ink::Gold); y += 11;
  if (!b.alias.empty()) { ui_.textIn({r.x, y, r.w, 9}, b.alias, ink::Text); y += 11; }
  y += ui_.paragraph({r.x, y, r.w, 64}, b.lore) + 5;
  const DataBlock* t = findBlock(client_.looks().catalog().travels, hero_.travel);
  ui_.textIn({r.x, y, r.w, 9}, (t ? t->str("name") : "Run") + std::string(", ") + std::to_string(b.budget) + " points"); y += 13;
  for (size_t i = 0; i < b.powers.size() && y < r.y + r.h - 46; i++, y += 10) {
    const auto& p = client_.combatData().powers[b.powers[i].power];
    ui_.textIn({r.x, y, 12, 9}, i < 4 ? std::string(1, "QWER"[i]) : "", ink::Gold);
    ui_.textIn({r.x + 12, y, r.w - 12, 9}, b.powers[i].nickname.empty() ? p.name : b.powers[i].nickname);
  }
  const auto* e = roster_.find(b.id);
  const float at = r.y + r.h - 30, w = (r.w - 4) / 2;
  if (ui_.button({r.x, at, w, 13}, "Edit")) open("body");
  if (ui_.button({r.x + w + 4, at, w, 13}, "Make a copy")) {
    Hero h = hero_;
    h.build.id.clear();
    if (h.build.name.size() < 22) h.build.name += " 2";
    std::string error;
    if (roster_.save(book(), h, error)) { edit(h); say("Copied. Change away."); } else say(error, true);
  }
  if (e && !e->starter) {
    const bool sure = erase_ == e->id;
    if (ui_.button({r.x, at + 16, r.w, 13}, sure ? "Click again to delete" : "Delete", sure)) {
      if (!sure) erase_ = e->id;
      else if (roster_.remove(erase_)) { client_.record.careers.erase("hero:" + erase_); std::erase_if(client_.record.together, [&](auto& t) { return ("+" + t.first + "+").find("+hero:" + erase_ + "+") != std::string::npos; }); client_.recordChanged = true; erase_.clear(); edit(roster_.entries().empty() ? newHero(book()) : roster_.entries()[0].hero); say("Deleted."); }
      else { erase_.clear(); say("Could not delete the file.", true); }
    }
  }
  if (!e || erase_ != e->id) erase_.clear();
}

void Creator::startStory(bool goOn) {
  std::string error;
  remember();
  travelTeam_ = false;
  if (!enlistTeam(error)) { say(error, true); return; }
  startOver_ = false;
  client_.story = {true, 0, 0, Client::nextStory(std::random_device{}())};   // other villains every time
  if (goOn) client_.story = {true, client_.saved.chapter, client_.saved.time, client_.saved.seed, client_.saved.clean};
  else client_.saved.chapter = -1;
  wantBattle = true;
}

void Creator::customDetail(Rect r) {
  int total = 0;
  for (const auto& s : client_.customSpawns) total += s.count;
  ui_.textIn({r.x, r.y, r.w - 48, 10}, "Test enemies", ink::Gold);
  ui_.textIn({r.x + r.w - 48, r.y, 48, 10}, total ? std::to_string(total) + " total" : "Empty", total ? ink::Good : ink::Dim, 1);

  const float bw = (r.w - 4) / 2;
  const Rect clr{r.x, r.y + 13, bw, 13}, mix{r.x + bw + 4, r.y + 13, bw, 13};
  if (ui_.hover(clr)) ui_.tip("Remove all enemies for an empty sandbox map.");
  if (ui_.hover(mix)) ui_.tip("Load a quick mixed squad (3 thugs, 2 gunners, 1 enforcer).");
  if (ui_.button(clr, "Clear", false, total > 0)) client_.customSpawns.clear();
  if (ui_.button(mix, "Quick squad")) {
    client_.customSpawns.clear();
    client_.setCustomSpawn("thug", 3);
    client_.setCustomSpawn("gunner", 2);
    client_.setCustomSpawn("enforcer", 1);
  }

  Rows rows;
  auto groupHead = [&](const char* title) {
    rows.push_back({14, [this, title](Rect q) {
      ui_.text(q.x, q.y + 4, title, ink::Gold);
      const float tw = float(std::string(title).size()) * 6 + 4;
      if (q.w > tw) ui_.rect({q.x + tw, q.y + 8, q.w - tw, .5f}, ink::Edge);
    }});
  };
  auto unitRow = [&](const std::string& id) {
    const UnitDef* d = client_.unitDefs().find(id);
    if (!d) return;
    const std::string label = d->name.empty() ? titled(id) : d->name;
    const std::string role = d->role;
    rows.push_back({14, [this, id, label, role](Rect q) {
      const int n = client_.customSpawnCount(id);
      if (n > 0) ui_.rect(q, rgb(0x283228));
      if (!role.empty() && ui_.hover({q.x, q.y, q.w - 50, q.h})) ui_.tip(role);
      const int hit = ui_.stepper(q, label, std::to_string(n), n > 0, n < 50);
      if (hit) client_.setCustomSpawn(id, std::clamp(n + hit, 0, 50));
    }});
  };

  groupHead("Syndicate");
  for (const char* id : {"thug", "gunner", "rocketeer", "grenadier", "hornet", "enforcer", "clockwork_man"}) unitRow(id);
  groupHead("Vehicles and mecha");
  for (const char* id : {"gun_truck", "bullion_van", "tank", "helicopter", "strider"}) unitRow(id);
  groupHead("Bosses");
  for (const char* id : {"scrapjack", "old_brine", "nobody_home", "iron_commuter", "foreclosure", "overtime"}) unitRow(id);
  groupHead("Water");
  for (const char* id : {"gunboat", "brass_pike", "mother_eel"}) unitRow(id);

  bool anyBeast = false;
  for (const auto& [id, d] : client_.unitDefs().units) {
    if (id.rfind("beast:", 0) == 0) {
      if (!anyBeast) { groupHead("Creatures"); anyBeast = true; }
      unitRow(id);
    }
  }

  ui_.column({r.x, r.y + 30, r.w, r.h - 30}, sideScroll_, rows);
}

void Creator::powerDetail(Rect r) {
  const Nh& db = client_.combatData();
  auto& picks = hero_.build.powers;
  // The picks, in the order they sit on the keys.
  ui_.text(r.x, r.y, "Your powers", ink::Gold);
  float y = r.y + 11;
  if (picks.empty()) { ui_.paragraph({r.x, y, r.w, 40}, "None yet. Press + beside a power. The first four go on Q W E R."); y += 22; }
  for (size_t i = 0; i < picks.size(); i++, y += 11) {
    const bool on = picked_ == int(i);
    const Rect row{r.x, y, r.w - 24, 10};
    if (on) ui_.rect({r.x, y, r.w, 10}, rgb(0x3c3422)); else if (ui_.hover(row)) ui_.rect(row, ink::Hot);
    ui_.textIn({r.x + 2, y, 10, 10}, i < 4 ? std::string(1, "QWER"[i]) : "-", i < 4 ? ink::Gold : ink::Dim);
    ui_.textIn({r.x + 12, y, r.w - 52, 10}, picks[i].nickname.empty() ? db.powers[picks[i].power].name : picks[i].nickname);
    ui_.textIn({r.x + r.w - 40, y, 14, 10}, std::to_string(pickCost(db, picks[i])), ink::Dim, 1);
    if (ui_.clicked(row)) { picked_ = int(i); looked_ = picks[i].power; }
    int move = 0;
    if (ui_.button({r.x + r.w - 22, y, 11, 10}, "^", false, i > 0)) move = -1;
    if (ui_.button({r.x + r.w - 11, y, 11, 10}, "v", false, i + 1 < picks.size())) move = 1;
    if (move) { std::swap(picks[i], picks[size_t(int(i) + move)]); if (picked_ == int(i)) picked_ += move; else if (picked_ == int(i) + move) picked_ -= move; break; }
  }
  y += 5;
  ui_.rect({r.x, y, r.w, .5f}, ink::Edge);
  y += 5;
  if (picked_ >= int(picks.size())) picked_ = -1;
  if (looked_ == kNone && picked_ < 0) { ui_.paragraph({r.x, y, r.w, r.y + r.h - y}, "Click a power to read what it does."); return; }
  const DefId id = picked_ >= 0 ? picks[size_t(picked_)].power : looked_;
  const nh::combat::PowerDef& plain = db.powers[id];
  const nh::combat::PowerDef p = picked_ >= 0 ? tweaked(db, picks[size_t(picked_)]) : plain;
  int level = 0;
  if (!plain.needs.empty()) level = std::max(0, hero_.build.sources[int(plain.needs[0].first)] - plain.needs[0].second);
  Rows rows;
  auto lines = [&](const std::string& s, Color c) { for (auto& l : Ui::wrap(s, int((r.w - 8) / 6))) rows.push_back({9, [this, l, c](Rect q) { ui_.text(q.x, q.y, l, c); }}); };
  lines(plain.name, ink::Gold);
  lines((plain.text.empty() ? "" : plain.text + "\n") + describe(db, p, float(level)), ink::Text);
  if (picked_ < 0) { lines("\nPress + beside it to take it and make it your own.", ink::Dim); ui_.column({r.x, y, r.w, r.y + r.h - y}, sideScroll_, rows); return; }
  rows.push_back({5, nullptr});
  rows.push_back({15, [this](Rect q) { auto& k = hero_.build.powers[size_t(picked_)]; ui_.field({q.x, q.y, q.w, 13}, "nickname", k.nickname, 24, "Your name for it"); }});
  const auto& hints = client_.looks().catalog().hints;
  auto tweak = [&](const char* label, const char* hint, int8_t PowerPick::*m, int least) {
    rows.push_back({13, [=, this, &hints](Rect q) {
      auto& k = hero_.build.powers[size_t(picked_)];
      if (ui_.hover({q.x, q.y, q.w - 54, q.h}) && hints.count(hint)) ui_.tip(hints.at(hint));
      k.*m = int8_t(k.*m + ui_.stepper(q, label, signedText(k.*m), k.*m > least, k.*m < 3));
    }});
  };
  tweak("Force", "force", &PowerPick::force, -2); tweak("Reach", "reach", &PowerPick::reach, -2); tweak("Spread", "spread", &PowerPick::spread, -2);
  tweak("Ease", "ease", &PowerPick::ease, -2); tweak("Tempo", "tempo", &PowerPick::tempo, -2); tweak("Impact", "impact", &PowerPick::impact, 0);
  rows.push_back({14, [this, &hints](Rect q) {
    auto& k = hero_.build.powers[size_t(picked_)];
    const int n = int(Element::Count) + 1, now = k.element == Element::Count ? 0 : int(k.element) + 1;
    if (ui_.hover({q.x, q.y, q.w * .4f, q.h}) && hints.count("element")) ui_.tip(hints.at("element"));
    if (const int hit = ui_.chooser(q, "Element", now ? titled(name(k.element)) : "As it is")) { const int to = (now + (hit < 0 ? -1 : 1) + n) % n; k.element = to ? Element(to - 1) : Element::Count; }
  }});
  rows.push_back({14, [this, &hints](Rect q) {
    const Nh& db = client_.combatData();
    auto& k = hero_.build.powers[size_t(picked_)];
    std::vector<DefId> may{kNone};
    for (size_t i = 0; i < db.statuses.size(); i++) { auto& s = db.statuses[DefId(i)]; if (!s.boon && !s.injury && !s.name.empty() && !(s.grants & (bit(Flag::Charmed) | bit(Flag::Helpless)))) may.push_back(DefId(i)); }
    const int n = int(may.size()), now = int(std::find(may.begin(), may.end(), k.rider) - may.begin()) % n;
    if (ui_.hover({q.x, q.y, q.w * .4f, q.h}) && hints.count("rider")) ui_.tip(hints.at("rider"));
    if (const int hit = ui_.chooser(q, "Adds", k.rider == kNone ? "Nothing" : db.statuses[k.rider].name)) k.rider = may[size_t((now + (hit < 0 ? -1 : 1) + n) % n)];
  }});
  ui_.column({r.x, y, r.w, r.y + r.h - y}, sideScroll_, rows);
}

void Creator::summary(Rect r) {
  const Nh& db = client_.combatData();
  const Build& b = hero_.build;
  float y = r.y;
  ui_.textIn({r.x, y, r.w, 9}, b.name.empty() ? "Nameless" : b.name, ink::Gold); y += 15;
  int stats = 0, sources = 0, traits = 0, gear = 0, powers = 0;
  for (int i = 0; i < kStatCount; i++) stats += statCost(Stat(i), b.stats[i]);
  for (int s : b.sources) sources += sourceCost(s);
  for (auto t : b.traits) traits += db.traits[t].cost;
  for (auto g : b.gear) gear += db.gear[g].cost;
  for (auto& k : b.powers) powers += pickCost(db, k);
  ui_.text(r.x, y, "Where the points went", ink::Dim); y += 12;
  const std::pair<const char*, int> parts[] = {{"Size", std::abs(b.size - 3) * 6}, {"Stats", stats}, {"Sources", sources}, {"Powers", powers}, {"Traits", traits}, {"Gear", gear}};
  for (auto& p : parts) {
    ui_.textIn({r.x, y, 50, 10}, p.first);
    ui_.rect({r.x + 52, y + 1, r.w - 76, 7}, ink::Field);
    ui_.rect({r.x + 52, y + 1, (r.w - 76) * clamp01(float(p.second) / float(std::max(b.budget, 1))), 7}, rgb(0x8a6c28));
    ui_.textIn({r.x + r.w - 22, y, 22, 10}, std::to_string(p.second), ink::Gold, 1);
    y += 11;
  }
  ui_.textIn({r.x, y, r.w, 10}, "Left", ink::Text); ui_.textIn({r.x, y, r.w, 10}, std::to_string(ledger_.budget - ledger_.spent), ledger_.spent > ledger_.budget ? ink::Bad : ink::Good, 1); y += 17;
  const int carried = int(b.traits.size() + b.gear.size());
  if (carried) { ui_.text(r.x, y, "Traits and gear", ink::Dim); y += 12; }
  const float stop = r.y + r.h - (ledger_.problems.empty() ? 0.f : 60.f);
  for (auto t : b.traits) if (y + 10 < stop) { ui_.textIn({r.x, y, r.w, 9}, db.traits[t].name, db.traits[t].cost < 0 ? ink::Good : ink::Text); y += 10; }
  for (auto g : b.gear) if (y + 10 < stop) { ui_.textIn({r.x, y, r.w, 9}, db.gear[g].name); y += 10; }
  y = std::max(y + 5, stop - 2);
  for (auto& p : ledger_.problems) { if (y + 9 > r.y + r.h) break; y += ui_.paragraph({r.x, y, r.w, r.y + r.h - y}, p, ink::Bad) + 2; }
}

}  // namespace neo
