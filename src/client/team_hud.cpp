// What the team adds to the screen: speech, the choice of a perk, minions' card and orders, and the
// news after a battle. It also brings what a battle changed back into Client::record.
#include "client/client.h"

namespace neo {
namespace {
const Color kInk = rgb(0xe8e6dc), kDim = rgb(0x98a09a), kAmber = rgb(0xe8b848), kGood = rgb(0x78d878), kWarn = rgb(0xe8c040), kBad = rgb(0xe05840);

std::vector<std::string> wrapped(const std::string& s, size_t columns) {
  std::vector<std::string> out;
  std::string line;
  for (size_t at = 0, c; at < s.size(); at = c + 1) {
    c = std::min(s.find(' ', at), s.size());
    const std::string word = s.substr(at, c - at);
    if (!line.empty() && line.size() + 1 + word.size() > columns) { out.push_back(line); line.clear(); }
    line += (line.empty() ? "" : " ") + word;
  }
  if (!line.empty()) out.push_back(line);
  return out;
}
}  // namespace

// After every frame. A battle that was left half way changes nothing.
void Client::watchTeam(float dt) {
  reportAge_ += dt;
  Game& g = *game_;
  if (!counts_) return;
  const bool news = g.settled != settledSeen_;
  if (news) { settledSeen_ = g.settled; reportAge_ = 0; }
  size_t picks = 0;
  for (auto& [id, c] : g.record.careers) picks += c.perks.size();
  const bool late = g.outcome != Outcome::Playing && g.settled && picks != picksSeen_;   // chosen on the last screen
  picksSeen_ = picks;
  if ((!news && !late) || demo_) return;
  absorb(record, g.record);
  recordChanged = true;
}

bool Client::mayPick(const Unit& u) const {
  if (!counts_ || !u.here() || !u.def->hero || u.minion || u.team != Team::Heroes) return false;
  const Career& c = game_->record.of(u.def->id);
  const auto asked = picked_.find(u.id);
  return perksToPick(c) > 0 && (asked == picked_.end() || asked->second != c.perks.size());   // while paused, a choice waits for the next tick
}

void Client::openPerks(UnitId id) {
  if (perkFor_ >= 0) { closePerks(); return; }
  if (id < 0) for (auto& u : game_->units) if (id < 0 && mayPick(u)) id = u.id;
  if (id < 0) return;
  const Unit* u = &game_->units[size_t(id)];
  if (!mayPick(*u)) return;
  perkFor_ = id;
  pausedBefore_ = paused;
  paused = true;
  audio_.playUi("ui_select");
}
void Client::closePerks() { if (perkFor_ >= 0) { perkFor_ = -1; paused = pausedBefore_; } }

void Client::choosePerk(int which) {
  if (perkFor_ < 0) return;
  const Unit* u = &game_->units[size_t(perkFor_)];
  const Career& c = game_->record.of(u->def->id);
  if (which < 0 || which >= int(perkOffer(defs_.team, u->def->id, c).size())) return;
  picked_[u->id] = c.perks.size();
  Command pick;
  pick.type = Command::PickPerk; pick.units = {u->id}; pick.order.power = which;
  game_->command(pick);
  closePerks();
  audio_.playUi("ui_power");
}

std::vector<UnitId> Client::minions() const {
  std::vector<UnitId> v;
  for (auto& u : game_->units) if (u.active && !u.down && u.minion && u.team == Team::Heroes) v.push_back(u.id);
  return v;
}
void Client::selectMinions() {
  auto v = minions();
  if (v.empty()) return;
  if (v == selected_) wantFocus_ = game_->unit(v[0])->pos;
  select(std::move(v));
  audio_.playUi("ui_select");
}
// To the hero whose powers are showing, or back to their own leader.
void Client::callMinions() {
  const Unit* to = lead();
  Command c;
  c.type = Command::Follow; c.units = minions(); c.order.target = to && !to->minion ? to->id : -1;
  if (c.units.empty()) return;
  game_->command(c);
  if (to) pings_.push_back({to->pos, rgb(0x80ffb0), 0});
  audio_.playUi("ui_order_move");
}

void Client::drawSpeech() {
  const float u = ui_, W = float(w_), H = float(h_);
  if (game_->outcome != Outcome::Playing && bannerAge_ > 2.6f) return;   // the front page is up
  std::vector<Vec4> taken;
  for (auto& s : game_->speech) {
    const Unit* by = s.who >= 0 && s.who < int(game_->units.size()) ? &game_->units[size_t(s.who)] : nullptr;
    if (!by || !by->here()) continue;
    const Unit* who = by->aboard >= 0 ? game_->machineOf(*by) : by;   // from the driver's window
    const auto lines = wrapped(s.text, 30);
    float w = Renderer::textWidth(by->def->name, u);
    for (auto& l : lines) w = std::max(w, Renderer::textWidth(l, u));
    w += 12 * u;
    const float h = (float(lines.size()) * 10 + 15) * u;
    const Vec2 p = r_->project(who->pos + Vec3{0, who->height + .45f * who->scale.ratio, 0});
    const bool seen = p.x > 0 && p.x < W && p.y > 0 && p.y < H - 60 * u;
    const float x = std::round(std::clamp(p.x - w / 2, 6 * u, W - w - 6 * u));
    float y = std::round(std::clamp(p.y - h - 16 * u, 66 * u, H - 150 * u - h));
    for (int pass = 0; pass < 2; pass++) for (auto& t : taken) if (x < t.x + t.z && x + w > t.x && y < t.y + t.w && y + h > t.y) y = t.y + t.w + 4 * u;
    taken.push_back({x, y, w, h});
    const float in = clamp01(s.age * 6), a = in * clamp01((s.length() - s.age) * 4);
    const Color paper = withAlpha(rgb(0xf4f0e0, 240), a * .94f), ink = withAlpha(rgb(0x1c1814), a);
    r_->rect(x - u, y - u, w + 2 * u, h + 2 * u, ink);
    r_->rect(x, y, w, h, paper);
    if (seen && p.y > y + h) { const float tx = std::clamp(p.x, x + 8 * u, x + w - 8 * u); r_->triangle({tx - 4 * u, y + h}, {tx + 4 * u, y + h}, {tx, y + h + 6 * u}, paper); }
    r_->text(x + 6 * u, y + 3 * u, u, by->def->name, withAlpha(rgb(0xa03820), a));
    for (size_t i = 0; i < lines.size(); i++) r_->text(x + 6 * u, y + (13 + float(i) * 10) * u, u, lines[i], ink);
  }
}

// On top of a hero's card: the level, what hurts, and a button when there is something to choose.
void Client::drawCardExtras(const Unit& t, float x, float y, float w) {
  if (!counts_) return;
  const float u = ui_;
  const Career& c = game_->record.of(t.def->id);
  const int level = levelOf(c);
  const std::string l = "Lv " + std::to_string(level);
  label(x + w - 4 * u - Renderer::textWidth(l, std::max(1.f, std::round(u * .75f))), y + 5 * u, l, kAmber, .75f);
  const float far = level >= kTopLevel ? 1 : (c.xp - xpForLevel(level)) / (xpForLevel(level + 1) - xpForLevel(level));
  r_->rect(x + 31 * u, y + 30 * u, w - 35 * u, u, rgb(0x2c2818));
  r_->rect(x + 31 * u, y + 30 * u, (w - 35 * u) * clamp01(far), u, kAmber);
  const size_t hurts = t.down ? 0 : game_->rules->injuries(t.combat).size();
  for (size_t i = 0; i < std::min<size_t>(hurts, 3); i++) {   // a small red cross for each injury
    const float cx = x + (5 + float(i) * 8) * u, cy = y + 22 * u;
    r_->rect(cx, cy, 7 * u, 7 * u, rgb(0xf0ece0)); r_->rect(cx + 3 * u, cy + u, u, 5 * u, kBad); r_->rect(cx + u, cy + 3 * u, 5 * u, u, kBad);
  }
  if (!mayPick(t)) return;
  const float by = y - 13 * u, glow = .5f + .5f * std::sin(time_ * 5);
  const bool over = mx_ >= x && mx_ < x + w && my_ >= by && my_ < by + 12 * u;
  r_->rect(x, by, w, 12 * u, over ? rgb(0xc89220) : mix(rgb(0x6a4c10), rgb(0xa87818), glow));
  r_->rect(x, by, w, u, kAmber);
  const std::string txt = "LEVEL UP! Click/" + keyOf(Action::LevelUp);
  const float ks = std::max(1.f, std::round(u * .75f));
  label(x + (w - Renderer::textWidth(txt, ks)) / 2, by + 3 * u, txt, rgb(0xffffff), .75f);
  const UnitId id = t.id;
  buttons_.push_back({x, by, w, 12 * u, [this, id](bool) { openPerks(id); }});
}

void Client::drawMinionCard(float x, float y, float w, float h) {
  const float u = ui_;
  const Unit* face = nullptr;
  float health = 0, most = 0;
  int up = 0, all = 0;
  bool posted = false, chosen = false;
  for (auto& m : game_->units) if (m.here() && m.minion && m.team == Team::Heroes) {
    all++;
    const Vitals v = game_->vitals(m);
    most += v.maxHealth;
    if (m.down) { if (!face) face = &m; continue; }
    if (!face || face->down) face = &m;
    up++; health += v.health; posted |= m.posted || m.held;
    chosen |= std::find(selected_.begin(), selected_.end(), m.id) != selected_.end();
  }
  if (!face) return;
  panel(x, y, w, h, chosen && lead() && lead()->minion);
  if (chosen) r_->rect(x, y, w, 1.5f * u, kAmber);
  drawPortrait(*face, x + 4 * u, y + 5 * u, 24 * u);
  if (!up) r_->rect(x + 4 * u, y + 5 * u, 24 * u, 24 * u, rgb(0x400808, 170));
  label(x + 31 * u, y + 5 * u, keyOf(Action::Minions) + "  " + std::to_string(up) + " of " + std::to_string(all), kAmber, .75f);
  const Crew* crew = face->crew ? defs_.team.crew(game_->record.crew) : nullptr;
  std::string name = crew ? crew->name : "Helpers";
  if (const size_t sp = name.find(' '); sp != std::string::npos) name[sp] = '\n';
  label(x + 31 * u, y + 12 * u, name, up ? kInk : kBad, .75f);
  const float f = health / std::max(most, 1.f);
  r_->rect(x + 4 * u, y + 32 * u, w - 8 * u, 3 * u, rgb(0x282c2e));
  r_->rect(x + 4 * u, y + 32 * u, (w - 8 * u) * f, 3 * u, f > .6f ? kGood : f > .3f ? kWarn : kBad);
  buttons_.push_back({x, y, w, h, [this](bool) { selectMinions(); }});
  if (posted) {   // somewhere by themselves: a way to call them back
    const float by = y - 13 * u;
    r_->rect(x, by, w, 12 * u, rgb(0x1c4a54));
    label(x + 4 * u, by + 2 * u, "CALL BACK: " + keyOf(Action::CallMinions), kInk);
    buttons_.push_back({x, by, w, 12 * u, [this](bool) { callMinions(); }});
  }
}

// Returns the height used. Drawn on the last screen, and beside the fight between two chapters.
float Client::drawReport(float x, float y, size_t most) {
  const auto& news = game_->report;
  for (size_t i = 0; i < std::min(news.size(), most); i++) label(x, y + float(i) * 11 * ui_, i + 1 == most && news.size() > most ? "And more: see Team in the menu" : news[i].text, news[i].bad ? rgb(0xff9070) : kGood);
  return float(std::min(news.size(), most)) * 11 * ui_;
}
float Client::reportWidth() const { float w = 0; for (auto& n : game_->report) w = std::max(w, Renderer::textWidth(n.text, ui_)); return w; }

void Client::drawChapterNews() {
  if (!counts_ || game_->outcome != Outcome::Playing || reportAge_ > 11) return;
  float y = 84 * ui_;
  if (const float w = 336 * ui_; !game_->headline.empty() && game_->settled) y += drawFrontPage(float(w_) - w - 6 * ui_, y, w, true) + 6 * ui_;
  if (game_->report.empty()) return;
  const float w = reportWidth() + 20 * ui_, x = float(w_) - w - 6 * ui_;
  panel(x, y, w, (float(std::min<size_t>(game_->report.size(), 6)) * 11 + 9) * ui_);
  drawReport(x + 10 * ui_, y + 5 * ui_, 6);
}

void Client::drawPerkChoice() {
  const Unit* t = &game_->units[size_t(perkFor_)];
  const Career& c = game_->record.of(t->def->id);
  const auto offer = perkOffer(defs_.team, t->def->id, c);
  const float u = ui_, W = float(w_), H = float(h_), bw = 142 * u, gap = 6 * u, n = float(offer.size()), w = n * (bw + gap) - gap + 20 * u, h = 112 * u, x = (W - w) / 2, y = (H - h) / 2 - 10 * u;
  buttons_.clear();                                            // nothing behind it can be pressed
  buttons_.push_back({0, 0, W, H, [this](bool) { closePerks(); }});
  r_->rect(0, 0, W, H, rgb(0x080c10, 120));
  panel(x, y, w, h, true);
  buttons_.push_back({x, y, w, h, nullptr});
  drawPortrait(*t, x + 10 * u, y + 8 * u, 22 * u);
  label(x + 38 * u, y + 9 * u, t->def->name + " is now level " + std::to_string(levelOf(c)), kAmber);
  label(x + 38 * u, y + 20 * u, "Click a perk below to level up. It stays for good.", kInk);
  for (size_t i = 0; i < offer.size(); i++) {
    const float bx = x + 10 * u + float(i) * (bw + gap), by = y + 36 * u, bh = h - 56 * u;
    const bool on = mx_ >= bx && mx_ < bx + bw && my_ >= by && my_ < by + bh;
    r_->rect(bx, by, bw, bh, on ? rgb(0x4a3c18) : rgb(0x1e272c));
    r_->rect(bx, by, bw, u, on ? kAmber : rgb(0x4a5456));
    label(bx + 6 * u, by + 6 * u, std::to_string(i + 1) + "  " + offer[i]->name, kInk);
    const auto lines = wrapped(offer[i]->text, 21);
    for (size_t k = 0; k < lines.size(); k++) label(bx + 6 * u, by + (19 + float(k) * 10) * u, lines[k], kDim);
    buttons_.push_back({bx, by, bw, bh, [this, i](bool) { choosePerk(int(i)); }});
  }
  const std::string later = "Click a card or press 1 2 3 to level up  |  Esc for later";
  label(x + (w - Renderer::textWidth(later, u)) / 2, y + h - 14 * u, later, kDim);
}

}  // namespace neo
