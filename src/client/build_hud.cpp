// What the screen shows while the heroes rebuild: the sites, what could go up on the empty lot, and packing up.
// The rules are in src/game/rebuild.cpp.
#include <cmath>
#include "client/client.h"

namespace neo {
namespace {
const Color kInk = rgb(0xe8e6dc), kDim = rgb(0x98a09a), kAmber = rgb(0xe8b848), kGood = rgb(0x78d878);
constexpr const char* kTrades[] = {"CLEARING", "RAISING", "POWER", "DONE"};
constexpr const char* kWho[] = {"strong heroes are quickest", "flyers are quickest", "electric heroes are quickest", ""};
const Color kTradeColor[] = {rgb(0xe0a050), rgb(0xf0e6c8), rgb(0x70e8ff), rgb(0x78d878)};
}  // namespace

// Over each site: its name, the three jobs, and how far they are.
void Client::drawSites() {
  const Game& g = *game_;
  const float u = ui_, k = std::max(1.f, std::round(u * .75f));
  for (size_t i = 0; i < g.sites.size(); i++) {
    const BuildSite& s = g.sites[i];
    if (s.whole()) continue;
    const Vec3 mid = s.middle();
    const Vec2 p = r_->project({mid.x, g.world.groundHeight(mid.x, mid.z) + 7, mid.z});
    if (p.x < -80 * u || p.x > float(w_) + 80 * u || p.y < 46 * u || p.y > float(h_) - 40 * u) continue;
    const int t = int(s.trade());
    const bool hot = int(i) == siteHover_;
    const std::string line = std::string(kTrades[t]) + (s.hands ? "  " + std::to_string(s.hands) + " at work" : "");
    const float w = std::max({70 * u, Renderer::textWidth(s.name, k) + 10 * u, Renderer::textWidth(line, k) + 10 * u}), x = std::round(p.x - w / 2), y = std::round(p.y);
    panel(x, y, w, 27 * u, hot);
    label(x + 5 * u, y + 3 * u, s.name, hot ? kAmber : kInk, .75f);
    label(x + 5 * u, y + 11 * u, line, kTradeColor[t], .75f);
    const float all = s.worth[0] + s.worth[1] + s.worth[2];
    float bx = x + 5 * u;
    for (int j = 0; j < 3; j++) if (s.worth[j] > 0) {
      const float bw = (w - 10 * u) * s.worth[j] / all;
      r_->rect(bx, y + 20 * u, bw - u, 3 * u, rgb(0x282c2e));
      r_->rect(bx, y + 20 * u, (bw - u) * s.done[j] / s.worth[j], 3 * u, kTradeColor[j]);
      bx += bw;
    }
  }
  if (siteHover_ >= 0 && mx_ > 0 && siteHover_ < int(g.sites.size()) && !selected_.empty()) label(mx_ + 10 * u, my_ + 8 * u, std::string("work here: ") + kWho[int(g.sites[size_t(siteHover_)].trade())], rgb(0x90ffc0));
}

// The buildings that could go up, and the way home.
void Client::drawOffers() {
  Game& g = *game_;
  const float u = ui_, W = float(w_);
  const float ks = std::max(1.f, std::round(u * .75f));
  if (g.outcome != Outcome::Playing) return;
  float y = 50 * u;
  {
    const std::string t = "Done for tonight";
    const float w = Renderer::textWidth(t, u) + 14 * u, x = (W - w) / 2;
    panel(x, y, w, 15 * u);
    label(x + 7 * u, y + 4 * u, t, kInk);
    buttons_.push_back({x, y, w, 15 * u, [this](bool) { Command c; c.type = Command::PackUp; game_->command(c); audio_.playUi("ui_select"); }});
    if (mx_ >= x && mx_ < x + w && my_ >= y && my_ < y + 15 * u) { const std::string tip = "Go home. What is done stays done."; const float tw = Renderer::textWidth(tip, ks) + 10 * u; panel((W - tw) / 2, y + 17 * u, tw, 13 * u); label((W - tw) / 2 + 5 * u, y + 20 * u, tip, kDim, .75f); }
  }
  if (!g.mayChoose()) { pickedWork_.clear(); return; }
  int open = 0;
  for (size_t i = 0; i < g.lots.size(); i++) open += g.lotOpen(int(i));
  const auto& offers = g.skirmish()->offers;
  int locked = 0;
  std::vector<const Skirmish::Offer*> can;
  for (auto& o : offers) if (o.why.empty()) can.push_back(&o); else locked++;
  const float w = 196 * u, row = 15 * u, x = W - w - 6 * u, h = 30 * u + float(can.size()) * row + (locked ? 11 * u : 0);
  panel(x, y, w, h, true);
  label(x + 6 * u, y + 5 * u, open > 1 ? "EMPTY LOTS" : "THE EMPTY LOT", kAmber);
  label(x + 6 * u, y + 16 * u, can.empty() ? "Nothing you can afford yet" : !pickedWork_.empty() ? "Now click the lot it goes on" : open > 1 ? "Pick a building, then a lot" : "Pick a building to put here", kDim, .75f);
  y += 26 * u;
  const Skirmish::Offer* over = nullptr;
  for (auto* o : can) {
    const bool hot = mx_ >= x && mx_ < x + w && my_ >= y && my_ < y + row;
    if (o->id == pickedWork_) r_->rect(x + 3 * u, y, w - 6 * u, row - u, rgb(0x5a4820));
    else if (hot) r_->rect(x + 3 * u, y, w - 6 * u, row - u, rgb(0x3c3422));
    if (hot) over = o;
    const Color c = o->path == "future" ? rgb(0x70e8ff) : o->path == "kin" ? rgb(0xf0c060) : o->path == "rule" ? rgb(0xf06050) : rgb(0x90e090);
    r_->rect(x + 6 * u, y + 3 * u, 4 * u, 8 * u, c);
    label(x + 14 * u, y + 3.5f * u, o->name, o->asked ? kGood : kInk);
    if (o->asked) label(x + 18 * u + Renderer::textWidth(o->name, u), y + 5 * u, "wanted here", kGood, .75f);
    const std::string cost = std::to_string(int(o->cost));
    label(x + w - 7 * u - Renderer::textWidth(cost, u), y + 3.5f * u, cost, kAmber);
    const std::string id = o->id;
    buttons_.push_back({x, y, w, row, [this, id, open](bool) { if (open > 1) { pickedWork_ = pickedWork_ == id ? "" : id; audio_.playUi("ui_select"); } else putHere(id, -1); }});
    y += row;
  }
  if (locked) label(x + 6 * u, y + 3 * u, std::to_string(locked) + " more to unlock", kDim, .75f);
  if (over) {
    const float tw = Renderer::textWidth(over->text, ks) + 12 * u, tx = std::max(4 * u, x - tw - 4 * u), ty = my_ - 6 * u;
    panel(tx, ty, tw, 14 * u);
    label(tx + 6 * u, ty + 4 * u, over->text, kInk, .75f);
  }
}

void Client::putHere(const std::string& work, int lot) {
  Command c;
  c.type = Command::Choose; c.word = work; c.order.prop = lot;
  game_->command(c);
  audio_.playUi("ui_power");
  pickedWork_.clear();
}

// The ground of every site, marked out in the street.
void Client::drawSiteMarks() {
  const Game& g = *game_;
  std::vector<Vertex3> v;
  auto edge = [&](Vec3 a, Vec3 b, Color c) {
    const Vec3 d = normalize(b - a), side = Vec3{d.z, 0, -d.x} * .14f;
    const float all = distXZ(a, b);
    for (float t = 0; t < all; t += 1.6f) {
      Vec3 p = a + d * t, q = a + d * std::min(t + 1, all);
      p.y = g.world.openHeight(p.x, p.z) + .12f; q.y = g.world.openHeight(q.x, q.z) + .12f;
      for (Vec3 e : {p - side, q - side, q + side, p - side, q + side, p + side}) v.push_back({e, c});
    }
  };
  auto box = [&](IVec3 lo, IVec3 hi, Color c) {
    const float x0 = float(lo.x) * kVoxel, x1 = float(hi.x + 1) * kVoxel, z0 = float(lo.z) * kVoxel, z1 = float(hi.z + 1) * kVoxel;
    edge({x0, 0, z0}, {x1, 0, z0}, c); edge({x1, 0, z0}, {x1, 0, z1}, c); edge({x1, 0, z1}, {x0, 0, z1}, c); edge({x0, 0, z1}, {x0, 0, z0}, c);
  };
  for (size_t i = 0; i < g.sites.size(); i++) if (!g.sites[i].whole()) box(g.sites[i].lo, g.sites[i].hi, withAlpha(kTradeColor[int(g.sites[i].trade())], int(i) == siteHover_ ? .9f : .5f));
  if (g.mayChoose()) for (size_t i = 0; i < g.lots.size(); i++) if (g.lotOpen(int(i))) { const Building& b = g.world.buildings[size_t(g.lots[i])]; box(b.lo, b.hi, withAlpha(!pickedWork_.empty() && int(i) == lotHover_ ? kAmber : kGood, pickedWork_.empty() ? .5f : .7f + .3f * std::sin(time_ * 7))); }
  if (!v.empty()) r_->overlay(v.data(), int(v.size()));
}

}  // namespace neo
