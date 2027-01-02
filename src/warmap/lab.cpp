// The lab's page: the jars along the top, the mix under them, and a branch to each thing it can become. Also where a neohuman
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
// A colour and a picture for each source of powers, so a jar is known at a glance.
struct Jar { const char* source; const char* icon; Color color; };
const Jar& jarOf(const std::string& source) {
  static const Jar kinds[] = {{"psyche", "eye", rgb(0xd878f0)}, {"cosmos", "star", rgb(0x8890ff)}, {"wild", "paw", rgb(0x70d850)}, {"blood", "drop", rgb(0xf05060)},
                               {"machine", "chip", rgb(0x70d8e0)}, {"tide", "wave", rgb(0x4898f0)}, {"beacon", "crystal", rgb(0xf8d848)}, {"", "spark", rgb(0xb0b8c0)}};
  for (const Jar& k : kinds) if (source == k.source) return k;
  return kinds[std::size(kinds) - 1];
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

void WarMap::lab(Rect r) {
  const bool splice = c_.has("splice") > 0, vat = c_.has("vat") > 0, collar = c_.has("collar") > 0;
  const Color kPeople = rgb(0xf0c030), kBeast = rgb(0x58d870), kCage = rgb(0xf06048), off = rgb(0x4a545a), hole = rgb(0x121a20);
  const float mid = r.x + r.w / 2;

  // What is in the jars. A click puts one in the mix, and another takes it out.
  std::vector<std::string> left = c_.s.samples;
  mix_.erase(std::remove_if(mix_.begin(), mix_.end(), [&](auto& id) { const auto i = std::find(left.begin(), left.end(), id); if (i == left.end()) return true; left.erase(i); return false; }), mix_.end());

  // The jars across the top, and from every one in the mix a line in its own colour down to the middle.
  const int kinds = std::max(1, int(c_.rules.samples.size())), slots = c_.mostInMix();
  const float each = r.w / float(kinds), jarY = r.y + 17, hubY = r.y + 90, hubW = float(slots) * 22 + 8;
  auto jarX = [&](int i) { return r.x + each * (float(i) + .5f); };
  auto slotX = [&](int i) { return mid + (float(i) - float(slots - 1) / 2) * 22; };
  for (int i = 0; i < int(c_.rules.samples.size()); i++) {
    const Sample& x = c_.rules.samples[size_t(i)];
    for (size_t k = 0; k < mix_.size(); k++) if (mix_[k] == x.id) ui_.line({jarX(i), jarY + 14}, {slotX(int(k)), hubY - 12}, 3, jarOf(x.source).color);
  }
  for (int i = 0; i < int(c_.rules.samples.size()); i++) {
    const Sample& x = c_.rules.samples[size_t(i)];
    const Jar& look = jarOf(x.source);
    const int in = int(std::count(mix_.begin(), mix_.end(), x.id)), have = c_.sampleCount(x.id);
    const Vec2 at{jarX(i), jarY};
    const Rect hit{at.x - each / 2 + 1, at.y - 16, each - 2, 49};
    const bool over = ui_.hover(hit);
    if (in) ui_.disc(at, 18, rgb(0xffffff));
    ui_.disc(at, over && have ? 17 : 15, have ? look.color : off);
    ui_.disc(at, 13, in ? look.color : hole);
    ui_.icon(look.icon, at.x, at.y, in ? hole : have ? look.color : off, 2);
    if (have > 1) { ui_.disc({at.x + 13, at.y - 10}, 7, rgb(0xffffff)); ui_.textIn({at.x + 6, at.y - 17, 14, 14}, std::to_string(have), hole, 0); }
    const auto lines = Ui::wrap(x.name, std::max(7, int(each / 6)));
    for (size_t k = 0; k < std::min<size_t>(lines.size(), 2); k++) { const float w = float(lines[k].size()) * 6; ui_.rect({at.x - w / 2 - 1, at.y + 18 + float(k) * 8, w + 2, 9}, rgb(0x10161a, 235)); ui_.text(at.x - w / 2, at.y + 19 + float(k) * 8, lines[k], in ? look.color : have ? ink::Text : ink::Dim); }
    about(hit, x.name, words(x.text + " Leans towards " + x.source + " powers." + (x.grows.empty() ? "" : " Grows into " + c_.rules.troop(x.grows)->name + ".")) + " Risk " + std::to_string(x.risk) + "." + (have ? " You have " + std::to_string(have) + ". Click to put it in the mix." : " None in the jars."));
    if (!have || !ui_.clicked(hit)) continue;
    if (in >= have || (in && int(mix_.size()) >= slots)) mix_.erase(std::remove(mix_.begin(), mix_.end(), x.id), mix_.end());
    else { if (int(mix_.size()) >= slots) mix_.erase(mix_.begin()); mix_.push_back(x.id); }
    client_.audio().playUi("ui_select");
  }

  // Three branches out of the mix: a neohuman, a creature, and what is kept on a collar.
  const float w3 = r.w / 3, nodeY = r.y + 138;
  const float cx[3] = {r.x + w3 * .5f, mid, r.x + w3 * 2.5f};
  const Color branch[3] = {splice ? kPeople : off, vat ? kBeast : off, collar ? kCage : off};
  for (int i = 0; i < 2; i++) ui_.line({mid + float(i - 1) * hubW / 3, hubY + 10}, {cx[i], nodeY - 16}, mix_.empty() ? 1.5f : 3, branch[i]);
  ui_.rect({mid - hubW / 2, hubY - 13, hubW, 26}, rgb(0x1e272c));
  ui_.frame({mid - hubW / 2, hubY - 13, hubW, 26}, mix_.empty() ? ink::Edge : rgb(0xffffff));
  ui_.text(mid + hubW / 2 + 5, hubY - 3, "THE MIX", ink::Dim);
  for (int i = 0; i < slots; i++) {
    const Vec2 at{slotX(i), hubY};
    ui_.disc(at, 9, off);
    ui_.disc(at, 7.5f, hole);
    if (i < int(mix_.size())) if (const Sample* x = c_.rules.sample(mix_[size_t(i)])) { const Jar& look = jarOf(x->source); ui_.disc(at, 8, look.color); ui_.icon(look.icon, at.x, at.y, hole); }
  }

  // A round button for each outcome, with its chance round the rim.
  auto node = [&](int i, const char* title, const char* icon, bool open, int safe, const std::string& text) {
    const Vec2 at{cx[i], nodeY};
    const Rect hit{at.x - 20, at.y - 20, 40, 40};
    const bool over = ui_.hover(hit);
    const Color c = branch[i];
    ui_.disc(at, over && open ? 21 : 19, mix(c, rgb(0x10161a), .6f));
    if (safe > 0) ui_.ring(at, over && open ? 21 : 19, 3, safe > 70 ? ink::Good : safe > 45 ? ink::Gold : ink::Bad, float(safe) / 100);
    ui_.disc(at, 15, open ? c : hole);
    ui_.icon(open ? icon : "lock", at.x, at.y, open ? hole : ink::Dim, 2);
    const float tw = float(std::string(title).size()) * 6;
    ui_.text(at.x - tw / 2, at.y + 23, title, c);
    if (safe > 0) ui_.text(at.x + 25, at.y - 4, std::to_string(safe) + "% safe", safe > 70 ? ink::Good : safe > 45 ? ink::Gold : ink::Bad);
    about(hit, title, text);
    return open && ui_.clicked(hit);
  };
  // Funds, sparks and nights, as pictures and numbers, in the middle of a column.
  auto price = [&](int i, float funds, float sparks, int time) {
    const std::string a = num(funds), b = num(sparks), n = nights(time);
    float x = cx[i] - (float(a.size() + b.size() + n.size()) * 6 + 58) / 2;
    const float y = nodeY + 38;
    auto part = [&](const char* icon, const std::string& s, Color c) { ui_.icon(icon, x + 4.5f, y + 3.5f, c); ui_.text(x + 12, y, s, c); x += float(s.size()) * 6 + 20; };
    part("coin", a, c_.s.factions[kPlayer].funds >= funds ? ink::Gold : ink::Bad);
    part("spark", b, c_.s.factions[kPlayer].sparks >= sparks ? rgb(0x90e0ff) : ink::Bad);
    part("moon", n, ink::Dim);
  };
  auto action = [&](int i, const std::string& label, bool can, Color c, float y) {
    const Rect b{cx[i] - 65, y, 130, 15};
    ui_.rect(b, can ? ui_.hover(b) ? mix(c, rgb(0xffffff), .25f) : c : rgb(0x1e272c));
    ui_.frame(b, can ? c : ink::Edge);
    ui_.textIn(b, label, can ? hole : ink::Dim, 0);
    return b;
  };

  {   // a neohuman
    const Bench& bench = c_.rules.people_bench;
    const char* no = splice ? c_.whyNotBrew(mix_, false, forced_) : "Research Reading Genes first.";
    const std::string text = (no ? words(no) + std::string(" ") : "") + "Splices the mix into a person. If it fails, they may only need a long rest, or they walk out as an enemy.";
    bool go = node(0, "NEOHUMAN", "dna", splice, splice && !mix_.empty() ? c_.stability(mix_, false, forced_) : 0, text);
    if (splice) {
      price(0, bench.funds, bench.sparks, bench.nights);
      const Rect a{cx[0] - 65, nodeY + 50, 63, 13}, b{cx[0] + 2, nodeY + 50, 63, 13};
      about(a, "Volunteer", "Somebody who asked for it.");
      about(b, "Prisoner", "Somebody who did not. 10% riskier, restless neighbors, and a step towards ruling by force.");
      if (ui_.button(a, "Volunteer", !forced_)) forced_ = false;
      if (ui_.button(b, "Prisoner", forced_)) forced_ = true;
      const Rect m = action(0, no && mix_.empty() ? "Pick samples" : "Make neohuman", !no, kPeople, nodeY + 67);
      about(m, "Make a neohuman", text);
      go |= !no && ui_.clicked(m);
    } else ui_.textIn({cx[0] - 100, nodeY + 38, 200, 9}, "Research Reading Genes", ink::Dim, 0);
    if (go && !no && c_.brew(mix_, false, forced_)) { mix_.clear(); say("The procedure has begun."); client_.audio().playUi("ui_power"); changed = true; }
  }
  {   // a creature
    const Bench& bench = c_.rules.creature_bench;
    const Sample* x = mix_.size() == 1 ? c_.rules.sample(mix_[0]) : nullptr;
    const Troop* t = x && !x->grows.empty() ? c_.rules.troop(x->grows) : nullptr;
    const char* no = !vat ? "Research Growth Vats first." : t ? c_.whyNotBrew(mix_, true, false) : "Pick one sample that something grows from.";
    const std::string text = (no ? words(no) + std::string(" ") : "") + "Grows a squad from one sample. It comes out collared. A bad batch breaks the tank.";
    bool go = node(1, "CREATURE", "paw", vat, vat && t ? c_.stability(mix_, true, false) : 0, text);
    if (vat) {
      price(1, bench.funds, bench.sparks, bench.nights);
      const Rect m = action(1, t ? "Grow " + t->name : "Pick one sample", !no, kBeast, nodeY + 67);
      about(m, "Grow a creature", text);
      go |= !no && ui_.clicked(m);
    } else ui_.textIn({cx[1] - 100, nodeY + 38, 200, 9}, "Research Growth Vats", ink::Dim, 0);
    if (go && !no && c_.brew(mix_, true, false)) { mix_.clear(); say("Something is growing."); client_.audio().playUi("ui_power"); changed = true; }
  }
  {   // on a collar
    const char* no = !collar ? "Research Control Collars first." : c_.whyNotHunt();
    const std::string text = (no ? words(no) + std::string(" ") : "") + "Find something very big. Send heroes to it within three nights and beat it, and it is yours. Beaten creatures are sometimes taken alive too.";
    bool go = node(2, "ON A COLLAR", "collar", collar, 0, text);
    if (collar) {
      const std::string cost = num(kHuntCost) + " sparks";
      ui_.textIn({cx[2] - 100, nodeY + 38, 200, 9}, cost, c_.s.factions[kPlayer].sparks >= kHuntCost ? rgb(0x90e0ff) : ink::Bad, 0);
      const Rect m = action(2, "Track a giant", !no, kCage, nodeY + 50);
      about(m, "Track a giant", text);
      go |= !no && ui_.clicked(m);
      float y = nodeY + 70;
      int more = 0;
      for (size_t i = 0; i < c_.s.districts.size(); i++) if (c_.s.districts[i].owner == kPlayer) for (auto& q : c_.s.districts[i].squads) if (Campaign::collared(q)) if (const Troop* t = c_.rules.troop(q.substr(0, q.find('+')))) {
        if (y > nodeY + 80) { more++; continue; }
        const Rect line{cx[2] - 80, y, 160, 9};
        ui_.textIn(line, t->name, kCage, 0);
        about(line, t->name, "Kept in " + c_.rules.districts[i].name + ". It marches and fights like any squad. Now and then one slips its collar; Containment makes that rare.");
        y += 9;
      }
      if (more) ui_.textIn({cx[2] - 80, y, 160, 9}, "and " + std::to_string(more) + " more", ink::Dim, 0);
    } else ui_.textIn({cx[2] - 100, nodeY + 38, 200, 9}, "Research Control Collars", ink::Dim, 0);
    if (go && !no && c_.hunt()) { say("Found one. Send heroes, under Operations."); client_.audio().playUi("ui_power"); changed = true; }
  }
}

}  // namespace neo
