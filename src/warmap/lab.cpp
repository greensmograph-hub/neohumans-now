// The lab's page: the jars, what can be made from them, and what is kept on a collar. Also where a neohuman
// who has just woken up gets a body and a file, from the same generator as the hero creator's dice.
// The rules are in src/campaign/lab.cpp.
#include <algorithm>
#include "warmap/warmap.h"

namespace neo {
namespace {
std::string num(float v) { char b[24]; std::snprintf(b, sizeof b, "%.0f", double(v)); return b; }
std::string nights(int n) { return std::to_string(n) + (n == 1 ? " night" : " nights"); }

// The dice are thrown until they come up with somebody who takes after what was spliced in.
Hero subjectHero(const Rulebook& rules, const CampaignRules& c, const Subject& x) {
  std::vector<int> wants;
  for (auto& id : x.samples) if (const Sample* s = c.sample(id)) for (int i = 0; i < int(nh::combat::Source::Count); i++) if (s->source == nh::combat::name(nh::combat::Source(i))) wants.push_back(i);
  Hero best;
  int most = -1;
  for (int k = 0; k < 300; k++) {
    Hero h = randomHero(rules, uint32_t(x.seed) + uint32_t(k) * 7919u, c.people_bench.budget, false);
    if (!check(rules, h).ok()) continue;
    int top = 0, score = 0;
    for (int i = 1; i < int(nh::combat::Source::Count); i++) if (h.build.sources[i] > h.build.sources[top]) top = i;
    for (size_t i = 0; i < wants.size(); i++) score += (h.build.sources[wants[i]] > 0) + (i == 0 && top == wants[i] ? 2 : 0);
    if (score > most) { most = score; best = std::move(h); }
    if (most >= int(wants.size()) + 2) break;
  }
  return best;
}
}  // namespace

void WarMap::stageLab() {
  c_.s.factions[kPlayer].house.wings = {"infirmary", "lab"};
  c_.s.done.insert(c_.s.done.end(), {"gene_reading", "growth_vats", "cold_storage", "control_collars"});
  c_.s.factions[kPlayer].funds = 200; c_.s.factions[kPlayer].sparks = 60;
  c_.s.samples = {"villain_cells", "wild_blood", "wild_blood", "fallen_shard", "hive_jelly"};
  mix_ = {"fallen_shard", "wild_blood"};
  if (const int home = c_.homeOf(kPlayer); home >= 0) c_.s.districts[size_t(home)].squads.push_back("lab_brute+collared");
}

void WarMap::hatch() {
  while (roster && c_.started() && !c_.s.subjects.empty() && c_.homeOf(kPlayer) >= 0 && c_.s.heroes.size() < size_t(c_.beds())) {
    const Rulebook rules{client_.combatData(), client_.looks().catalog()};
    Hero h = subjectHero(rules, c_.rules, c_.s.subjects[0]);
    h.build.lore = "Woke up in the laboratory of " + c_.side().us() + ".";
    std::string error;
    if (h.build.name.empty() || !roster->save(rules, h, error)) { say(error.empty() ? "The new neohuman could not be written down." : error, true); return; }
    const std::string id = enlist(rules, client_.unitDefs(), h, error);
    if (id.empty()) { say(error, true); return; }
    client_.looks().forget(id);
    HeroState x;
    x.unit = id; x.name = h.build.name;
    if (!c_.adopt(0, x)) return;
    recruits.push_back(id);
    c_.s.news.push_back({h.build.name + " has joined the team. You can change their name and clothes in the hero creator.", 1, c_.homeOf(kPlayer)});
    changed = true;
  }
}

void WarMap::lab(Rows& rows) {
  if (!c_.labStands()) { note(rows, "Build the Laboratory wing under Base first. It needs one other wing before it.", ink::Text, sheetW_); return; }
  const bool splice = c_.has("splice") > 0, vat = c_.has("vat") > 0, collar = c_.has("collar") > 0;
  if (!splice) note(rows, "Research Reading Genes under Projects to make neohumans.", ink::Gold, sheetW_);

  // What is in the jars. A click puts one in the mix, and another takes it out.
  std::vector<std::string> left = c_.s.samples;
  mix_.erase(std::remove_if(mix_.begin(), mix_.end(), [&](auto& id) { const auto i = std::find(left.begin(), left.end(), id); if (i == left.end()) return true; left.erase(i); return false; }), mix_.end());
  heading(rows, "Samples  " + std::to_string(c_.s.samples.size()) + " of " + std::to_string(c_.sampleRoom()));
  if (c_.s.samples.empty()) note(rows, "None yet. They come from battles you win and places you search.", ink::Dim, sheetW_);
  for (auto& x : c_.rules.samples) if (c_.sampleCount(x.id)) rows.push_back({14, [this, &x](Rect q) {
    const Rect b{q.x, q.y + 1, q.w, 12};
    const int in = int(std::count(mix_.begin(), mix_.end(), x.id)), have = c_.sampleCount(x.id);
    ui_.rect(b, in ? rgb(0x3c3422) : ui_.hover(b) ? ink::Hot : ink::Field);
    ui_.frame(b, in ? ink::Gold : ink::Edge);
    ui_.text(b.x + 4, b.y + 2, x.name + (have > 1 ? "  x" + std::to_string(have) : ""), ink::Text);
    ui_.textIn({b.x + b.w - 104, b.y + 1, 100, 9}, in ? "in the mix" : "risk " + std::to_string(x.risk), in ? ink::Gold : ink::Dim, 1);
    if (ui_.hover(b)) ui_.tip(x.text + " Leans towards " + x.source + " powers." + (x.grows.empty() ? "" : " Grows into " + c_.rules.troop(x.grows)->name + "."));
    if (!ui_.clicked(b)) return;
    if (in >= have || (in && int(mix_.size()) >= c_.mostInMix())) mix_.erase(std::remove(mix_.begin(), mix_.end(), x.id), mix_.end());
    else { if (int(mix_.size()) >= c_.mostInMix()) mix_.erase(mix_.begin()); mix_.push_back(x.id); }
    client_.audio().playUi("ui_select");
  }});

  if (c_.s.vat.left > 0) note(rows, std::string(c_.s.vat.creature ? "A creature" : "A neohuman") + " is in the vats: " + nights(c_.s.vat.left) + " to go.", ink::Gold, sheetW_);
  if (!c_.s.subjects.empty()) note(rows, "Somebody has woken up and waits for a free locker.", ink::Bad, sheetW_);

  if (splice) {
    heading(rows, "A neohuman");
    rows.push_back({15, [this](Rect q) {
      const Rect a{q.x, q.y + 1, q.w / 2 - 2, 12}, b{q.x + q.w / 2 + 2, q.y + 1, q.w / 2 - 2, 12};
      if (ui_.hover(a)) ui_.tip("Somebody who asked for it.");
      if (ui_.hover(b)) ui_.tip("Somebody who did not. 10% riskier, restless neighbors, and a step towards ruling by force.");
      if (ui_.button(a, "Volunteer", !forced_)) forced_ = false;
      if (ui_.button(b, "Prisoner", forced_)) forced_ = true;
    }});
    rows.push_back({19, [this](Rect q) {
      const Bench& bench = c_.rules.people_bench;
      const char* no = c_.whyNotBrew(mix_, false, forced_);
      const Rect b{q.x, q.y + 2, q.w, 15};
      if (ui_.hover(b)) ui_.tip(no ? words(no) : num(bench.funds) + " funds, " + num(bench.sparks) + " sparks, " + nights(bench.nights) + ". If it fails, they may only need a long rest, or they walk out as an enemy.");
      if (ui_.button(b, mix_.empty() ? "MAKE A NEOHUMAN" : "MAKE A NEOHUMAN, " + std::to_string(c_.stability(mix_, false, forced_)) + "% safe", false, !no) && c_.brew(mix_, false, forced_)) { mix_.clear(); say("The procedure has begun."); client_.audio().playUi("ui_power"); changed = true; }
    }});
  }
  if (vat) {
    heading(rows, "A creature");
    rows.push_back({19, [this](Rect q) {
      const Bench& bench = c_.rules.creature_bench;
      const Sample* x = mix_.size() == 1 ? c_.rules.sample(mix_[0]) : nullptr;
      const Troop* t = x && !x->grows.empty() ? c_.rules.troop(x->grows) : nullptr;
      const char* no = t ? c_.whyNotBrew(mix_, true, false) : "Pick one sample that something grows from.";
      const Rect b{q.x, q.y + 2, q.w, 15};
      if (ui_.hover(b)) ui_.tip(no ? words(no) : num(bench.funds) + " funds, " + num(bench.sparks) + " sparks, " + nights(bench.nights) + ". It comes out collared. A bad batch breaks the tank.");
      if (ui_.button(b, t ? "GROW " + t->name + ", " + std::to_string(c_.stability(mix_, true, false)) + "% safe" : "GROW A CREATURE", false, !no) && c_.brew(mix_, true, false)) { mix_.clear(); say("Something is growing."); client_.audio().playUi("ui_power"); changed = true; }
    }});
  }

  heading(rows, "On a collar");
  if (!collar) note(rows, "Research Control Collars to take creatures and giants alive.", ink::Dim, sheetW_);
  int kept = 0;
  for (size_t i = 0; i < c_.s.districts.size(); i++) if (c_.s.districts[i].owner == kPlayer) for (auto& q : c_.s.districts[i].squads) if (Campaign::collared(q)) if (const Troop* t = c_.rules.troop(q)) {
    kept++;
    const std::string name = q.substr(0, q.find('+'));
    rows.push_back({11, [this, t, name, i](Rect r) {
      const Troop* base = c_.rules.troop(name);
      ui_.text(r.x, r.y + 1, base ? base->name : t->name, ink::Text);
      ui_.textIn({r.x + r.w - 140, r.y, 136, 9}, c_.rules.districts[i].name, ink::Dim, 1);
      if (ui_.hover(r)) ui_.tip("It marches and fights like any squad. Now and then one slips its collar; Containment makes that rare.");
    }});
  }
  if (collar && !kept) note(rows, "Nothing yet. Beaten creatures are sometimes taken alive.", ink::Dim, sheetW_);
  if (collar) rows.push_back({19, [this](Rect q) {
    const char* no = c_.whyNotHunt();
    const Rect b{q.x, q.y + 2, q.w, 15};
    if (ui_.hover(b)) ui_.tip(no ? words(no) : "Find something very big. Send heroes to it within three nights and beat it, and it is yours.");
    if (ui_.button(b, "TRACK A GIANT, " + num(kHuntCost) + " sparks", false, !no) && c_.hunt()) { say("Found one. Send heroes, under Operations."); client_.audio().playUi("ui_power"); changed = true; }
  }});
}

}  // namespace neo
