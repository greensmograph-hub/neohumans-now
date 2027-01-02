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
  const bool splice = c_.has("splice") > 0, vat = c_.has("vat") > 0, collar = c_.has("collar") > 0;
  // A line that only says something, with the rest in the box under the list.
  auto line = [&](const std::string& name, const std::string& value, Color c, const std::string& text) { rows.push_back({13, [this, name, value, c, text](Rect q) { item(q, name, value, c, ink::Dim, text, false); }}); };

  // What is in the jars. A click puts one in the mix, and another takes it out.
  std::vector<std::string> left = c_.s.samples;
  mix_.erase(std::remove_if(mix_.begin(), mix_.end(), [&](auto& id) { const auto i = std::find(left.begin(), left.end(), id); if (i == left.end()) return true; left.erase(i); return false; }), mix_.end());
  heading(rows, "Samples");
  if (c_.s.samples.empty()) line("None yet", "", ink::Dim, "They come from battles you win and places you search.");
  for (auto& x : c_.rules.samples) if (c_.sampleCount(x.id)) rows.push_back({13, [this, &x](Rect q) {
    const int in = int(std::count(mix_.begin(), mix_.end(), x.id)), have = c_.sampleCount(x.id);
    const std::string text = x.text + " Leans towards " + x.source + " powers." + (x.grows.empty() ? "" : " Grows into " + c_.rules.troop(x.grows)->name + ".");
    if (!item(q, x.name + (have > 1 ? "  x" + std::to_string(have) : ""), in ? "in the mix" : "risk " + std::to_string(x.risk), ink::Text, in ? ink::Gold : ink::Dim, text, true, in > 0)) return;
    if (in >= have || (in && int(mix_.size()) >= c_.mostInMix())) mix_.erase(std::remove(mix_.begin(), mix_.end(), x.id), mix_.end());
    else { if (int(mix_.size()) >= c_.mostInMix()) mix_.erase(mix_.begin()); mix_.push_back(x.id); }
    client_.audio().playUi("ui_select");
  }});
  if (!c_.s.subjects.empty()) line("Somebody has woken up", "no locker", ink::Bad, "They join as soon as there is a free locker.");

  heading(rows, "A neohuman");
  if (!splice) line("Make a neohuman", "needs research", ink::Dim, "Research Reading Genes under Projects.");
  else {
    rows.push_back({15, [this](Rect q) {
      const Rect a{q.x, q.y + 1, q.w / 2 - 2, 12}, b{q.x + q.w / 2 + 2, q.y + 1, q.w / 2 - 2, 12};
      about(a, "Volunteer", "Somebody who asked for it.");
      about(b, "Prisoner", "Somebody who did not. 10% riskier, restless neighbors, and a step towards ruling by force.");
      if (ui_.button(a, "Volunteer", !forced_)) forced_ = false;
      if (ui_.button(b, "Prisoner", forced_)) forced_ = true;
    }});
    rows.push_back({17, [this](Rect q) {
      const Bench& bench = c_.rules.people_bench;
      const char* no = c_.whyNotBrew(mix_, false, forced_);
      const std::string price = num(bench.funds) + " funds, " + num(bench.sparks) + " sparks, " + nights(bench.nights) + ".";
      if (item(q, "Make a neohuman", mix_.empty() ? price : std::to_string(c_.stability(mix_, false, forced_)) + "% safe", no ? ink::Dim : ink::Text, ink::Gold, (no ? words(no) + std::string(" ") : "") + price + " If it fails, they may only need a long rest, or they walk out as an enemy.", !no) && c_.brew(mix_, false, forced_)) { mix_.clear(); say("The procedure has begun."); client_.audio().playUi("ui_power"); changed = true; }
    }});
  }

  heading(rows, "A creature");
  if (!vat) line("Grow a creature", "needs research", ink::Dim, "Research Growth Vats under Projects.");
  else rows.push_back({17, [this](Rect q) {
    const Bench& bench = c_.rules.creature_bench;
    const Sample* x = mix_.size() == 1 ? c_.rules.sample(mix_[0]) : nullptr;
    const Troop* t = x && !x->grows.empty() ? c_.rules.troop(x->grows) : nullptr;
    const char* no = t ? c_.whyNotBrew(mix_, true, false) : "Pick one sample that something grows from.";
    const std::string price = num(bench.funds) + " funds, " + num(bench.sparks) + " sparks, " + nights(bench.nights) + ".";
    if (item(q, t ? "Grow " + t->name : "Grow a creature", t ? std::to_string(c_.stability(mix_, true, false)) + "% safe" : price, no ? ink::Dim : ink::Text, ink::Gold, (no ? words(no) + std::string(" ") : "") + price + " It comes out collared. A bad batch breaks the tank.", !no) && c_.brew(mix_, true, false)) { mix_.clear(); say("Something is growing."); client_.audio().playUi("ui_power"); changed = true; }
  }});

  heading(rows, "On a collar");
  if (!collar) { line("Take creatures alive", "needs research", ink::Dim, "Research Control Collars under Projects."); return; }
  int kept = 0;
  for (size_t i = 0; i < c_.s.districts.size(); i++) if (c_.s.districts[i].owner == kPlayer) for (auto& q : c_.s.districts[i].squads) if (Campaign::collared(q)) if (const Troop* t = c_.rules.troop(q.substr(0, q.find('+')))) {
    kept++;
    line(t->name, c_.rules.districts[i].name, ink::Text, "It marches and fights like any squad. Now and then one slips its collar; Containment makes that rare.");
  }
  if (!kept) line("Nothing yet", "", ink::Dim, "Beaten creatures are sometimes taken alive.");
  rows.push_back({17, [this](Rect q) {
    const char* no = c_.whyNotHunt();
    if (item(q, "Track a giant", num(kHuntCost) + " sparks", no ? ink::Dim : ink::Text, ink::Gold, no ? words(no) : "Find something very big. Send heroes to it within three nights and beat it, and it is yours.", !no) && c_.hunt()) { say("Found one. Send heroes, under Operations."); client_.audio().playUi("ui_power"); changed = true; }
  }});
}

}  // namespace neo
