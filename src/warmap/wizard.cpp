// A new campaign, one question a page: how big, what about, who the player's side is, who goes, and how hard.
// Every page has an answer already, so it can begin from any of them.
#include <algorithm>
#include "client/catalog.h"
#include "warmap/warmap.h"

namespace neo {
namespace {
const char* const kSteps[] = {"Size", "Story", "Your side", "Team", "Difficulty"};
constexpr int kLast = int(std::size(kSteps)) - 1;
constexpr size_t kStarters = 4;   // what the odds are made for
const Color kColors[] = {rgb(0x3a86e0), rgb(0x38b8b0), rgb(0x58b048), rgb(0xe0b030), rgb(0xe07830), rgb(0xd04848), rgb(0xd868a8), rgb(0x8a68d8), rgb(0xd8dce0), rgb(0x8a7860)};
struct Creed { Path path; const char* name; const char* text; };
const Creed kCreeds[] = {
    {Path::None, "Open", "No creed. What you build and decide says who you are, and you find out as you go."},
    {Path::Future, "The future", "Machines, medicine and light for everybody. Costly, and some will call you reckless."},
    {Path::Kin, "Our own", "Neohumans first: shelter, schools and closed doors. Everybody else notices who is not on the list."},
    {Path::Rule, "Order", "Watch posts, curfews and a firm hand. It works, and it can end with you as the villain."}};
}  // namespace

void WarMap::beginning(Rect r) {
  ui_.panel(r);
  const float x = r.x + 10, w = r.w - 20;
  const CampaignRules& c = scales_[pick_];
  const Preset& about = c.presets[preset_];
  ui_.textIn({x, r.y + 7, w, 10}, "NEW CAMPAIGN", ink::Gold, 0);
  float spare = w + 4, tx = x;
  for (auto* t : kSteps) spare -= float(std::string(t).size()) * 6 + 4;
  for (int i = 0; i <= kLast; i++) {
    const float tab = float(std::string(kSteps[i]).size()) * 6 + spare / float(kLast + 1);
    if (ui_.button({tx, r.y + 20, tab, 14}, kSteps[i], step_ == i)) { step_ = i; pageScroll_ = 0; }
    tx += tab + 4;
  }
  float y = r.y + 42;
  const Rect foot{x, r.y + r.h - 24, w, 17};
  // A choice: its name, and what it means under it.
  std::string told;   // about the choice under the mouse, or else the one taken
  bool pointed = false;
  auto card = [&](const std::string& name, const std::string& facts, const std::string& text, bool on) {
    const Rect b{x, y, w, 17};
    ui_.rect(b, on ? rgb(0x3c3422) : ui_.hover(b) ? ink::Hot : ink::Field); ui_.frame(b, on ? ink::Gold : ink::Edge);
    const float fw = float(facts.size()) * 6;
    ui_.textIn({b.x + 6, b.y, w - fw - 18, b.h}, name, on ? ink::Gold : ink::Text);
    if (!facts.empty()) ui_.textIn({b.x + w - fw - 6, b.y, fw, b.h}, facts, ink::Dim, 1);
    if (ui_.hover(b)) { told = text; pointed = true; } else if (on && !pointed) told = text;
    y += b.h + 4;
    return ui_.clicked(b);
  };
  auto explain = [&] { y += 3; ui_.rect({x, y, w, .5f}, ink::Edge); ui_.paragraph({x, y + 6, w, foot.y - y - 22}, told, ink::Text); };
  switch (step_) {
    case 0:
      y += ui_.paragraph({x, y, w, 0}, "How big is it? Bigger is harder.", ink::Dim) + 6;
      for (size_t i = 0; i < scales_.size(); i++) if (const CampaignRules& k = scales_[i]; card(k.scale + ": " + k.name, std::to_string(k.districts.size()) + " " + k.places, k.blurb + " Room for " + std::to_string(k.mostHeroes) + " heroes.", pick_ == i)) { pick_ = i; if (!going()) show(i); }
      explain();
      break;
    case 1:
      y += ui_.paragraph({x, y, w, 0}, "What is it about?", ink::Dim) + 6;
      for (size_t i = 0; i < c.presets.size(); i++) if (card(c.presets[i].name, "", c.words(c.presets[i].text), preset_ == i)) preset_ = i;
      explain();
      break;
    case 2: {
      ui_.textIn({x, y, 70, 13}, "Name", ink::Dim);
      ui_.field({x + 74, y, w - 74 - 62, 13}, "side_name", side_.name, Side::kLongest, "The Beacon Institute");
      if (ui_.hover({x + w - 58, y, 58, 13})) ui_.tip("Another suggestion.");
      if (ui_.button({x + w - 58, y, 58, 13}, "Suggest")) { Writer names(c.book, hash2(int(time_ * 1000), int(++seedRoll_), 5)); if (const DataBlock* all = names.block("words", "side")) side_.name = names.choice(all->str("list")); }
      y += 18;
      ui_.textIn({x, y, 70, 13}, "Home", ink::Dim);
      ui_.field({x + 74, y, w - 74, 13}, "side_base", side_.base, Side::kLongest, "Beacon House");
      y += 18;
      ui_.textIn({x, y, 70, 13}, "Color", ink::Dim);
      for (size_t i = 0; i < std::size(kColors); i++) if (ui_.swatch({x + 74 + float(i) * 22, y, 19, 13}, kColors[i], colorText(side_.color) == colorText(kColors[i]))) side_.color = kColors[i];
      y += 21;
      ui_.text(x, y, "What do you believe in?", ink::Dim);
      y += 12;
      const float bw = (w - 12) / 4;
      for (size_t i = 0; i < std::size(kCreeds); i++) {
        if (ui_.button({x + float(i) * (bw + 4), y, bw, 17}, kCreeds[i].name, belief_ == kCreeds[i].path)) belief_ = kCreeds[i].path;
        if (belief_ == kCreeds[i].path) ui_.paragraph({x, y + 24, w, 0}, kCreeds[i].text, ink::Text);
      }
      ui_.paragraph({x, y + 58, w, 0}, "You can change course later.", ink::Dim);
      break;
    }
    case 3: {
      const float lw = (w - 4 * float(c.ways.size())) / float(c.ways.size() + 1);
      auto led = [&](size_t i, const std::string& id, const std::string& name) { if (ui_.button({x + float(i) * (lw + 4), y, lw, 17}, name, lead == id)) { lead = id; pageScroll_ = 0; } };
      led(0, "", "Heroes");
      for (size_t i = 0; i < c.ways.size(); i++) led(i + 1, c.ways[i].id, c.ways[i].name);
      y += 23;
      if (const Way* army = c.way(lead); army && !army->heroes) { ui_.paragraph({x, y, w, 0}, army->text, ink::Text); break; }
      std::vector<std::string> all;
      for (auto* from : {&team, &recruits}) for (auto& id : *from) if (client_.unitDefs().find(id) && std::find(all.begin(), all.end(), id) == all.end()) all.push_back(id);
      const size_t most = std::max(kStarters, std::min(team.size(), size_t(c.mostHeroes)));
      y += ui_.paragraph({x, y, w, 0}, "Who starts? " + std::to_string(team.size()) + " of " + std::to_string(most) + " picked. More can join later.", ink::Dim) + 5;
      std::stable_sort(all.begin(), all.end());   // so that nobody jumps about when picked
      Rows rows;
      for (size_t i = 0; i < all.size(); i += 2) rows.push_back({27, [this, all, i, most](Rect q) {
        for (size_t k = i; k < std::min(all.size(), i + 2); k++) {
          const UnitDef* d = client_.unitDefs().find(all[k]);
          const Rect b{q.x + float(k - i) * (q.w / 2 + 1), q.y, q.w / 2 - 1, 25};
          const auto in = std::find(team.begin(), team.end(), all[k]);
          const bool on = in != team.end(), can = on || team.size() < most;
          ui_.rect(b, on ? rgb(0x3c3422) : can && ui_.hover(b) ? ink::Hot : ink::Field); ui_.frame(b, on ? ink::Gold : ink::Edge);
          face(all[k], b.x + 2, b.y + 2, 21);
          ui_.textIn({b.x + 27, b.y + 3, b.w - 30, 9}, d->name, can ? ink::Text : ink::Dim);
          ui_.textIn({b.x + 27, b.y + 13, b.w - 30, 9}, "Level " + std::to_string(levelOf(client_.record.of(all[k]))), ink::Dim);
          if (ui_.hover(b)) ui_.tip(d->name + (d->role.empty() ? "" : ", " + d->role) + (can ? "" : ". Leave somebody out first."));
          if (can && ui_.clicked(b)) { if (on) team.erase(in); else team.push_back(all[k]); return; }
        }
      }});
      ui_.column({x, y, w, foot.y - y - 18}, pageScroll_, rows);
      break;
    }
    default: {
      static const char* const names[] = {"Calm", "Tense", "Grim"};
      static const char* const texts[] = {"Rivals start poor and think twice. To learn how it works.", "As it is meant to be.", "They are rich and hard, and come for you early."};
      for (int i = 0; i < 3; i++) if (card(names[i], "", texts[i], daring_ == i)) daring_ = i;
      y += ui_.paragraph({x, y + 2, w, 0}, told, ink::Text) + 5;
      y += 3;
      const int least = std::max({2, about.rivals, about.chains >= 0 ? about.chains : c.chains}), most = int(c.factions.size()) - 1;
      rivals_ = std::clamp(rivals_, least, most);
      if (const int hit = ui_.stepper({x, y, w, 14}, "Other factions", std::to_string(rivals_), rivals_ > least, rivals_ < most)) rivals_ += hit;
      y += 22;
      Side as = side_;
      as.tidy();
      const Way* army = c.way(lead);
      const std::string who = army && !army->heroes ? "led by " + std::to_string(army->squads.size()) + " squads and no heroes." : std::to_string(team.size()) + (team.size() == 1 ? " hero." : " heroes.");
      ui_.rect({x, y + 1, 7, 7}, as.color);
      y += ui_.paragraph({x + 12, y, w - 12, 0}, as.name + ", at " + as.base + ". " + c.scale + ", " + about.name + ", " + who, ink::Text);
      break;
    }
  }
  if (going()) ui_.textIn({x, foot.y - 13, w, 9}, "This replaces the campaign you have going.", ink::Bad, 1);
  if (step_ > 0) { if (ui_.button({x, foot.y, 60, 17}, "< Back")) { step_--; pageScroll_ = 0; } }
  else if (going() && ui_.button({x, foot.y, 60, 17}, "Go back")) { sheet_ = Sheet::None; return; }
  if (step_ < kLast && ui_.button({x + w - 64, foot.y, 64, 17}, "Next >", true)) { step_++; pageScroll_ = 0; }
  const Rect now = step_ < kLast ? Rect{x + w / 2 - 50, foot.y, 100, 17} : Rect{x + w - 110, foot.y, 110, 17};
  if (step_ < kLast && ui_.hover(now)) ui_.tip("Leave the rest as it is, and begin.");
  if (ui_.button(now, step_ < kLast ? "Start now" : "OPEN ISSUE #1", step_ == kLast)) {
    side_.tidy();
    begin(1 + hash2(int(time_ * 1000), int(++seedRoll_), 99) % 1000000u, rivals_, daring_);
    if (belief_ != Path::None) c_.found(belief_);
  }
}

}  // namespace neo
