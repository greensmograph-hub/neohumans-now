// The panels round the city, and what the clicks do.
#include "warmap/warmap.h"
#include <cmath>
#include <cstdio>

namespace neo {
namespace {
constexpr float kTop = 20, kLeft = 128, kRight = 170, kBottom = 36;
std::string num(float v) { char b[24]; std::snprintf(b, sizeof b, "%.0f", double(v)); return b; }
std::string signedNum(float v) { char b[24]; std::snprintf(b, sizeof b, "%+.0f", double(v)); return b; }
std::string many(int n, const std::string& one) { return std::to_string(n) + " " + one + (n == 1 ? "" : one == "hero" ? "es" : "s"); }
std::string caps(std::string s) { for (char& c : s) if (c >= 'a' && c <= 'z') c = char(c - 32); return s; }
const char* oddsWord(float o) { return o > .95f ? "a sure thing" : o > .75f ? "good odds" : o > .5f ? "slightly better than even" : o > .3f ? "a risk" : o > .1f ? "a long shot" : "a lost cause"; }
Color oddsColor(float o) { return o > .7f ? ink::Good : o > .4f ? ink::Gold : ink::Bad; }
struct SheetName { const char* name; const char* title; };
constexpr SheetName kSheets[] = {{"", ""}, {"projects", "PROJECTS"}, {"operations", "OPERATIONS"}, {"rivals", "WHO WANTS WHAT"}, {"team", "THE TEAM"}, {"news", "LAST NIGHT"}, {"new", ""}, {"headquarters", "YOUR HEADQUARTERS"}, {"comic", ""}, {"lab", "THE LAB"}};
}  // namespace

WarMap::WarMap(Renderer& r, Client& client, const std::vector<CampaignRules>& scales) : r_(r), client_(client), ui_(r), scales_(scales), c_(scales[0]), boards_(scales.size()) {}

Color WarMap::colorOf(int f) const { return f < 0 ? rgb(0x70747a) : c_.rules.factions[size_t(f)].color; }

void WarMap::open(const std::string& sheet) {
  if (board().tiles.empty()) build();
  sheet_ = Sheet::None;
  for (size_t i = 1; i < std::size(kSheets); i++) if (sheet == kSheets[i].name) sheet_ = Sheet(i);
  if (!c_.started()) sheet_ = Sheet::New;
  scroll_ = 0;
  refresh();
}

void WarMap::refresh() {
  hatch();
  for (auto& h : c_.s.heroes) {
    // Somebody whose file is gone is stood in for by one of the usual four.
    if (!unitOf(h)) for (const char* other : {"skylance", "big_monday", "quickstep", "madame_static", "guywire", "eight_rail", "slipface", "second_stage"})
      if (client_.unitDefs().find(other) && std::none_of(c_.s.heroes.begin(), c_.s.heroes.end(), [&](auto& o) { return o.unit == other; })) { h.unit = other; changed = true; break; }
    h.level = levelOf(client_.record.of(h.unit));
    if (const UnitDef* d = unitOf(h)) { h.quick = d->flies || d->speed >= 14; h.name = d->name; }
  }
  ticked_.resize(c_.s.heroes.size(), true);
  for (auto& u : c_.s.rested) if (auto it = client_.record.careers.find(u); it != client_.record.careers.end()) {   // a night off heals
    auto& hurts = it->second.hurts;
    hurts.erase(std::remove_if(hurts.begin(), hurts.end(), [](auto& h) { return --h.battles <= 0; }), hurts.end());
    client_.recordChanged = true;
  }
  c_.s.rested.clear();
}

bool WarMap::setScale(const std::string& id) {
  for (size_t i = 0; i < scales_.size(); i++) if (scales_[i].id == id) { pick_ = i; if (!going()) show(i); return true; }
  return false;
}
void WarMap::show(size_t i) {
  scale_ = pick_ = i;
  c_ = Campaign(scales_[i]);
  walkers_.clear(); beasts_.clear(); villains_.clear(); ticked_.clear();
  district_ = over_ = -1; zoom_ = 1; pan_ = {}; operation_.clear();
}
const CampaignRules* WarMap::next() const { return scale_ + 1 < scales_.size() ? &scales_[scale_ + 1] : nullptr; }

bool WarMap::setPreset(const std::string& id) {
  for (size_t i = 0; i < scales_[0].presets.size(); i++) if (scales_[0].presets[i].id == id) { preset_ = i; return true; }
  return false;
}
void WarMap::begin(uint32_t seed, int rivals, int daring) {
  auto who = team;
  if (const Way* w = scales_[pick_].way(lead); w && who.size() > size_t(w->heroes)) who.resize(size_t(w->heroes));
  start(who, seed, rivals, daring, 0, lead, scales_[pick_].presets[preset_].id, side_);
}
void WarMap::start(const std::vector<std::string>& units, uint32_t seed, int rivals, int daring, float moreSparks, const std::string& way, const std::string& preset, const Side& side) {
  std::vector<HeroState> four;
  for (auto& id : units) { HeroState h; h.unit = id; four.push_back(h); }
  show(pick_);
  for (auto& h : four) if (const UnitDef* d = unitOf(h)) h.name = d->name;
  c_.begin(seed, rivals, daring, four, moreSparks, way, preset, side);
  dropPicks(); equip_ = -1;
  std::vector<std::string> wrong;
  enlist(client_.unitDefs(), c_.rules, wrong);
  for (auto& w : wrong) std::fprintf(stderr, "%s\n", w.c_str());
  if (!client_.trained.count("campaign") && !guiding_) { guiding_ = true; openPage(0); }   // the first one ever comes with the guide
  refresh();
  select(c_.rules.factions[kPlayer].home);
  morning();   // the first issue
  changed = true;
}

std::string WarMap::title() const {
  std::string s = c_.rules.name;
  for (size_t i = 0; i < s.size(); i++) if (i && s[i - 1] != ' ' && s[i] >= 'A' && s[i] <= 'Z') s[i] = char(s[i] + 32);
  return s + (c_.s.phase == Phase::Won ? ", won" : c_.s.phase == Phase::Lost ? ", lost" : ", night " + std::to_string(c_.s.night));
}

bool WarMap::load(const std::vector<DataBlock>& data) {
  Campaign c(scales_[0]);
  std::string id = scales_[0].id;   // before there were scales there was only the city
  for (auto& b : data) if (b.type == "night") id = b.str("campaign", id);
  size_t i = 0;
  while (i < scales_.size() && scales_[i].id != id) i++;
  if (i == scales_.size() || !loadCampaign(scales_[i], data, c)) return false;
  std::vector<std::string> wrong;
  if (!enlist(client_.unitDefs(), c.rules, wrong)) return false;
  show(i);
  c_ = std::move(c);
  dropPicks(); equip_ = -1;
  district_ = c_.s.heroes.empty() ? std::max(0, c_.homeOf(kPlayer)) : c_.s.heroes[0].at;
  return true;
}

void WarMap::select(const std::string& id) { district_ = c_.rules.district(id); sideScroll_ = 0; equip_ = -1; }

std::vector<int> WarMap::chosen() const {
  std::vector<int> out;
  for (size_t i = 0; i < c_.s.heroes.size(); i++) if (i < ticked_.size() && ticked_[i] && !c_.s.heroes[i].away) out.push_back(int(i));
  return out;
}

void WarMap::sendTo(int d) {
  if (d < 0 || c_.s.phase != Phase::Orders) return;
  if (!picked().empty()) { sendSquads(d); return; }
  const auto who = chosen();
  if (who.empty()) { say(c_.s.heroes.empty() ? "Pick squads first: click them in the panel on the right." : "Tick the heroes who should go, on the left.", true); return; }
  int went = 0;
  for (int h : who) if (c_.s.heroes[size_t(h)].at == d) { c_.setTask(h, Task::Guard); went++; } else went += c_.setTask(h, Task::Move, d);
  const std::string& name = c_.rules.districts[size_t(d)].name;
  if (went) did("send");
  if (!went) say(name + " is too far for tonight. Go by your own " + c_.rules.places + ", or next door.", true);
  else { say((went < int(who.size()) ? std::to_string(went) + " of " + many(int(who.size()), "hero") : many(went, "hero")) + (went == 1 ? " goes to " : " go to ") + name + " tonight."); client_.audio().playUi("ui_order_move"); }
  changed = true;
}

void WarMap::conclude() {
  if (!client_.hasBattle() || !client_.game().inSkirmish() || doneRebuilding()) return;
  if (c_.s.phase != Phase::Battle) return;
  refresh();
  c_.finish(debrief(client_.game().skirmishResult()));
  refresh();
  morning();
  changed = true;
}

void WarMap::endNight() {
  dropPicks(); equip_ = -1;
  did("night");
  refresh();
  c_.endNight();
  refresh();
  operation_.clear();
  morning();
  if (c_.s.phase == Phase::Battle) district_ = c_.s.battle.at;
  client_.audio().playUi("ui_banner", .6f);
  changed = true;
}

// ------------------------------------------------------------------ the frame
void WarMap::frame(float dt, int fbW, int fbH) {
  dt = std::min(dt, .1f);
  time_ += dt; messageAge_ += dt; issueAge_ += dt;
  ui_.begin(fbW, fbH, dt);
  drawMap(dt, fbW, fbH);
  const float W = ui_.width(), H = ui_.height();
  const bool on = c_.started(), orders = on && c_.s.phase == Phase::Orders;
  const bool go = c_.s.phase == Phase::Battle && sheet_ != Sheet::Comic && std::any_of(ui_.keys.begin(), ui_.keys.end(), [](auto& e) { return e.key == Key::Enter; });
  for (auto& e : ui_.keys) {
    if (e.key == Key::F11) wantFullscreen = true;
    else if (e.key == Key::F10) wantOptions = true;
    else if (e.key == Key::F2) wantHeroes = true;
    else if (sheet_ == Sheet::Comic && (e.key == Key::Enter || e.key == Key::Escape)) { turnPage(); break; }
    else if (e.key == Key::Escape) { if (!operation_.empty()) operation_.clear(); else if (on) sheet_ = Sheet::None; }
    else if (e.key == Key::Enter && orders && c_.s.happening.empty()) { if (sheet_ == Sheet::News) sheet_ = Sheet::None; else if (sheet_ == Sheet::None) { endNight(); break; } }
    else if (e.key >= Key::Num1 && e.key <= Key::Num8 && orders) { const size_t i = size_t(int(e.key) - int(Key::Num1)); if (i < ticked_.size()) ticked_[i] = !ticked_[i]; }
  }
  const Rect stage{kLeft + 6, kTop, W - kLeft - kRight - 12, H - kTop - kBottom - 2};
  // Whatever covers the map keeps the clicks meant for it.
  Rect cover{};
  const float cw = std::min(stage.w - 8, 320.f);
  const float taught = guideHeight();
  const Rect lesson{stage.x + (stage.w - cw) / 2, stage.y + 6, cw, taught};
  const Rect middle{stage.x + (stage.w - cw) / 2, stage.y + 6 + (taught > 0 ? taught + 4 : 0), cw, stage.h - 12 - (taught > 0 ? taught + 4 : 0)};
  const bool asked = orders && !c_.s.happening.empty() && sheet_ != Sheet::News && sheet_ != Sheet::Comic;
  const bool boarded = on && orders && !asked && wide();
  const Rect full{4, middle.y - 4, W - 8, H - kBottom - middle.y + 2};
  if (c_.s.phase != Phase::Orders || asked || sheet_ != Sheet::None || !on) cover = boarded ? full : middle;
  over_ = -1;
  if (!cover.has(ui_.mouse().x, ui_.mouse().y) && !lesson.has(ui_.mouse().x, ui_.mouse().y)) {
    Vec2 moved;
    float wheel;
    bool pressed;
    const bool let = ui_.clicked(stage);
    ui_.dragArea(stage, moved, wheel, pressed);
    if (wheel != 0) zoom_ = std::clamp(zoom_ * std::pow(1.15f, std::clamp(wheel, -4.f, 4.f)), 1.f, 3.f);
    const float k = ui_.scale() / std::max(1.f, std::round(float(fbH) / 360)) / cam_.pixelsPerMetre;
    pan_.x -= moved.x * k; pan_.y -= moved.y * k / std::sin(cam_.pitch);
    if (stage.has(ui_.mouse().x, ui_.mouse().y)) over_ = districtAt(ui_.mouse());
    if (let && over_ >= 0) {
      if (district_ != over_) equip_ = -1;
      district_ = over_; sideScroll_ = 0;
      did("look");
      if (!operation_.empty() && orders) {
        const Operation* o = c_.rules.operation(operation_);
        if (const char* no = c_.whyNot(*o, over_)) say(no, true);
        else { c_.operate(operation_, over_); say(o->name + ": " + c_.rules.districts[size_t(over_)].name + "."); client_.audio().playUi("ui_power"); operation_.clear(); changed = true; }
      }
    }
    if (orders && over_ >= 0 && ui_.rightClicked(stage)) { district_ = over_; operation_.clear(); sendTo(over_); }
  }
  if (on && !boarded) labels();
  topBar();
  if (on && !boarded) {
    const Rect left{4, kTop, kLeft - 4, H - kTop - kBottom - 2}, right{W - kRight, kTop, kRight - 4, H - kTop - kBottom - 2};
    heroPanel(left);
    districtPanel(right);
    pointAt("heroes", left);
    pointAt("district", right);
  }
  bottomBar({0, H - kBottom, W, kBottom});
  if (sheet_ == Sheet::New || !on) beginning(middle);
  else if (sheet_ == Sheet::Comic) comic(middle);
  else if (c_.s.phase == Phase::Won || c_.s.phase == Phase::Lost) ending(middle);
  else if (c_.s.phase == Phase::Battle) battle(middle, go);
  else if (asked) happening(middle);
  else if (boarded) board(full);
  else if (sheet_ != Sheet::None) sheet(middle);
  if (taught > 0) guide(lesson);
  ui_.end();
  r_.flushUi();
}

void WarMap::topBar() {
  const float W = ui_.width();
  ui_.rect({0, 0, W, 17}, ink::Back);
  float right = W - 4;
  auto press = [&](const char* name, float w, bool on, bool enabled, const std::string& tip) { const Rect b{right - w, 2, w, 13}; right -= w + 2; if (ui_.hover(b)) ui_.tip(tip); return ui_.button(b, name, on, enabled); };
  if (press("Menu", 32, false, true, "F2. Play / Main Menu. The campaign is saved.")) wantHeroes = true;
  if (press("Opts", 30, false, true, "Options, difficulty, formations, and multi-slot Save Manager (F10).")) wantOptions = true;
  if (c_.started()) { ui_.rect({right - 2, 3, .5f, 11}, ink::Gold); right -= 5; }
  if (!c_.started()) { ui_.text(6, 5, c_.rules.name, ink::Gold); return; }
  const auto toggle = [&](Sheet s) { sheet_ = sheet_ == s ? Sheet::None : s; scroll_ = 0; operation_.clear(); };
  const bool can = c_.s.phase == Phase::Orders && c_.s.happening.empty();
  if (press("HQ", 22, sheet_ == Sheet::Headquarters || sheet_ == Sheet::Lab, can, "Your headquarters: its wings, and what people make of you.")) toggle(Sheet::Headquarters);
  if (press("News", 32, sheet_ == Sheet::News, can, "What happened last night.")) toggle(Sheet::News);
  if (press("Team", 32, sheet_ == Sheet::Team, can, "Bring in more heroes, up to eight.")) toggle(Sheet::Team);
  if (press("Rivals", 44, sheet_ == Sheet::Rivals, can, words("Who gives the orders, who else is in the city, what they think of you, and what they sell."))) toggle(Sheet::Rivals);
  if (press("Operations", 66, sheet_ == Sheet::Operations, can, c_.s.missions.empty() ? "One-night actions, paid for in sparks." : "Somebody is asking for your heroes. Also: one-night actions, paid for in sparks.")) toggle(Sheet::Operations);
  if (!c_.s.missions.empty()) ui_.rect({right + 2 + 66 - 5, 3, 3, 3}, ink::Bad);
  pointAt("projects", {right - 56, 2, 56, 13});
  const bool idle = c_.s.project.empty() && std::any_of(c_.rules.projects.begin(), c_.rules.projects.end(), [&](auto& p) { return c_.canStudy(p); });
  if (press("Projects", 56, sheet_ == Sheet::Projects || (idle && std::fmod(time_, 1.2f) < .6f && can), can, idle ? "Nobody is working on anything. Pick a project." : "What your people are working on, for good.")) toggle(Sheet::Projects);
  float x = 6;
  auto stat = [&](const std::string& s, Color c, const std::string& tip, const char* icon = nullptr) {
    const float mark = icon ? 12 : 0, w = float(s.size()) * 6 + 8 + mark;
    if (ui_.hover({x, 2, w, 13})) ui_.tip(tip);
    if (icon) ui_.icon(icon, x + 4.5f, 8.5f, c);
    ui_.text(x + mark, 5, s, c); x += w;
  };
  const auto& me = c_.s.factions[kPlayer];
  stat("Night " + std::to_string(c_.s.night) + (c_.escaping() ? "/" + std::to_string(c_.rules.preset.countdown) : ""), c_.escaping() && c_.nightsLeft() <= 8 ? ink::Bad : ink::Gold, c_.escaping() ? "Nights gone, and nights there are. When they are up, the planet is gone." : c_.rules.city + ", and nobody in charge.");
  stat(num(me.funds) + " " + signedNum(c_.income(kPlayer)), c_.income(kPlayer) < 0 ? ink::Bad : ink::Text, words("Funds. For squads, strongholds and truces. Your districts pay every night; squads and their vehicles cost something every night, and more when you have many."), "coin");
  stat(num(me.sparks) + " " + signedNum(c_.sparksPerNight(kPlayer)), rgb(0x90e0ff), "Sparks: what fell eleven years ago, a little at a time. For operations and new heroes.", "spark");
  if (c_.escaping()) {
    stat("Ship " + std::to_string(c_.s.ark) + "/" + std::to_string(c_.rules.ark.size()), c_.s.arkLeft >= 0 ? ink::Gold : ink::Text, "The parts of the ship that are done. Build them under Operations.");
    stat(std::to_string(c_.shareAboard()) + "%", c_.shareAboard() >= c_.rules.preset.enough ? ink::Good : ink::Text, "Aboard. At least " + std::to_string(c_.rules.preset.enough) + "% have to be to start again. They come once the first part is done, through anywhere not held against you.");
  } else {
    stat(std::to_string(c_.landmarks(kPlayer)) + "/" + std::to_string(c_.rules.landmarksToWin) + " landmarks", c_.s.grip ? ink::Bad : ink::Text, (c_.s.grip ? "THE OTHER SIDE IS WINNING: take a landmark from them within " + std::to_string(std::max(1, c_.lastNights() - c_.s.grip + 1)) + (c_.lastNights() - c_.s.grip + 1 > 1 ? " nights. " : " night. ") : std::string()) + (c_.s.chains.empty() ? std::string() : "Hold " + std::to_string(c_.rules.landmarksToWin) + " to draw out whoever is behind the gangs. ") + (c_.rules.preset.takeover ? "If the other side ever holds " + std::to_string(c_.rules.takeover) + " for " + std::to_string(c_.lastNights()) + words(" nights, the city is lost. ") : "") + words("They are marked with a star, and count once the people there believe in their owner: influence ") + std::to_string(kBelieves) + ".");
  }
}

void WarMap::face(const std::string& unit, float x, float y, float size) {
  const UnitDef* d = client_.unitDefs().find(unit);
  if (!d) return;
  Unit u;
  u.def = d; u.height = d->height;
  client_.drawPortrait(u, x * ui_.scale(), y * ui_.scale(), size * ui_.scale());
}

void WarMap::heroPanel(Rect r) {
  ui_.panel(r);
  const bool orders = c_.s.phase == Phase::Orders;
  const float tasks = c_.s.heroes.empty() ? 46 : 94;
  Rows rows;
  for (size_t i = 0; i < c_.s.heroes.size(); i++) rows.push_back({26, [this, i, orders](Rect q) {
    HeroState& h = c_.s.heroes[i];
    const UnitDef* d = unitOf(h);
    const Rect box{q.x, q.y + 1, q.w, 24};
    const bool on = ticked_[i] && !h.away;
    ui_.rect(box, on ? rgb(0x3c3422) : ui_.hover(box) ? ink::Hot : ink::Field);
    ui_.frame(box, on ? ink::Gold : ink::Edge);
    face(h.unit, box.x + 2, box.y + 2, 20);
    ui_.textIn({box.x + 25, box.y + 2, box.w - 27, 9}, d ? d->name : h.unit, h.away ? ink::Dim : ink::Text);
    const Career& c = client_.record.of(h.unit);
    std::string doing;
    Color col = ink::Dim;
    if (h.away) { doing = "Out " + many(h.away, "night"); col = ink::Bad; }
    else if (h.task == Task::Move) { doing = "> " + c_.rules.districts[size_t(h.to)].name; col = ink::Gold; }
    else if (h.task == Task::Mission) { doing = "Job: " + c_.rules.districts[size_t(h.to)].name; col = ink::Gold; }
    else doing = h.task == Task::Rally ? "Rallying" : h.task == Task::Search ? "Searching" : h.task == Task::Rest ? "Resting" : h.task == Task::Rebuild ? "Rebuilding" : "On guard";
    ui_.textIn({box.x + 25, box.y + 13, box.w - 27, 9}, doing, col);
    if (ui_.hover(box)) ui_.tip((d ? d->name : h.unit) + ", level " + std::to_string(h.level) + ". In " + c_.rules.districts[size_t(h.at)].name + "." + (h.quick ? words(" Quick: reaches districts two away.") : "") + (c.hurts.empty() ? "" : " Injured: a night of rest helps.") + " Click to pick or leave out.");
    if (!c.hurts.empty()) ui_.rect({box.x + box.w - 6, box.y + 3, 3, 3}, ink::Bad);
    if (ui_.clicked(box) && orders && !h.away) { ticked_[i] = !ticked_[i]; if (ticked_[i]) district_ = h.at; }
  }});
  armyRows(rows);
  ui_.column({r.x + 5, r.y + 5, r.w - 10, r.h - 10 - tasks}, teamScroll_, rows);

  const auto who = chosen();
  const float y = r.y + r.h - tasks, w = (r.w - 14) / 2;
  ui_.rect({r.x + 5, y - 2, r.w - 10, .5f}, ink::Edge);
  if (c_.s.heroes.empty()) { ui_.paragraph({r.x + 5, y + 4, r.w - 10, 40}, "Pick squads on the right, then right-click the map.", ink::Dim); return; }
  auto all = [&](Task t) { return !who.empty() && std::all_of(who.begin(), who.end(), [&](int h) { return c_.s.heroes[size_t(h)].task == t; }); };
  auto task = [&](int n, const char* name, Task t, const std::string& tip) {
    const Rect b{r.x + 5 + float(n % 2) * (w + 4), y + 2 + float(n / 2) * 16, w, 14};
    if (ui_.hover(b)) ui_.tip(tip);
    if (!ui_.button(b, name, all(t), orders && !who.empty())) return;
    int did = 0;
    for (int h : who) did += c_.setTask(h, t);
    if (!did) say("There is nothing left to find there.", true);
    changed = true;
  };
  task(0, "Guard", Task::Guard, "Stay and defend the place. Calms it a little.");
  task(1, "Rally", Task::Rally, words("Win the people of this district over. Works in a rival's district too: an empty one that believes in you changes sides."));
  task(2, "Search", Task::Search, words("Half the districts hide something useful, usually found in a night. In a rival's district it brings clues about who they work for."));
  task(3, "Rest", Task::Rest, "An injury heals by one battle.");
  {
    const Rect b{r.x + 5, y + 34, r.w - 10, 14};
    const bool any = std::any_of(who.begin(), who.end(), [&](int h) { const int at = c_.s.heroes[size_t(h)].at; return c_.s.districts[size_t(at)].owner == kPlayer && (c_.s.districts[size_t(at)].damage > 0 || c_.building(at)); });
    if (ui_.hover(b)) ui_.tip("Overnight, mend what the fighting broke here and help with what is going up. To do it in person, click the district and go down.");
    if (ui_.button(b, "Rebuild", all(Task::Rebuild), orders && any)) { for (int h : who) c_.setTask(h, Task::Rebuild); changed = true; }
  }
  const bool bring = !who.empty() && std::all_of(who.begin(), who.end(), [&](int h) { return c_.s.heroes[size_t(h)].bring; });
  const bool moving = std::any_of(who.begin(), who.end(), [&](int h) { const HeroState& x = c_.s.heroes[size_t(h)]; return x.task == Task::Move && c_.s.districts[size_t(x.at)].owner == kPlayer && !c_.s.districts[size_t(x.at)].squads.empty(); });
  const Rect b{r.x + 5, y + 50, r.w - 10, 14};
  if (ui_.hover(b)) ui_.tip("The squads where they are go along, up to four behind each hero. Nobody stays to guard the place.");
  if (ui_.button(b, bring && moving ? "Squads come along" : "Bring the squads", bring && moving, orders && moving)) { for (int h : who) c_.s.heroes[size_t(h)].bring = !bring; changed = true; }
  ui_.paragraph({r.x + 5, y + 68, r.w - 10, 22}, who.empty() ? "Click heroes to pick them." : "Right-click the map to send them.", ink::Dim);
}

void WarMap::heading(Rows& rows, const std::string& s) { rows.push_back({15, [this, s](Rect r) { ui_.text(r.x, r.y + 5, s, ink::Gold); }}); }
void WarMap::note(Rows& rows, const std::string& s, Color c, float width) { for (auto& l : Ui::wrap(s, int((width > 0 ? width : kRight - 24) / 6))) rows.push_back({9, [this, l, c](Rect r) { ui_.text(r.x, r.y, l, c); }}); }

void WarMap::districtPanel(Rect r) {
  ui_.panel(r);
  if (district_ < 0) { ui_.paragraph(r.inset(8), words("Click a district to see who holds it.")); return; }
  const size_t at = size_t(district_);
  const District& d = c_.rules.districts[at];
  const DistrictState& s = c_.s.districts[at];
  const bool orders = c_.s.phase == Phase::Orders && c_.s.happening.empty(), mine = s.owner == kPlayer, seen = c_.visible(district_);
  const int owner = seen ? s.owner : s.rememberedOwner;
  const float col = r.w - 20;
  Rows rows;
  rows.push_back({12, [this, &d](Rect q) { ui_.textIn({q.x, q.y, q.w, 10}, caps(d.name), ink::Gold); if (ui_.hover(q)) ui_.tip(words(d.text)); }});
  rows.push_back({11, [this, owner](Rect q) { ui_.rect({q.x, q.y, 7, 7}, colorOf(owner)); ui_.textIn({q.x + 11, q.y, q.w - 11, 9}, owner < 0 ? "Nobody's" : c_.nameOf(owner), owner == kPlayer ? ink::Good : ink::Text); if (owner >= 0 && ui_.hover(q)) ui_.tip(c_.nameOf(owner)); }});
  if (owner > 0 && c_.s.factions[size_t(owner)].known) for (size_t i = 0; i < c_.s.chains.size(); i++) if (c_.knownAs(owner, int(i))) {
    const ChainState& x = c_.s.chains[i];
    const Villain* v = c_.rules.villain(x.stage >= ChainState::Mastermind ? c_.rules.chainsIn[i].mastermind : c_.rules.chainsIn[i].lieutenant);
    note(rows, "Takes orders from " + (x.stage == ChainState::Hidden || x.stage == ChainState::Gap || !v ? "somebody" : v->name) + ".", ink::Bad, col);
  }
  if (s.gone) { note(rows, "There is nothing here any more.", ink::Bad, col); ui_.column({r.x + 8, r.y + 8, r.w - 14, r.h - 16}, sideScroll_, rows); return; }
  if (s.cracking) note(rows, "IT IS COMING APART. Gone tomorrow night. Get your people off it.", ink::Bad, col);
  if (c_.escaping() && s.souls >= 1) note(rows, num(std::ceil(s.souls)) + " thousand still waiting here.", rgb(0x90e0ff), col);
  if (!d.landmark.empty()) { rows.push_back({5, nullptr}); rows.push_back({10, [this, &d](Rect q) { ui_.text(q.x, q.y, "* " + d.landmark, rgb(0xffe070)); if (ui_.hover(q)) ui_.tip(d.landmarkText); }});
    if (mine && !c_.counts(district_)) note(rows, "Counts at influence " + std::to_string(kBelieves) + ". Rally here.", ink::Gold, col);
  }
  rows.push_back({4, nullptr});
  auto line = [&](const std::string& a, const std::string& b, Color c, const std::string& tip) { rows.push_back({10, [this, a, b, c, tip](Rect q) { ui_.text(q.x, q.y, a, ink::Dim); ui_.textIn({q.x + 54, q.y - 1, q.w - 54, 9}, b, c, 1); if (ui_.hover(q)) ui_.tip(tip); }}); };
  auto marked = [&](const char* icon, Color c) { auto draw = rows.back().draw; rows.back().draw = [this, draw, icon, c](Rect q) { draw(q); ui_.icon(icon, q.x + 46, q.y + 3.5f, c); }; };
  line("Income", num(c_.incomeOf(district_)) + " (usually " + num(d.income) + ")", ink::Text, "What it pays its owner each night. Unrest takes a share of it, and influence adds to it or takes away.");
  marked("coin", ink::Gold);
  if (d.sparks > 0) line("Sparks", num(d.sparks), rgb(0x90e0ff), "A little of what fell eleven years ago, every night."), marked("spark", rgb(0x90e0ff));
  line(s.believer > 0 ? "Belief" : "Believes in", s.believer < 0 ? "nobody" : (s.believer == kPlayer ? "you" : c_.nameOf(s.believer)) + " " + std::to_string(s.influence), s.believer == kPlayer ? ink::Good : s.believer < 0 ? ink::Dim : colorOf(s.believer), words("Influence, 0 to 10. People fight harder for those they believe in. An undefended district goes over at 8."));
  line("Unrest", std::to_string(s.unrest) + "%", s.unrest > 50 ? ink::Bad : s.unrest > 25 ? ink::Gold : ink::Text, "That share of the income is lost. Guards, squads and influence bring it down; battles and broken buildings bring it up.");
  if (const People* p = seen && s.mark > 0 ? c_.people(s.marker) : nullptr) {
    const bool theirs = s.owner == s.marker;
    const int step = int(float(s.mark) * (theirs ? p->hold : p->sour) * 100 + .5f);
    line(p->marked, std::to_string(s.mark) + " of " + std::to_string(kDeepest), theirs ? ink::Bad : ink::Gold, c_.nameOf(s.marker) + (theirs ? " have changed this place, and fight " + std::to_string(step) + "% better in it. It gets deeper the longer they stay." : " have left their mark. Income is " + std::to_string(step) + "% lower until it fades."));
  }
  const bool troops = mine && c_.s.heroes.empty();   // led by squads: those first, the buildings below
  if (!troops) cityWorks(rows, col, orders);
  if (s.fort) line("Stronghold", s.fort > 1 ? "II" : "I", ink::Text, "Whoever defends here fights better. It loses a level when it is taken.");
  if (s.found && !s.site.empty()) if (const Site* x = c_.rules.site(s.site)) { heading(rows, "Found: " + x->name); note(rows, x->text, ink::Dim, col); }

  // Who is there.
  const auto& squads = seen ? s.squads : s.remembered;
  rows.push_back({4, nullptr});
  heading(rows, mine ? "Your squads (" + std::to_string(squads.size()) + " of " + std::to_string(kMostSquads) + ")" : seen ? "Who is there" : s.seen ? "Seen on night " + std::to_string(s.seen) : "Out of sight");
  if (squads.empty()) note(rows, mine ? "None. Anybody could walk in." : seen ? "Nobody is guarding it." : s.seen ? "Nobody, back then." : "You have to be closer to see.", mine ? ink::Bad : ink::Dim, col);
  if (mine) squadRows(rows, orders, col);
  else for (size_t i = 0; i < squads.size(); i++) if (const Troop* t = c_.rules.troop(squads[i])) rows.push_back({12, [this, t](Rect q) {
    ui_.rect({q.x, q.y + 1, 3, 7}, t->champion ? rgb(0xffe070) : ink::Edge);
    // Squads of a gang begin with its name, which stands above already.
    std::string name = t->name, gang = c_.nameOf(c_.rules.faction(t->faction));
    if (gang.rfind("The ", 0) == 0) gang.erase(0, 4);
    if (!t->faction.empty() && name.size() > gang.size() + 1 && name.rfind(gang + " ", 0) == 0) name.erase(0, gang.size() + 1);
    ui_.textIn({q.x + 6, q.y, q.w - 30, 9}, name, t->champion ? rgb(0xffe070) : ink::Text);
    ui_.textIn({q.x + q.w - 36, q.y, 20, 9}, num(t->strength), ink::Dim, 1);
    if (ui_.hover({q.x, q.y, q.w - 14, 11})) ui_.tip((t->text.empty() ? t->name : t->text) + " Strength " + num(t->strength) + (t->champion ? ". One of a kind: once beaten, gone for good." : "."));
  }});

  if (c_.missionAt(district_)) { rows.push_back({5, nullptr}); job(rows, district_, col); }

  // What can be done about it.
  const int threat = c_.threatAt(district_);
  const bool beast = threat >= 0;
  if (beast) { rows.push_back({5, nullptr}); rows.push_back({10, [this, threat](Rect q) { ui_.textIn({q.x, q.y, q.w, 9}, caps(c_.rules.threats[size_t(threat)].name) + " IS HERE", ink::Bad); }}); note(rows, num(c_.s.threats[size_t(threat)].health * 100) + "% left in it. It moves every night and wrecks wherever it stops.", ink::Dim, col); }
  if (!marchRow(rows, orders, col) && (!mine || beast) && !c_.s.heroes.empty()) {
    std::vector<int> who;
    for (int h : chosen()) { const auto can = c_.reach(h); if (std::find(can.begin(), can.end(), district_) != can.end() || c_.s.heroes[size_t(h)].at == district_) who.push_back(h); }
    rows.push_back({6, nullptr});
    if (who.empty()) note(rows, words("Too far for the heroes you picked. Go by your own districts, or next door."), ink::Dim, col);
    else {
      Battle b = c_.preview(district_, who);
      for (int h : who) if (c_.s.heroes[size_t(h)].bring) for (auto& q : c_.s.districts[size_t(c_.s.heroes[size_t(h)].at)].squads) if (b.ours.size() < who.size() * 4 && b.ours.size() < size_t(kMostSquads) && c_.s.heroes[size_t(h)].at == c_.s.heroes[size_t(who[0])].at) b.ours.push_back(q);
      const float odds = c_.odds(b);
      const bool going = std::all_of(who.begin(), who.end(), [&](int h) { return c_.s.heroes[size_t(h)].to == district_; });
      rows.push_back({18, [this, who, going, orders](Rect q) { if (ui_.button({q.x, q.y + 1, q.w, 15}, going ? "On the way tonight" : "Send " + many(int(who.size()), "hero") + " here", going, orders)) sendTo(district_); }});
      if (seen || s.seen) { rows.push_back({10, [this, odds](Rect q) { ui_.text(q.x, q.y + 1, "Looks like " + std::string(oddsWord(odds)), oddsColor(odds), 1); if (ui_.hover(q)) ui_.tip("About " + num(odds * 100) + "% if the dice decide. Fought by you, it is up to you."); }}); }
      if (s.owner > 0 && c_.s.factions[size_t(s.owner)].truce > 0) note(rows, "You have a truce with them. Breaking it costs you influence everywhere.", ink::Bad, col);
      else if (seen && s.owner > 0 && c_.peace(s.owner)) note(rows, c_.dealWith(s.owner) ? "You have a deal with them. This ends it, and they will remember." : "They have done nothing to you. They will not forget it.", ink::Bad, col);
    }
  }
  if (mine) {
    crewRows(rows, orders, col);
  if (troops) { rows.push_back({5, nullptr}); cityWorks(rows, col, orders); }
    heading(rows, "Call up");
    for (auto& t : c_.rules.troops) if (t.faction == c_.rules.factions[kPlayer].id) rows.push_back({15, [this, &t, orders](Rect q) {
      const char* no = c_.whyNot(t, district_);
      const float cost = t.cost * (1 - c_.has("thrift") / 100);
      const Rect b{q.x, q.y + 1, q.w, 13};
      std::string needs;
      if (no && !t.needs.empty()) if (const Project* p = c_.rules.project(t.needs); p && std::find(c_.s.done.begin(), c_.s.done.end(), t.needs) == c_.s.done.end()) needs = " Needs the project " + p->name + ".";
      if (ui_.hover(b)) ui_.tip(t.text + " Strength " + num(t.strength) + "." + (needs.empty() ? no ? words(std::string(" ") + no) : " Ready at once." : needs));
      if (ui_.button(b, "", false, orders && !no)) { c_.hire(t.id, district_); did("hire"); client_.audio().playUi("ui_select"); changed = true; }
      ui_.textIn({b.x + 4, b.y, b.w - 30, b.h}, t.name, no ? ink::Dim : ink::Text);
      ui_.textIn({b.x + b.w - 40, b.y, 26, b.h}, num(cost), no ? ink::Dim : ink::Gold, 1);
      ui_.icon("coin", b.x + b.w - 7, b.y + b.h / 2, no ? ink::Dim : ink::Gold);
    }});
    rows.push_back({15, [this, orders](Rect q) {
      const char* no = c_.whyNotFort(district_);
      const Rect b{q.x, q.y + 1, q.w, 13};
      if (ui_.hover(b)) ui_.tip(std::string("Walls and lights. Whoever defends here fights better. ") + (no ? no : ""));
      if (ui_.button(b, "", false, orders && !no)) { c_.fortify(district_); changed = true; }
      ui_.textIn({b.x + 4, b.y, b.w - 30, b.h}, "Build a stronghold", no ? ink::Dim : ink::Text);
      ui_.textIn({b.x + b.w - 40, b.y, 26, b.h}, num(c_.fortCost(district_)), no ? ink::Dim : ink::Gold, 1);
      ui_.icon("coin", b.x + b.w - 7, b.y + b.h / 2, no ? ink::Dim : ink::Gold);
    }});
  }
  ui_.column(r.inset(6), sideScroll_, rows);
}

void WarMap::bottomBar(Rect r) {
  ui_.rect(r, ink::Back);
  if (!c_.started()) return;
  const Rect go{r.x + r.w - 88, r.y + 4, 82, 27};
  const bool orders = c_.s.phase == Phase::Orders && c_.s.happening.empty();
  if (ui_.hover(go)) ui_.tip("Enter. Everybody moves at once, you first.");
  pointAt("night", go);
  if (ui_.button(go, "END NIGHT", true, orders)) { endNight(); return; }
  const Project* p = c_.rules.project(c_.s.project);
  const Rect bar{r.x + 6, r.y + 5, 210, 11};
  ui_.rect(bar, ink::Field);
  if (p) ui_.rect({bar.x, bar.y, bar.w * clamp01(c_.s.work / p->cost), bar.h}, rgb(0x6a5420));
  ui_.frame(bar, ink::Edge);
  ui_.icon("gear", bar.x + 7, bar.y + bar.h / 2, p ? ink::Gold : ink::Bad);
  ui_.textIn({bar.x + 15, bar.y, bar.w - 19, bar.h}, p ? p->name + " " + num(std::min(c_.s.work, p->cost)) + "/" + num(p->cost) + ", " + signedNum(c_.workPerNight()) + " a night" : "No project. " + num(c_.s.work) + " work saved up", p ? ink::Text : ink::Bad);
  if (ui_.clicked(bar) && orders) { sheet_ = Sheet::Projects; scroll_ = 0; }
  const Rect line{r.x + 6, r.y + 20, r.w - 104, 12};
  if (!operation_.empty()) ui_.textIn(line, c_.rules.operation(operation_)->name + words(": click a district. Escape to leave it."), ink::Gold);
  else if (messageAge_ < 5) ui_.textIn(line, message_, messageBad_ ? ink::Bad : ink::Good);
  else if (over_ >= 0) { const District& d = c_.rules.districts[size_t(over_)]; const int o = c_.visible(over_) ? c_.s.districts[size_t(over_)].owner : c_.s.districts[size_t(over_)].rememberedOwner; ui_.textIn(line, d.name + ", " + (o < 0 ? "nobody's" : c_.nameOf(o)) + (d.landmark.empty() ? "" : ". Landmark: " + d.landmark), ink::Text); }
  else {
    bool empty = false;
    for (size_t i = 0; i < c_.s.districts.size(); i++) empty |= c_.s.districts[i].owner == kPlayer && c_.s.districts[i].squads.empty() && std::none_of(c_.s.heroes.begin(), c_.s.heroes.end(), [&](auto& h) { return h.at == int(i) && !h.away; });
    const bool stirring = std::any_of(c_.s.threats.begin(), c_.s.threats.end(), [](auto& t) { return t.stage == ThreatState::Stirring; });
    ui_.textIn(line, stirring ? aim() : empty ? words("One of your districts has nobody to guard it.") : aim(), ink::Dim);
  }
}

void WarMap::labels() {
  const float s = ui_.scale(), k = std::max(1.f, std::ceil(s / 2)) / s;
  const Rect stage{kLeft + 6, kTop, ui_.width() - kLeft - kRight - 12, ui_.height() - kTop - kBottom - 2};
  const size_t all = c_.rules.districts.size();
  for (size_t n = 0; n < all * 2; n++) {   // the chosen one last, over its neighbours
    const size_t i = n % all;
    if ((int(i) == over_ || int(i) == district_) != (n >= all)) continue;
    if (c_.started() && c_.s.districts[i].gone) continue;
    const District& d = c_.rules.districts[i];
    const Vec2 p = onScreen(spot(int(i)) + Vec3{0, 0, 5.6f});
    const bool hot = int(i) == over_ || int(i) == district_;
    const float size = hot ? 1 : k, w = float(d.name.size()) * 6 * size + (d.landmark.empty() ? 0 : 7 * size);
    const Rect box{std::clamp(p.x - w / 2 - 2, stage.x, stage.x + stage.w - w - 4), p.y, w + 4, 8 * size + 2};
    if (!stage.has(box.x + 1, box.y) || !stage.has(box.x + 1, box.y + box.h)) continue;
    const bool known = c_.visible(int(i));
    const int owner = known ? c_.s.districts[i].owner : c_.s.districts[i].rememberedOwner;
    ui_.rect(box, rgb(0x0c1114, hot ? 235 : 170));
    ui_.rect({box.x, box.y, 1, box.h}, colorOf(owner));
    float x = box.x + 3;
    if (!d.landmark.empty()) { ui_.text(x, box.y + 1, "*", rgb(0xffe070), size); x += 7 * size; }
    ui_.text(x, box.y + 1, d.name, known ? owner < 0 ? ink::Text : mix(colorOf(owner), rgb(0xffffff), .55f) : ink::Dim, size);
    const MissionState* asks = c_.missionAt(int(i));
    const bool going = c_.s.districts[i].cracking;
    if (const int a = known && owner == kPlayer ? c_.ask(int(i)) : -1; a >= 0 || asks || going) {
      const bool late = asks ? asks->until <= c_.s.night : c_.s.districts[i].waited > kPatience;
      const std::string t = going ? "! GOING TONIGHT" : asks ? "! needs heroes" : "wants " + c_.rules.needs[size_t(a)].word;
      const float tw = float(t.size()) * 6 * k;
      const Rect under{std::clamp(p.x - tw / 2 - 2, stage.x, stage.x + stage.w - tw - 4), box.y + box.h, tw + 4, 8 * k + 2};
      if (stage.has(under.x + 1, under.y + under.h)) { ui_.rect(under, rgb(0x0c1114, 170)); ui_.text(under.x + 2, under.y + 1, t, going || late ? ink::Bad : ink::Gold, k); }
    }
  }
}

// ------------------------------------------------------------------ sheets over the map
void WarMap::about(Rect r, const std::string& title, const std::string& text) {
  if (!ui_.hover(r)) return;
  if (inSheet_) { about_ = title; aboutText_ = text; }
  else ui_.tip(text.empty() ? title : title + ". " + text);
}

bool WarMap::item(Rect r, const std::string& name, const std::string& value, Color nameColor, Color valueColor, const std::string& text, bool can, bool on, float filled) {
  const Rect b{r.x, r.y + 1, r.w, r.h - 2};
  ui_.rect(b, on ? rgb(0x3c3422) : can && ui_.hover(b) ? ink::Hot : ink::Field);
  if (filled > 0) ui_.rect({b.x, b.y, b.w * clamp01(filled), b.h}, rgb(0x5a4820));
  ui_.frame(b, on ? ink::Gold : ui_.hover(b) ? ink::Text : ink::Edge);
  std::string said = value;
  const char* icon = nullptr;
  static constexpr struct { const char* word; const char* icon; } units[] = {{" funds", "coin"}, {" sparks", "spark"}, {" work", "gear"}};
  for (auto& u : units) {
    const size_t n = std::string(u.word).size();
    if (said.size() > n && said.compare(said.size() - n, n, u.word) == 0 && said.find_first_not_of("0123456789") == said.size() - n) { said.resize(said.size() - n); icon = u.icon; break; }
  }
  const float mark = icon ? 12 : 0, vw = std::min(b.w * .6f, float(said.size()) * 6);
  ui_.textIn({b.x + 5, b.y, b.w - vw - mark - 14, b.h}, name, nameColor);
  ui_.textIn({b.x + b.w - vw - mark - 5, b.y, vw, b.h}, said, valueColor, 1);
  if (icon) ui_.icon(icon, b.x + b.w - 9.5f, b.y + b.h / 2, valueColor);
  about(b, name, text);
  return can && ui_.clicked(b);
}

// The one thing worth doing on this page, for when nothing is pointed at.
std::string WarMap::nextStep() const {
  if (sheet_ == Sheet::Projects) {
    if (const Project* p = c_.rules.project(c_.s.project)) return p->name + " is " + many(int(std::max(1.f, std::ceil((p->cost - c_.s.work) / std::max(1.f, c_.workPerNight())))), "night") + " from done. Nothing else to do here.";
    const Project* best = nullptr;
    for (auto& p : c_.rules.projects) if (c_.canStudy(p) && (!best || p.cost < best->cost)) best = &p;
    if (best) return "Nobody is studying anything. " + best->name + " is the quickest: click it.";
  }
  if (sheet_ == Sheet::Lab) {
    if (!c_.s.subjects.empty()) return "Somebody has woken up and there is no free locker. Build more room at your headquarters.";
    if (c_.has("splice") <= 0) return words("Research Reading Genes under Projects to make your first neohuman.");
    if (c_.s.samples.empty()) return "The jars are empty. Win battles and search districts for samples.";
    return mix_.empty() ? "Click a jar to put it in the mix." : "Choose what the mix becomes: a neohuman or a creature.";
  }
  if (sheet_ == Sheet::Operations && !c_.s.missions.empty()) if (const Mission* x = c_.rules.mission(c_.s.missions[0].id)) return "Send heroes to " + x->title + ".";
  if (sheet_ == Sheet::Headquarters) {
    if (const Wing* w = c_.rules.wing(c_.house().wing)) return "The " + w->name + " is going up. Heroes at home can help.";
    for (auto& w : c_.rules.wings) if (!c_.whyNot(w)) return "You can build the " + w.name + " for " + num(w.cost) + " funds.";
  }
  return aim();
}

void WarMap::detail(Rect d) {
  ui_.rect(d, rgb(0x0c1114)); ui_.rect({d.x, d.y, d.w, .5f}, ink::Gold);
  const bool next = about_.empty();
  ui_.textIn({d.x + 6, d.y + 4, d.w - 12, 9}, next ? "NEXT STEP" : about_, next ? ink::Good : ink::Gold);
  ui_.paragraph({d.x + 6, d.y + 15, d.w - 12, d.h - 15}, next ? nextStep() : aboutText_, ink::Text);
}

void WarMap::board(Rect r) {
  inSheet_ = true;
  about_.clear(); aboutText_.clear();
  ui_.panel(r);
  ui_.rect(r.inset(1), rgb(0x10161a, 250));
  const bool labs = sheet_ == Sheet::Lab;
  ui_.text(r.x + 8, r.y + 7, labs ? "THE LAB" : "RESEARCH", ink::Gold, 1);
  const std::string sub = labs ? std::to_string(c_.s.samples.size()) + " of " + std::to_string(c_.sampleRoom()) + " jars full." + (c_.s.vat.left > 0 ? " The vats are busy for " + many(c_.s.vat.left, "more night") + "." : "")
                               : "One at a time, for good. " + num(c_.workPerNight()) + " work a night.";
  ui_.textIn({r.x + 74, r.y + 6, r.w - 128, 9}, sub, ink::Dim);
  const float foot = 38;
  const Rect body{r.x + 6, r.y + 19, r.w - 12, r.h - 22 - foot};
  if (labs) lab(body); else tree(body);
  detail({r.x + 6, r.y + r.h - foot - 1, r.w - 12, foot - 3});
  if (ui_.button({r.x + r.w - 46, r.y + 4, 40, 13}, "Close")) sheet_ = Sheet::None;
  inSheet_ = false;
}

void WarMap::sheet(Rect r) {
  sheetW_ = r.w - 26;
  inSheet_ = true;
  about_.clear(); aboutText_.clear();
  Rows rows;
  std::string sub;   // the one thing to know before reading the list
  bool box = false;
  switch (sheet_) {
    case Sheet::Operations: operations(rows); box = true; sub = "You have " + num(c_.s.factions[kPlayer].sparks) + " sparks. Each works once a night."; break;
    case Sheet::Rivals: rivals(rows); box = true; break;
    case Sheet::Team: recruiting(rows); sub = c_.s.heroes.size() >= size_t(c_.beds()) ? "All " + std::to_string(c_.beds()) + " lockers are taken." : many(c_.beds() - int(c_.s.heroes.size()), "empty locker") + ". A new hero costs " + num(c_.recruitCost()) + " sparks."; break;
    case Sheet::News: news(rows); break;
    case Sheet::Headquarters: headquarters(rows); box = true; sub = c_.rank() + ". " + std::to_string(c_.house().wings.size()) + " of " + std::to_string(c_.rules.wings.size()) + " wings."; break;
    default: break;
  }
  const float top = sub.empty() ? 22 : 33, foot = !box ? 0 : sheet_ == Sheet::Rivals ? 86 : 59;   // a people and its story take more telling
  float all = top + 6 + foot;
  for (auto& k : rows) all += k.h;
  r.h = std::min(r.h, all);
  ui_.panel(r);
  ui_.text(r.x + 8, r.y + 8, kSheets[size_t(sheet_)].title, ink::Gold);
  if (!sub.empty()) ui_.textIn({r.x + 8, r.y + 19, r.w - 16, 9}, sub, ink::Dim);
  ui_.column({r.x + 8, r.y + top, r.w - 14, r.h - top - 6 - foot}, scroll_, rows);
  if (box) detail({r.x + 6, r.y + r.h - foot - 2, r.w - 12, foot - 4});
  if (ui_.button({r.x + r.w - 46, r.y + 5, 40, 13}, "Close", sheet_ == Sheet::News || sheet_ == Sheet::Headquarters)) sheet_ = Sheet::None;
  inSheet_ = false;
}

void WarMap::job(Rows& rows, int at, float width) {
  const MissionState* m = c_.missionAt(at);
  const Mission* x = m ? c_.rules.mission(m->id) : nullptr;
  if (!x) return;
  const int left = m->until - c_.s.night + 1;
  rows.push_back({11, [this, x, at](Rect q) { ui_.textIn({q.x, q.y, q.w, 9}, "! " + x->title, rgb(0xffe070)); about(q, x->title, words(x->text)); if (ui_.clicked(q)) { district_ = at; sheet_ = Sheet::None; } }});
  note(rows, c_.rules.districts[size_t(at)].name + ", " + (left > 1 ? std::to_string(left) + " nights left." : "tonight or never."), left > 1 ? ink::Dim : ink::Bad, width);
  auto who = chosen();
  if (who.size() > size_t(kHeroesPerBattle)) who.resize(size_t(kHeroesPerBattle));
  const bool going = !who.empty() && std::all_of(who.begin(), who.end(), [&](int h) { const HeroState& o = c_.s.heroes[size_t(h)]; return o.task == Task::Mission && o.to == at; });
  const float odds = who.empty() ? 0 : c_.odds(c_.preview(at, who, m->id));
  const bool dice = m->squads.empty(), orders = c_.s.phase == Phase::Orders && c_.s.happening.empty();
  rows.push_back({18, [this, who, going, at, dice, orders, odds, x](Rect q) {
    const Rect b{q.x, q.y + 1, std::min(q.w, 150.f), 15};
    about(q, x->title, words(x->text));
    if (!who.empty() && q.w > 240) ui_.textIn({b.x + b.w + 6, b.y, q.w - b.w - 6, b.h}, oddsWord(odds), oddsColor(odds));
    if (!inSheet_ && ui_.hover(b)) ui_.tip(dice ? "Nobody to fight, only something to do. How it goes depends on how many you send and how good they are." : "However far it is. They fight on the spot, and come back where they were.");
    if (!ui_.button(b, who.empty() ? "Pick heroes on the left" : going ? "On the job tonight" : "Send " + many(int(who.size()), "hero"), going, orders && !who.empty())) return;
    for (int h : who) c_.setTask(h, going ? Task::Guard : Task::Mission, at);
    client_.audio().playUi("ui_order_move"); changed = true;
  }});
  if (!who.empty() && width <= 240) rows.push_back({11, [this, odds](Rect q) { ui_.text(q.x, q.y + 1, "Looks like " + std::string(oddsWord(odds)), oddsColor(odds)); if (ui_.hover(q)) ui_.tip("About " + num(odds * 100) + "% if the dice decide."); }});
}

void WarMap::operations(Rows& rows) {
  if (c_.escaping()) {
    heading(rows, "The ship");
    for (int i = 0; i < int(c_.rules.ark.size()); i++) rows.push_back({13, [this, i](Rect q) {
      const ArkPart& p = c_.rules.ark[size_t(i)];
      const std::string state = i < c_.s.ark ? "done" : i == c_.s.ark && c_.s.arkLeft >= 0 ? many(c_.s.arkLeft, "night") + " to go" : "";
      const Color c = i < c_.s.ark ? ink::Good : i == c_.s.ark ? ink::Text : ink::Dim;
      item(q, p.name, state, c, c, words(p.text), false);
    }});
    rows.push_back({17, [this](Rect q) {
      const Rect b{q.x, q.y + 1, q.w, 14};
      const bool ready = c_.s.ark >= int(c_.rules.ark.size());
      const char* no = ready ? c_.whyNoLaunch() : c_.whyNoArk();
      const std::string label = ready ? "LAUNCH, with " + std::to_string(c_.shareAboard()) + "% aboard" : c_.s.arkLeft >= 0 ? "Building" : "Build the " + c_.rules.ark[size_t(c_.s.ark)].name + " (" + num(c_.arkFunds()) + " funds, " + num(c_.arkSparks()) + " sparks)";
      about(b, "The ship", no ? no : ready ? words("Leaving now is the end of the campaign. Waiting gets more people away.") : words("Nothing gets built without your own hands and money."));
      if (ui_.button(b, label, ready, !no) && (ready ? c_.launch() : c_.buildArk())) { client_.audio().playUi("ui_power"); changed = true; }
    }});
    rows.push_back({6, nullptr});
  }
  if (!c_.s.missions.empty()) {
    heading(rows, "They are asking for you");
    for (auto& m : c_.s.missions) { job(rows, m.at, sheetW_); rows.push_back({5, nullptr}); }
  }
  heading(rows, "Operations");
  for (auto& o : c_.rules.operations) rows.push_back({15, [this, &o](Rect q) {
    const char* no = c_.whyNot(o, -1);
    const bool pick = !o.at.empty() && no && std::string(no) == "Pick a district on the map.";
    const bool can = !no || pick;
    const Project* need = o.needs.empty() || std::find(c_.s.done.begin(), c_.s.done.end(), o.needs) != c_.s.done.end() ? nullptr : c_.rules.project(o.needs);
    const std::string text = words(o.text) + (can ? pick ? " Then click a district." : "" : std::string(" ") + words(no));
    if (!item(q, o.name, need ? "Needs " + need->name : num(o.cost) + " sparks", can ? ink::Text : ink::Dim, need ? ink::Dim : rgb(0x90e0ff), text, can)) return;
    if (pick) { operation_ = o.id; sheet_ = Sheet::None; }
    else { c_.operate(o.id, -1); say(o.name + " is done."); client_.audio().playUi("ui_power"); changed = true; }
  }});
}

void WarMap::dealings(Rows& rows, int f) {
  const FactionState& s = c_.s.factions[size_t(f)];
  const bool team = c_.team(f);
  if (c_.outsider(f)) rows.push_back({13, [this, f, &s, team](Rect q) {
    const float w = 150, mid = q.x + w / 2, part = s.regard / 100 * w / 2;
    const Color c = s.friendly() ? ink::Good : s.hostile() ? ink::Bad : ink::Gold;
    const Rect b{q.x, q.y + 2, w, 7};
    ui_.rect(b, ink::Field); ui_.rect({std::min(mid, mid + part), b.y, std::abs(part), b.h}, c); ui_.rect({mid, b.y, .5f, b.h}, ink::Text); ui_.frame(b, ink::Edge);
    ui_.text(q.x + w + 6, q.y + 2, s.friendly() ? "Your friends" : s.hostile() ? "Against you" : s.regard > 12 ? "They like you" : s.regard < -12 ? "They have doubts" : "Not sure about you", c);
    about(q, c_.nameOf(f), "They think " + signedNum(s.regard) + " of you, from -100 to 100. " + (team ? "It drifts with how far apart your beliefs are: " + num(c_.apart(kPlayer, f) * 100) + "%. What you build, what you break and what you answer them moves it. Friends join battles next to their own " + c_.rules.places + "; enemies attack." : "Deals you keep bring it up. Deals you break are remembered."));
  }});
  for (auto& id : c_.rules.factions[size_t(f)].deals) {
    const Deal* d = c_.rules.deal(id);
    if (!d || (s.chain >= 0 && s.known)) continue;
    const DealState* on = c_.dealWith(f);
    const bool running = on && on->id == id;
    std::string price;
    auto add = [&](const std::vector<Effect>& e, const char* after) { for (auto& [k, v] : e) if ((k == "funds" || k == "sparks") && v != 0) price += (price.empty() ? "" : ", ") + signedNum(v) + " " + k + after; };
    add(d->effects, ""); add(d->nightly, " a night");
    if (running) price = many(std::max(1, on->until - c_.s.night), "night") + " left";
    rows.push_back({15, [this, d, f, running, price](Rect q) {
      const char* no = running ? nullptr : c_.whyNoDeal(f, *d);
      const Rect b{q.x, q.y + 1, q.w, 13};
      about(b, words(d->name), words(d->text) + (d->nights ? " Lasts " + many(d->nights, "night") + ", and nobody attacks anybody." : "") + (d->scandal ? " It gets out " + std::to_string(d->scandal) + " times in 100." : "") + (no ? std::string(" ") + no : ""));
      if (ui_.button(b, "", running, !no && !running) && c_.strike(f, d->id)) { client_.audio().playUi("ui_power"); say(words(d->name) + ": done."); if (c_.s.read < int(c_.s.issues.size())) morning(); changed = true; return; }
      ui_.textIn({b.x + 4, b.y, b.w * .45f, b.h}, d->name, no ? ink::Dim : ink::Text);
      ui_.textIn({b.x + b.w * .45f, b.y, b.w * .55f - 4, b.h}, price, no ? ink::Dim : ink::Gold, 1);
    }});
  }
  if (s.regard >= 50) rows.push_back({15, [this, f](Rect q) {
    const char* no = c_.whyNoAnnex(f);
    const Rect b{q.x, q.y + 1, q.w, 13};
    about(b, "Ask them to join you", words("Their districts, squads and heroes join you, for good. ") + (no ? no : ""));
    if (ui_.button(b, "Ask them to join you, for " + num(c_.annexCost(f)), false, !no) && c_.annex(f)) { client_.audio().playUi("ui_power"); morning(); changed = true; }
  }});
}

void WarMap::rivals(Rows& rows) {
  ladder(rows);
  for (int f = 0; f < int(c_.rules.factions.size()); f++) {
    const Faction& x = c_.rules.factions[size_t(f)];
    const FactionState& s = c_.s.factions[size_t(f)];
    if (f != kPlayer && (x.hidden ? !s.in : std::find(c_.rules.cast.begin(), c_.rules.cast.end(), x.id) == c_.rules.cast.end())) continue;   // never took part, or not seen yet
    std::string story = "\"" + x.motto + "\" " + x.text + " " + x.trait;
    rows.push_back({12, [this, &x, &s, f, story = words(story)](Rect q) {
      ui_.rect({q.x, q.y + 1, 8, 8}, x.color);
      const std::string has = s.in ? many(c_.districtsOf(f), words("district")) + ", " + many(c_.landmarks(f), "landmark") : "Gone";
      const float w = float(has.size()) * 6;
      const Rect name{q.x + 12, q.y, q.w - 24 - w, 9};
      ui_.textIn(name, x.name, s.in ? ink::Text : ink::Dim);
      about(q, x.name, story);
      ui_.textIn({q.x + q.w - w - 4, q.y, w, 9}, has, ink::Gold, 1);
    }});
    if (f == kPlayer) note(rows, "Your side.", ink::Dim, sheetW_);
    if (const People* p = c_.people(f); p && s.in && f != kPlayer) {
      if (const std::string now = c_.condition(f); !now.empty()) note(rows, now, ink::Gold, sheetW_);
    }
    if (s.known && s.chain >= 0 && !x.hidden) note(rows, "Takes orders. No truce will hold with them.", ink::Bad, sheetW_);
    if (f != kPlayer && s.in && !x.hidden) dealings(rows, f);
    if (f != kPlayer && s.in && !x.hidden && !(c_.outsider(f) && !s.hostile())) rows.push_back({17, [this, f, &s](Rect q) {
      const char* no = c_.whyNoTruce(f);
      const Rect b{q.x, q.y + 1, 150, 13};
      about(b, "Truce", no ? no : words("They leave your districts alone for four nights. So should you: breaking it costs influence everywhere."));
      if (ui_.button(b, s.truce > 0 ? "Truce, " + many(s.truce, "night") + " left" : "Buy a truce for " + num(c_.truceCost(f)), s.truce > 0, !no)) { c_.makeTruce(f); changed = true; }
      if (s.asleep > 0) ui_.text(q.x + 156, q.y + 4, "In the dark", ink::Good); else if (s.grudge > 0) ui_.text(q.x + 156, q.y + 4, "Holds a grudge", ink::Bad);
    }});
    rows.push_back({8, nullptr});
  }
}

void WarMap::recruiting(Rows& rows) {
  for (auto& id : recruits) {
    const UnitDef* d = client_.unitDefs().find(id);
    if (!d || std::any_of(c_.s.heroes.begin(), c_.s.heroes.end(), [&](auto& h) { return h.unit == id; })) continue;
    rows.push_back({26, [this, d, id](Rect q) {
      const Rect b{q.x, q.y + 1, q.w, 24};
      const bool can = c_.s.factions[kPlayer].sparks >= c_.recruitCost() && c_.s.heroes.size() < size_t(c_.beds());
      ui_.rect(b, can && ui_.hover(b) ? ink::Hot : ink::Field); ui_.frame(b, ink::Edge);
      face(id, b.x + 2, b.y + 2, 20);
      ui_.text(b.x + 26, b.y + 3, d->name, can ? ink::Text : ink::Dim);
      ui_.textIn({b.x + 26, b.y + 13, b.w - 110, 9}, d->role, ink::Dim);
      ui_.textIn({b.x + b.w - 84, b.y + 3, 80, 9}, "Level " + std::to_string(levelOf(client_.record.of(id))), ink::Gold, 1);
      ui_.textIn({b.x + b.w - 84, b.y + 13, 80, 9}, num(c_.recruitCost()) + " sparks", rgb(0x90e0ff), 1);
      if (!can || !ui_.clicked(b)) return;
      HeroState h;
      h.unit = id;
      if (c_.recruit(h)) { say(d->name + " has joined the team."); client_.audio().playUi("ui_power"); refresh(); changed = true; }
    }});
  }
}

void WarMap::news(Rows& rows) {
  if (c_.s.news.empty()) note(rows, "A quiet night.", ink::Dim, sheetW_);
  for (auto& n : c_.s.news) {
    const auto lines = Ui::wrap(n.text, int((sheetW_ - 8) / 6));
    rows.push_back({6 + 9 * float(lines.size()), [this, lines, tone = n.tone, at = n.at](Rect q) {
      ui_.rect({q.x, q.y + 1, 2, q.h - 5}, tone > 0 ? ink::Good : tone < 0 ? ink::Bad : ink::Edge);
      const bool hot = at >= 0 && ui_.hover(q);
      for (size_t i = 0; i < lines.size(); i++) ui_.text(q.x + 7, q.y + float(i) * 9, lines[i], hot ? rgb(0xffffff) : tone ? ink::Text : ink::Dim);
      if (at >= 0 && ui_.clicked(q)) { district_ = at; sideScroll_ = 0; }
    }});
  }
}

void WarMap::battle(Rect r, bool go) {
  const Battle b = c_.s.battle;
  const District& d = c_.rules.districts[size_t(b.at)];
  r.h = std::min(r.h, 250.f);
  ui_.panel(r);
  const float x = r.x + 10, w = r.w - 20;
  const int them = b.defending() ? b.attacker : b.defender;
  const std::string who = c_.who(b);
  const Mission* asked = b.mission.empty() ? nullptr : c_.rules.mission(b.mission);
  const bool beast = b.threat >= 0;
  ui_.textIn({x, r.y + 8, w, 10}, asked ? asked->title : b.defending() ? "THEY ARE COMING FOR " + caps(d.name) : "THE FIGHT FOR " + caps(d.name), ink::Gold, 0);
  float y = r.y + 22;
  const Villain* lead = beast ? c_.rules.villain("finale") : nullptr;
  for (auto& id : b.theirs) if (const Troop* t = c_.rules.troop(id); t && !t->villain.empty()) lead = c_.rules.villain(t->villain);
  if (lead && !beast) {   // face to face
    face(lead->unit, x, y, 30);
    ui_.textIn({x + 36, y + 2, w - 36, 9}, lead->name, rgb(0xffe070));
    const auto says = lead->says.find("taunt");
    ui_.paragraph({x + 36, y + 13, w - 36, 0}, says != lead->says.end() ? says->second : lead->title + ".", ink::Text);
    y += 38;
  } else y += ui_.paragraph({x, y, w, 0}, beast ? (lead ? lead->title + ". " : "") + "As tall as the buildings. This is what everybody came for." : asked ? d.name + ". " + asked->text : b.defending() ? who + " picked tonight to take it from you. " + (b.heroes.empty() ? "Your squads are holding it alone." : "Your heroes are there.") : d.text) + 6;
  if (b.friends > 0) y += ui_.paragraph({x, y, w, 0}, words("Friends from next door are on their way to help."), ink::Good) + 4;
  const float half = (w - 10) / 2;
  auto column = [&](float cx, const std::string& name, Color c, const std::vector<std::string>& squads, bool ours) {
    float cy = y;
    ui_.rect({cx, cy, half, 11}, mix(c, rgb(0x10161a), .5f));
    ui_.textIn({cx + 4, cy, half - 8, 11}, name, ink::Text);
    cy += 15;
    if (ours) { for (size_t i = 0; i < b.heroes.size(); i++) face(c_.s.heroes[size_t(b.heroes[i])].unit, cx + float(i) * 21, cy, 19); if (!b.heroes.empty()) cy += 23; }
    if (!ours && beast) { ui_.text(cx, cy, num(c_.s.threats[size_t(b.threat)].health * 100) + "% left in it", ink::Bad); cy += 11; }
    std::vector<std::pair<const Troop*, int>> sorted;
    for (auto& id : squads) if (const Troop* t = c_.rules.troop(id)) { auto it = std::find_if(sorted.begin(), sorted.end(), [&](auto& p) { return p.first == t; }); if (it == sorted.end()) sorted.push_back({t, 1}); else it->second++; }
    for (auto& [t, n] : sorted) { ui_.textIn({cx, cy, half, 9}, (n > 1 ? std::to_string(n) + " " : "") + t->name, t->champion ? rgb(0xffe070) : ink::Text); cy += 10; }
    if (squads.empty() && !beast) ui_.text(cx, cy, "No squads", ink::Dim);
  };
  column(x, c_.nameOf(kPlayer), colorOf(kPlayer), b.ours, true);
  column(x + half + 10, who, beast ? c_.rules.threats[size_t(b.threat)].glow : colorOf(them), b.theirs, false);
  const float odds = c_.odds(b), by = r.y + r.h - 40;
  ui_.textIn({x, by - 14, w, 9}, std::string("Left to the dice: ") + oddsWord(odds) + " (" + num(odds * 100) + "%)", oddsColor(odds), 0);
  if (ui_.button({x, by, w, 16}, "FIGHT", true) || go) { briefing = brief(c_); wantBattle = true; changed = true; }
  const Rect dice{x, by + 19, half, 14}, leave{x + half + 10, by + 19, half, 14};
  if (ui_.hover(dice)) ui_.tip("Settled at once, without you. Heroes count for less than they do in your hands, and can be hurt.");
  if (ui_.hover(leave)) ui_.tip(b.defending() ? words("Give the district up. Everybody gets home.") : "Turn round. Nobody is hurt, and the night is over for them.");
  auto after = [&] { refresh(); morning(); if (c_.s.phase == Phase::Battle) district_ = c_.s.battle.at; changed = true; };
  if (ui_.button(dice, "Leave it to them")) { c_.settle(); after(); }
  else if (ui_.button(leave, b.defending() ? "Pull out" : "Turn back")) { c_.retreat(); after(); }
}

void WarMap::happening(Rect r) {
  const Happening* h = nullptr;
  for (auto& x : c_.rules.happenings) if (x.id == c_.s.happening) h = &x;
  if (!h) { c_.s.happening.clear(); return; }
  r.h = std::min(r.h, 70 + 32 * float(h->choices.size()));
  ui_.panel(r);
  const float x = r.x + 10, w = r.w - 20;
  ui_.textIn({x, r.y + 8, w, 10}, h->title, ink::Gold, 0);
  ui_.paragraph({x, r.y + 24, w, 0}, h->text, ink::Text);
  for (size_t i = 0; i < h->choices.size(); i++) {
    const float y = r.y + r.h - 32 * float(h->choices.size() - i) - 2;
    const Rect b{x, y, w, 28};
    const auto& c = h->choices[i];
    ui_.rect(b, ui_.hover(b) ? ink::Hot : ink::Field); ui_.frame(b, ui_.hover(b) ? ink::Gold : ink::Edge);
    ui_.text(b.x + 6, b.y + 5, c.label, ink::Text); ui_.text(b.x + 6, b.y + 16, c.text, ink::Dim);
    if (ui_.clicked(b)) { c_.answer(i); client_.audio().playUi("ui_select"); changed = true; return; }
  }
}

void WarMap::ending(Rect r) {
  r.h = std::min(r.h, 190.f);
  ui_.panel(r);
  const float x = r.x + 10, w = r.w - 20;
  const bool won = c_.s.phase == Phase::Won;
  ui_.textIn({x, r.y + 10, w, 10}, won ? words(c_.escaping() ? "THEY GOT AWAY" : c_.house().path == "rule" ? "THE CITY IS YOURS" : c_.rules.preset.goal == Preset::Unity ? "ONE TEAM" : "THE CITY IS SAFE") : words(c_.escaping() ? "THE LAST NIGHT" : "THE CITY IS LOST"), won ? ink::Gold : ink::Bad, 0);
  ui_.paragraph({x, r.y + 28, w, 0}, c_.s.ending, ink::Text);
  ui_.textIn({x, r.y + 62, w, 9}, many(c_.s.night - 1, "night") + ", " + many(c_.s.won, "battle") + " won and " + std::to_string(c_.s.lost) + " lost.", ink::Dim);
  for (int f = 0, y = 0; f < int(c_.rules.factions.size()); f++) if (c_.districtsOf(f)) { ui_.rect({x, r.y + 78 + float(y) * 11, 7, 7}, colorOf(f)); ui_.text(x + 11, r.y + 78 + float(y++) * 11, c_.nameOf(f) + ": " + many(c_.districtsOf(f), words("district")), ink::Text); }
  ui_.textIn({x, r.y + r.h - 38, w, 9}, "Levels and friendships stay with your heroes.", ink::Dim);
  // A win is a way to the next scale, with everybody who was there and some of what is left.
  const CampaignRules* more = won ? next() : nullptr;
  const float half = more ? (w - 6) / 2 : w;
  if (more) {
    const Rect b{x, r.y + r.h - 24, half, 17};
    const float sparks = std::min(20.f, c_.s.factions[kPlayer].sparks / 2);
    if (ui_.hover(b)) ui_.tip(more->blurb + " Your whole team comes along, with " + num(sparks) + " more sparks to start with.");
    if (ui_.button(b, "On to: " + more->name, true)) {
      std::vector<std::string> all;
      for (auto& h : c_.s.heroes) all.push_back(h.unit);
      const int rivals = c_.s.rivals, daring = c_.s.daring;
      const std::string way = c_.s.way;
      const uint32_t seed = 1 + hash2(int(c_.s.seed % 1000000u), c_.s.night, 7) % 1000000u;
      pick_ = scale_ + 1;
      start(all, seed, rivals, daring, sparks, way, c_.rules.preset.id, c_.side());
      return;
    }
  }
  if (ui_.button({x + w - half, r.y + r.h - 24, half, 17}, "A new campaign", !more)) { sheet_ = Sheet::New; step_ = 0; }
}

}  // namespace neo
