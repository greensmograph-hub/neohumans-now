// What the living city adds to the screen: the team's name, who is hurt and where, flashing lights,
// and the front page after a battle.
#include <cstdio>
#include "client/client.h"
#include "world/terrain.h"

namespace neo {
namespace {
const Color kInk = rgb(0xe8e6dc), kDim = rgb(0x98a09a), kAmber = rgb(0xe8b848), kGood = rgb(0x78d878), kBad = rgb(0xff8060);
const Color kPaper = rgb(0xece6d4), kPrint = rgb(0x1c1a18), kFaded = rgb(0x6a645c);
Color nameColor(float reputation) { return reputation < 38 ? rgb(0xe05840) : reputation < 60 ? rgb(0xe8c040) : rgb(0x60d0a0); }
std::string points(float p) { char s[16]; std::snprintf(s, sizeof s, "%+.1f", double(p)); return std::fabs(p) < .05f ? "0" : s; }
bool lies(const Unit& u) { return u.active && u.down && (u.citizen.role == Civic::Walker || u.citizen.role == Civic::Officer); }
std::vector<std::string> broken(const std::string& s, size_t columns) {
  std::vector<std::string> out(1);
  for (size_t at = 0, c; at < s.size(); at = c + 1) {
    c = std::min(s.find(' ', at), s.size());
    const std::string word = s.substr(at, c - at);
    if (!out.back().empty() && out.back().size() + 1 + word.size() > columns) out.emplace_back();
    out.back() += (out.back().empty() ? "" : " ") + word;
  }
  return out;
}
}  // namespace

// Top left: what the city thinks of the team, and what has just changed its mind.
void Client::drawCity() {
  const Game& g = *game_;
  if (!g.cityAwake()) return;
  const float u = ui_, x = 6 * u, y = (showPerf ? 68 : 6) * u, w = 132 * u;
  const Standing& s = g.standingNow();
  if (s.id != standingSeen_) {   // a banner when it changes, but not for how things stood at the start
    if (!standingSeen_.empty() && g.time > 2) { message(s.name); audio_.playUi("ui_banner", .7f); }
    standingSeen_ = s.id;
  }
  const float rep = g.record.reputation;
  shownName_ = shownName_ < 0 ? rep : approach(shownName_, rep, .12f);
  panel(x, y, w, 32 * u);
  label(x + 5 * u, y + 4 * u, s.name, nameColor(rep));
  const std::string n = std::to_string(int(rep + .5f));
  label(x + w - 5 * u - Renderer::textWidth(n, u), y + 4 * u, n, kDim);
  const Vec4 bar{x + 5 * u, y + 15 * u, w - 10 * u, 3 * u};
  r_->rect(bar.x, bar.y, bar.z, bar.w, rgb(0x282c2e));
  r_->rect(bar.x, bar.y, bar.z * shownName_ / 100, bar.w, nameColor(rep));
  for (auto& t : g.defs.city.standings) if (t.from > 0) r_->rect(bar.x + bar.z * t.from / 100, bar.y, std::max(1.f, u * .5f), bar.w, rgb(0x0c1114));
  label(x + 5 * u, y + 21 * u, "Damage " + dollars(g.tally.damage), g.tally.damage >= 8 ? kBad : kInk);
  const std::string saved = "Saved " + std::to_string(g.tally.saved);
  label(x + w - 5 * u - Renderer::textWidth(saved, u), y + 21 * u, saved, g.tally.saved ? kGood : kDim);
  float ly = y + 36 * u;
  for (auto i = g.tally.recent.rbegin(); i != g.tally.recent.rend(); ++i) {
    const float a = clamp01(i->age * 6) * clamp01((7 - i->age) * 1.5f);
    const std::string t = points(i->points) + "  " + i->text + (i->times > 1 && i->points > 0 ? " x" + std::to_string(i->times) : "");
    r_->rect(x, ly - u, Renderer::textWidth(t, u) + 10 * u, 10 * u, withAlpha(rgb(0x10161a), a * .7f));
    r_->text(x + 5 * u, ly, u, t, withAlpha(i->points < 0 ? kBad : kGood, a));
    ly += 11 * u;
  }
}

// A cross over everybody who needs a hand, with how far the helping has got.
void Client::drawHurt() {
  const float u = ui_;
  for (auto& p : game_->units) {
    if (!lies(p) || !r_->visible(p.pos, 1)) continue;
    const Vec2 at = r_->project(p.pos + Vec3{0, 1.5f, 0});
    const float bob = std::sin(time_ * 4 + float(p.id)) * 1.8f * u, s = 14 * u, x = std::round(at.x - s / 2), y = std::round(at.y - 18 * u + bob);
    const Color c = p.citizen.trapped ? rgb(0xe08020) : rgb(0xd83028);
    r_->rect(x - 1.2f * u, y - 1.2f * u, s + 2.4f * u, s + 2.4f * u, rgb(0x14100c, 230));
    r_->rect(x, y, s, s, rgb(0xf6f2ea));
    r_->rect(x + 5.4f * u, y + 2.5f * u, 3.2f * u, 9.f * u, c);
    r_->rect(x + 2.5f * u, y + 5.4f * u, 9.f * u, 3.2f * u, c);
    if (std::fabs(mx_ - at.x) < 20 * u && std::fabs(my_ - (y + s * .5f)) < 20 * u) { const std::string how = p.citizen.trapped ? "Trapped: stand by them" : "Hurt: stand by them"; label(at.x - Renderer::textWidth(how, u) / 2, y - 12 * u, how, kInk); }
    if (p.citizen.care > 0) {
      const float w = 26 * u, f = clamp01(p.citizen.care / (p.citizen.trapped ? kDigOut : kCareFor));
      r_->rect(at.x - w / 2 - u * .5f, y + s + 2.5f * u, w + u, 3.5f * u, rgb(0x080c0e, 215));
      r_->rect(at.x - w / 2, y + s + 3 * u, w * f, 2.5f * u, kGood);
    }
  }
}

void Client::drawCityDots(float x, float y, float k) {
  for (auto& p : game_->units) {
    if (!p.here() || p.aboard >= 0) continue;
    const float px = x + p.pos.x * k, py = y + p.pos.z * k;
    if (p.down && p.team == Team::Heroes && p.vitals.bleedOut > 0) {
      if (std::fmod(time_, .55f) > .38f) continue;
      const Color c = p.reviveProgress > 0 ? kGood : rgb(0xff4038);
      r_->rect(px - 2.8f * ui_, py - 1.f * ui_, 5.6f * ui_, 2.f * ui_, c);
      r_->rect(px - 1.f * ui_, py - 2.8f * ui_, 2.f * ui_, 5.6f * ui_, c);
    } else if (lies(p)) {
      if (std::fmod(time_, .8f) > .55f) continue;
      r_->rect(px - 2.5f * ui_, py - .9f * ui_, 5.f * ui_, 1.8f * ui_, rgb(0xffffff));
      r_->rect(px - .9f * ui_, py - 2.5f * ui_, 1.8f * ui_, 5.f * ui_, rgb(0xffffff));
    } else if (!p.down && (p.team == Team::Police || (p.citizen.role == Civic::Patrol && !p.riders.empty()))) {
      const float d = 1.8f * ui_;
      r_->rect(px - d / 2, py - d / 2, d, d, p.team == Team::Hunters ? rgb(0xff4a38) : rgb(0x6090ff));
    }
  }
}

// Lights and noises of cars with somebody in them.
void Client::driveBy(const Unit& u, UnitView& v, float dt) {
  if (u.riders.empty() && u.citizen.role != Civic::Patrol) return;
  if (u.citizen.role == Civic::Patrol && !u.down) {
    const bool red = std::fmod(time_ * 2.6f + float(u.id) * .3f, 1.f) < .5f;
    r_->light({u.pos + Vec3{0, 2.2f, 0}, 8, red ? Vec3{1.5f, .1f, .1f} : Vec3{.1f, .3f, 1.7f}});
    if (!u.riders.empty() && dt > 0 && (v.horn -= dt) <= 0) { v.horn = 1.9f; audio_.play("siren", u.pos, 1, 1, spatialFor(u.pos, u.vel)); }
  } else if (u.citizen.role == Civic::Traffic && dt > 0) {
    v.horn = u.citizen.wait > 2.5f ? v.horn + dt : 0;
    if (v.horn > 0 && v.horn <= dt) audio_.play("horn", u.pos, .7f, .9f + .2f * hash2f(u.id, 3), spatialFor(u.pos));
    if (v.horn > 6) v.horn = 0;
  }
}

// What the lights on this corner show: to those going east and west, and to the others.
void Client::signalTint(const Prop& p, ModelInstance& m) const {
  int i = 0, j = 0;
  for (int k = 1; k < 5; k++) if (std::fabs(Layout::streetX[k] - p.pos.x) < std::fabs(Layout::streetX[i] - p.pos.x)) i = k;
  for (int k = 1; k < 4; k++) if (std::fabs(Layout::streetZ[k] - p.pos.z) < std::fabs(Layout::streetZ[j] - p.pos.z)) j = k;
  const Signal s = signalAt(i, j, game_->time);
  const Color go = rgb(0x30f070), slow = rgb(0xffc020), stop = rgb(0xff2818);
  const bool off = p.lean != 0;
  m.tintA = off ? rgb(0x202020) : s == Signal::EastWest ? go : s == Signal::EastWestAmber ? slow : stop;
  m.tintB = off ? rgb(0x202020) : s == Signal::NorthSouth ? go : s == Signal::NorthSouthAmber ? slow : stop;
}

// The morning paper. Returns how tall it is; with draw off it only measures.
float Client::drawFrontPage(float x, float y, float w, bool draw) {
  const Game& g = *game_;
  if (g.headline.empty()) return 0;
  const float u = ui_, big = std::round(u * 1.5f);
  const auto lines = broken(g.headline, size_t((w - 20 * u) / (Renderer::textWidth("MMMMMMMMMM", big) / 10)));
  const float h = (17 + 31) * u + float(lines.size()) * 11 * big;
  if (!draw) return h;
  auto middle = [&](const std::string& s, float at, float k, Color c) { r_->text(std::round(x + (w - Renderer::textWidth(s, k)) / 2), at, k, s, c); };
  r_->rect(x + 2 * u, y + 2 * u, w, h, rgb(0, 110));
  r_->rect(x, y, w, h, kPaper);
  middle("THE MORNING LEDGER", y + 4 * u, u, kFaded);
  r_->rect(x + 6 * u, y + 13 * u, w - 12 * u, u * .5f, kFaded);
  float ly = y + 18 * u;
  for (auto& l : lines) { middle(l, ly, big, kPrint); ly += 11 * big; }
  r_->rect(x + 6 * u, ly, w - 12 * u, u * .5f, kFaded);
  char s[128];
  std::snprintf(s, sizeof s, "Saved %d.  Hurt by the team %d.  Damage %s of %s.", g.tally.saved, g.tally.hurt, dollars(g.tally.damage).c_str(), dollars(g.tally.all).c_str());
  middle(s, ly + 5 * u, u, kPrint);
  const float now = g.record.reputation, by = now - g.tally.before;
  std::snprintf(s, sizeof s, "The city's verdict: %s, %d (%+d)", g.standingNow().name.c_str(), int(now + .5f), int(now + .5f) - int(g.tally.before + .5f));
  middle(s, ly + 16 * u, u, by < 0 ? rgb(0xa02818) : rgb(0x1c6840));
  return h;
}

}  // namespace neo
