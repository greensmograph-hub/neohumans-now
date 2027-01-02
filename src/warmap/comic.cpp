// The story on the map: each issue of the comic as a page, and who answers to whom as far as anybody knows.
#include <cmath>
#include "warmap/warmap.h"

namespace neo {
namespace {
const Color kPaper = rgb(0xefe3c2), kCaption = rgb(0xf6dc7c), kInk = rgb(0x1a1614), kRed = rgb(0xb8281e);
std::string caps(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = char(c - 32); return s; }
constexpr float kBoxEvery = .45f;   // seconds between one caption and the next
}  // namespace

// What came out since the player last looked, and then the news.
void WarMap::morning() {
  scroll_ = 0;
  if (c_.s.read < int(c_.s.issues.size())) { page(c_.s.read); return; }
  sheet_ = c_.s.phase == Phase::Orders ? Sheet::News : Sheet::None;
}
void WarMap::page(int n) { issue_ = n; issueAge_ = 0; sheet_ = Sheet::Comic; }
void WarMap::turnPage() {
  if (issueAge_ < kBoxEvery * 5) { issueAge_ = 99; return; }   // the rest of this one first
  const bool fresh = issue_ >= c_.s.read;
  if (fresh) { c_.s.read = issue_ + 1; changed = true; }
  if (issue_ + 1 < int(c_.s.issues.size())) { page(issue_ + 1); return; }
  sheet_ = fresh && c_.s.phase == Phase::Orders && !guiding_ ? Sheet::News : Sheet::None;
}

void WarMap::comic(Rect r) {
  if (issue_ < 0 || issue_ >= int(c_.s.issues.size())) { sheet_ = Sheet::None; return; }
  const ComicIssue x = c_.s.issues[size_t(issue_)];
  const float cover = 82, w = r.w - 16;
  // How tall: the title beside the picture, then the captions.
  const auto title = Ui::wrap(x.what.title, int((w - cover - 8) / 12));
  const float beside = w - cover - 8;
  std::vector<std::vector<std::string>> boxes;
  for (size_t i = 0; i < x.what.text.size(); i++) boxes.push_back(Ui::wrap(x.what.text[i], int(((i ? w - 18 : beside) - 10) / 6)));
  const float under = 22 + float(title.size()) * 18 + 4, first = boxes.empty() ? 0 : 9 * float(boxes[0].size()) + 8;
  float all = std::max(22 + cover + 6, under + first + 6);
  const float rest = all;
  for (size_t i = 1; i < boxes.size(); i++) all += 9 * float(boxes[i].size()) + 12;
  r.h = std::min(r.h, all + 24);
  ui_.panel(r);
  ui_.rect(r.inset(3), kPaper);
  ui_.rect({r.x + 3, r.y + 3, r.w - 6, 14}, kRed);
  ui_.text(r.x + 9, r.y + 6, caps(c_.nameOf(kPlayer)), rgb(0xffe9a0));
  ui_.textIn({r.x + 8, r.y + 5, w, 9}, "#" + std::to_string(x.number) + ", night " + std::to_string(x.night), rgb(0xffe9a0), 1);

  // The picture: a face in front of printed dots.
  const Rect pic{r.x + 8, r.y + 22, cover, cover};
  const UnitDef* who = client_.unitDefs().find(x.what.face);
  const Color back = who ? mix(who->look.color("accent", kRed), rgb(0x203040), .35f) : rgb(0x304050);
  ui_.rect(pic, back);
  for (int a = 0; a < 14; a++) for (int b = 0; b < 14; b++) {
    const float size = .8f + 2.6f * float(a + b) / 26;
    ui_.rect({pic.x + 1 + float(b) * 5.8f + (a % 2 ? 2.4f : 0), pic.y + 1 + float(a) * 5.8f, size, size}, mix(back, rgb(0xffffff), .28f));
  }
  if (who) face(who->id, pic.x + 9, pic.y + 9, cover - 18); else ui_.text(pic.x + cover / 2 - 12, pic.y + cover / 2 - 18, "?", kPaper, 4);
  ui_.frame(pic, kInk); ui_.frame(pic.inset(1), kInk);
  const float tx = pic.x + cover + 8;
  for (size_t i = 0; i < title.size(); i++) { ui_.text(tx + 1, r.y + 24 + float(i) * 18, title[i], rgb(0xd8b070), 2); ui_.text(tx, r.y + 23 + float(i) * 18, title[i], kInk, 2); }

  float y = r.y + rest;
  const float floor = r.y + r.h - 22;
  for (size_t i = 0; i < boxes.size(); i++) {
    const float h = 9 * float(boxes[i].size()) + 6, bw = i ? w - 18 : beside;
    const Rect b = i ? Rect{r.x + 8 + (i % 2 ? 0.f : 18.f), y, bw, h} : Rect{tx, r.y + under, bw, h};
    if (i) y += h + 6;
    if (issueAge_ < float(i) * kBoxEvery || b.y + b.h > floor) continue;
    ui_.rect({b.x + 2, b.y + 2, b.w, b.h}, rgb(0x1a1614, 90));
    ui_.rect(b, kCaption); ui_.frame(b, kInk);
    for (size_t k = 0; k < boxes[i].size(); k++) ui_.text(b.x + 5, b.y + 4 + float(k) * 9, boxes[i][k], kInk);
  }
  const float by = r.y + r.h - 19;
  const int n = int(c_.s.issues.size());
  if (issue_ > 0 && ui_.button({r.x + 8, by, 60, 14}, "< Earlier")) { page(issue_ - 1); issueAge_ = 99; return; }
  if (ui_.button({r.x + r.w - 78, by, 70, 14}, issue_ + 1 < n ? "Next >" : "Close", true)) { issueAge_ = 99; turnPage(); }
}

// One line on what the player is after right now.
std::string WarMap::aim() const {
  if (!c_.s.threats.empty() && c_.s.threats[0].stage != ThreatState::Asleep) return c_.rules.threats[0].name + (c_.s.threats[0].stage == ThreatState::Awake ? " is here. Bring everybody." : " is coming. Look for the light.");
  for (size_t i = 0; i < c_.s.chains.size(); i++) if (const ChainState& x = c_.s.chains[i]; x.stage == ChainState::Lieutenant || x.stage == ChainState::Mastermind) {
    const Chain& k = c_.rules.chainsIn[i];
    const std::string& id = x.stage == ChainState::Lieutenant ? k.lieutenant : k.mastermind;
    return "Beat " + c_.rules.villain(id)->name + (x.lair >= 0 ? " in " + c_.rules.districts[size_t(x.lair)].name : "") + ". It takes heroes.";
  }
  for (size_t i = 0; i < c_.s.chains.size(); i++) if (c_.s.chains[i].stage == ChainState::Gap) return "Hold " + std::to_string(c_.cover(int(i))) + " landmarks to draw out whoever is behind it all. You have " + std::to_string(c_.landmarks(kPlayer)) + ".";
  if (c_.escaping()) {
    const std::string left = std::to_string(c_.nightsLeft()) + (c_.nightsLeft() == 1 ? " night" : " nights");
    if (c_.s.ark >= int(c_.rules.ark.size())) return c_.whyNoLaunch() ? "The ship is ready. Get people aboard: " + std::to_string(c_.shareAboard()) + "% of " + std::to_string(c_.rules.preset.enough) + "% needed, " + left + " left." : "Launch when you like, under Operations. " + std::to_string(c_.shareAboard()) + "% are aboard, " + left + " left.";
    return (c_.s.arkLeft >= 0 ? "The " + c_.rules.ark[size_t(c_.s.ark)].name + " is being built. " : "Build the " + c_.rules.ark[size_t(c_.s.ark)].name + ", under Operations. ") + left + " left. Keep " + c_.rules.base + " and the road to it.";
  }
  if (c_.s.chains.empty()) {
    for (auto& m : c_.s.missions) if (m.until <= c_.s.night) return "They need heroes in " + c_.rules.districts[size_t(m.at)].name + ", tonight or never.";
    int teams = 0, friends = 0;
    for (int f = 1; f < int(c_.s.factions.size()); f++) if (c_.team(f) && c_.s.factions[size_t(f)].in) { teams++; friends += c_.s.factions[size_t(f)].friendly(); }
    if (c_.rules.preset.goal == Preset::Unity) return std::to_string(friends) + " of " + std::to_string(teams) + (teams == 1 ? " other team" : " other teams") + " are your friends. Win the rest over, or beat them. See Rivals.";
    return words("The city is what you make of it. Rivals shows who thinks what of you.");
  }
  float most = 0;
  for (auto& x : c_.s.chains) if (x.stage == ChainState::Hidden) most = std::max(most, x.clues);
  return "Find out who runs the gangs: " + std::to_string(std::min(c_.rules.clues, int(most))) + " of " + std::to_string(c_.rules.clues) + " clues. Beat gangs, or search where they live.";
}

void WarMap::ladder(Rows& rows) {
  auto rung = [&](const Villain* v, const std::string& rank, const std::string& line, Color c) {
    rows.push_back({30, [this, v, rank, line, c](Rect q) {
      const Rect b{q.x, q.y + 1, q.w, 28};
      ui_.rect(b, ink::Field); ui_.frame(b, ink::Edge);
      if (v) face(v->unit, b.x + 2, b.y + 2, 24);
      else { ui_.rect({b.x + 2, b.y + 2, 24, 24}, rgb(0x0c1014)); ui_.text(b.x + 8, b.y + 6, "?", ink::Dim, 2); }
      ui_.textIn({b.x + 31, b.y + 4, b.w - 124, 9}, v ? v->name : "Nobody knows", v ? rgb(0xffe070) : ink::Dim);
      ui_.textIn({b.x + b.w - 92, b.y + 4, 88, 9}, rank, ink::Dim, 1);
      ui_.textIn({b.x + 31, b.y + 15, b.w - 35, 9}, line, c);
      if (v && ui_.hover(b)) { const auto i = v->says.find("text"); ui_.tip(v->title + (i != v->says.end() ? ". " + i->second : ".")); }
    }});
  };
  for (size_t i = 0; i < c_.s.chains.size(); i++) {
    const ChainState& x = c_.s.chains[i];
    const Chain& k = c_.rules.chainsIn[i];
    heading(rows, c_.s.chains.size() == 1 ? "Who gives the orders" : i ? "And at the other end of the world" : "Who gives the orders");
    auto where = [&] { return x.lair >= 0 ? "In " + c_.rules.districts[size_t(x.lair)].name + ". Only heroes can finish it." : std::string("On the move"); };
    const bool top = x.stage >= ChainState::Mastermind, lt = x.stage >= ChainState::Lieutenant;
    rung(top ? c_.rules.villain(k.mastermind) : nullptr, "Mastermind", x.stage == ChainState::Broken ? "Beaten" : top ? where() : lt ? "Somebody gives the lieutenant orders" : "If there is somebody", x.stage == ChainState::Broken ? ink::Good : top ? ink::Bad : ink::Dim);
    rung(lt ? c_.rules.villain(k.lieutenant) : nullptr, "Lieutenant", x.stage == ChainState::Lieutenant ? where() : x.turned ? "Changed sides, and fights for you" : lt ? "Behind bars" : "Runs the gangs from somewhere", x.stage == ChainState::Lieutenant ? ink::Bad : lt ? ink::Good : ink::Dim);
    std::string who;
    for (size_t f = 1; f < c_.s.factions.size(); f++) if (c_.knownAs(int(f), int(i)) && !c_.rules.factions[f].hidden && c_.s.factions[f].in) who += (who.empty() ? "" : ", ") + c_.nameOf(int(f));
    if (x.stage != ChainState::Broken) note(rows, who.empty() ? "Nobody is known to work for them yet." : "Known to work for them: " + who + ".", ink::Text, sheetW_);
    if (x.stage == ChainState::Hidden) {
      const float part = clamp01(x.clues / float(c_.rules.clues));
      rows.push_back({13, [this, part](Rect q) { const Rect b{q.x, q.y + 2, q.w, 9}; ui_.rect(b, ink::Field); ui_.rect({b.x, b.y, b.w * part, b.h}, rgb(0x6a5420)); ui_.frame(b, ink::Edge); ui_.textIn({b.x, b.y, b.w, b.h}, "Clues", ink::Text, 0); }});
      note(rows, "Clues come from beating them, from heroes told to Search in a rival's district, and from people who believe in you.", ink::Dim, sheetW_);
    } else if (x.stage == ChainState::Gap) note(rows, "The gangs have nobody to tell them what to do. Hold " + std::to_string(c_.cover(int(i))) + " landmarks, and whoever is above has to come in person. In time they come anyway.", ink::Dim, sheetW_);
    if (top && x.stage != ChainState::Broken) note(rows, k.plot + ": " + k.aim + ".", ink::Dim, sheetW_);
  }
  for (size_t i = 0; i < c_.s.threats.size(); i++) if (c_.s.threats[i].stage != ThreatState::Asleep) {
    heading(rows, "What they were afraid of");
    rung(c_.rules.villain("finale"), "The last one", c_.s.threats[i].stage == ThreatState::Gone ? "Beaten" : c_.s.threats[i].stage == ThreatState::Awake ? "In " + c_.rules.districts[size_t(c_.s.threats[i].at)].name : "On the way", ink::Bad);
  }
  rows.push_back({17, [this](Rect q) { if (ui_.button({q.x, q.y + 2, 150, 13}, "Read the comic again", false, !c_.s.issues.empty())) { page(0); issueAge_ = 99; } }});
  rows.push_back({6, nullptr});
}

}  // namespace neo
