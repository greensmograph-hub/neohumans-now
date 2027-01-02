// The interface: dark translucent panels with thin amber corners, drawn at full resolution.
#include <cstdio>
#include "client/client.h"
#include "world/terrain.h"

namespace neo {
namespace {
const Color kInk = rgb(0xe8e6dc), kDim = rgb(0x98a09a), kAmber = rgb(0xe8b848), kBack = rgb(0x10161a, 214), kEdge = rgb(0x4a5456, 200);
const Color kGood = rgb(0x78d878), kWarn = rgb(0xe8c040), kBad = rgb(0xe05840);
Color healthColor(float f) { return f > .6f ? kGood : f > .3f ? kWarn : kBad; }
std::string upper(std::string s) { for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; }
}  // namespace

void Client::panel(float x, float y, float w, float h, bool accent) {
  const float p = ui_ * .5f;
  r_->rect(x, y, w, h, kBack);
  for (auto& e : {Vec4{x, y, w, p}, Vec4{x, y + h - p, w, p}, Vec4{x, y, p, h}, Vec4{x + w - p, y, p, h}}) r_->rect(e.x, e.y, e.z, e.w, kEdge);
  if (!accent) return;
  const float c = 5 * ui_, t = ui_;
  for (float sx : {0.f, 1.f}) for (float sy : {0.f, 1.f}) { r_->rect(x + sx * (w - c), y + sy * (h - t), c, t, kAmber); r_->rect(x + sx * (w - t), y + sy * (h - c), t, c, kAmber); }
}
void Client::label(float x, float y, const std::string& s, Color c, float scale) { const float k = std::max(1.f, std::round(ui_ * scale)); r_->text(x + k * .5f, y + k * .5f, k, s, rgb(0, 150)); r_->text(x, y, k, s, c); }

// A strip at a time, so that no frame has to wait for the whole map.
void Client::refreshMinimap(bool all) {
  constexpr int N = 128, kStrip = 8;
  const World& w = game_->world;
  if (mini_.size() != N * N) { mini_.assign(N * N, {}); all = true; }
  if (all) miniRow_ = 0;
  const int from = miniRow_, to = all ? N : from + kStrip;
  miniRow_ = to % N;
  static const uint32_t ground[] = {0x4a5a30, 0x6a6840, 0x6a5638, 0xa8966a, 0x6a645c, 0x3a3c40, 0x8a867c, 0x8a867c, 0x8a867c, 0x8c8474, 0x76736c, 0x2a2624,
                                   0x4c6a2c, 0x4e4428, 0xdfe6ee, 0xcf9a5c, 0x9c5a3c, 0x7d7a72,
                                   0x2f4a20, 0x7a5430, 0x4a2858, 0xa0502c, 0x59626c, 0x2a5a68, 0x8a9870, 0x8cc0c0, 0x4a4c48, 0x6a6f80};
  static_assert(std::size(ground) == size_t(Ground::Count));
  for (int z = from; z < to; z++) for (int x = 0; x < N; x++) {
    const float fx = (float(x) + .5f) * 2, fz = (float(z) + .5f) * 2;
    const float h = w.groundHeight(fx, fz), top = w.voxels.topBelow(fx, 60, fz);
    Color c = rgb(ground[int(w.groundType(fx, fz))]);
    if (h < kWaterLevel) c = mix(rgb(0x2f7f88), rgb(0x143a58), clamp01((kWaterLevel - h) / 12));
    else if (top > h + 1.2f) c = mix(rgb(0x9a9488), rgb(0xd8d2c4), clamp01((top - h) / 30));
    else c = mix(c, rgb(0xffffff), clamp01((h - kCityLevel) / 60));
    mini_[size_t(z * N + x)] = c;
  }
  r_->setMinimap(mini_, N, N);
  miniAge_ = 0;
}

void Client::drawMinimap(float x, float y, float s) {
  if ((miniAge_ += .016f) > .09f) refreshMinimap(miniAge_ > 50);
  miniX_ = x; miniY_ = y; miniS_ = s;
  panel(x - 3 * ui_, y - 3 * ui_, s + 6 * ui_, s + 6 * ui_, true);
  Vec2 p[4] = {{x, y}, {x + s, y}, {x + s, y + s}, {x, y + s}}, uv[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  r_->minimapQuad(p, uv);
  const float k = s / kWorldSize;
  drawCityDots(x, y, k);
  for (auto& u : game_->units) {
    if (!u.active || u.down || u.team == Team::Civilians || u.team == Team::Police) continue;
    const float d = (u.def->boss ? 4.f : u.team == Team::Heroes && !u.minion ? 2.5f : 1.5f) * ui_;
    const Color c = u.team == Team::Heroes ? rgb(0x70e8ff) : u.def->boss && std::fmod(time_, .75f) < .3f ? rgb(0xffffff) : rgb(0xff4a38);
    r_->rect(x + u.pos.x * k - d / 2, y + u.pos.z * k - d / 2, d, d, c);
  }
  for (auto& m : game_->markers) {
    const float d = (3.5f + 1.5f * std::sin(time_ * 5)) * ui_, px = x + m.at.x * k, py = y + m.at.z * k;
    const Color c = m.guard ? rgb(0x70e8ff) : rgb(0xffc040);
    for (auto& e : {Vec4{px - d, py - d, 2 * d, ui_}, Vec4{px - d, py + d - ui_, 2 * d, ui_}, Vec4{px - d, py - d, ui_, 2 * d}, Vec4{px + d - ui_, py - d, ui_, 2 * d}}) r_->rect(e.x, e.y, e.z, e.w, c);
  }
  // What the camera sees.
  const Vec3 fwd = normalize(Vec3{-cam_.back.x, 0, -cam_.back.z}) * (cam_.halfH / std::sin(cam_.pitch)), side = cam_.right * cam_.halfW;
  const Vec3 c[4] = {cam_.focus - side + fwd, cam_.focus + side + fwd, cam_.focus + side - fwd, cam_.focus - side - fwd};
  auto at = [&](Vec3 q) { return Vec2{x + std::clamp(q.x * k, 0.f, s), y + std::clamp(q.z * k, 0.f, s)}; };
  for (int i = 0; i < 4; i++) r_->line(at(c[i]), at(c[(i + 1) & 3]), ui_ * .7f, rgb(0xffffff, 210));
}

// A small bust in the character's own colours.
void Client::drawPortrait(const Unit& u, float x, float y, float s) {
  if (const BeastKind* k = creatureOf(*u.def)) { drawBeastFace(*r_, k->recipe, x, y, s); return; }
  const Look& l = looks_.forUnit(*r_, *u.def);
  const Costume& c = l.costume;
  const float k = s / 16;
  const int m = c.maskStyle;
  const bool covered = m == 2 || m == 3 || m == 6 || m == 7 || m == 10 || m == 11, closed = m == 3 || m == 6 || m == 7;
  auto b = [&](float a, float bb, float w, float h, Color col) { r_->rect(x + a * k, y + bb * k, w * k, h * k, col); };
  b(0, 0, 16, 16, mix(c.accent, rgb(0x182024), .78f));
  if (l.cape) b(1, 10, 14, 6, l.capeColor);
  b(2, 11, 12, 5, c.torso);
  if (c.pattern == 1) { b(2, 11, 2, 5, c.legs); b(12, 11, 2, 5, c.legs); }
  if (c.pattern == 2) b(7, 11, 2, 5, c.accent);
  if (c.pattern == 3) b(8, 11, 6, 5, c.legs);
  b(7, 13, 2, 2, c.accent);
  if (l.rig->body < 0) {   // a machine or a monster: a blunt head with lit eyes
    b(3, 2, 10, 9, c.torso); b(4, 8, 8, 3, mix(c.torso, rgb(0), .35f));
    b(4.5f, 5, 2.4f, 1.3f, c.accent); b(9.1f, 5, 2.4f, 1.3f, c.accent);
    return;
  }
  b(6, 9, 4, 3, closed ? c.mask : mix(c.skin, rgb(0), .2f));
  const std::string hair = u.def->look.str("hair_style");
  const bool bare = hair.empty() || hair == "none" || hair == "bald" || covered;
  if (hair == "big" && !covered) { b(2, 0, 12, 9, c.hair); b(1, 2, 14, 5, c.hair); }
  if (!covered && (hair == "long" || hair == "wavy" || hair == "bob" || hair == "locs" || hair == "braids" || hair == "twin tails")) b(3, 2, 10, 10, c.hair);
  b(5, 3, 6, 7, covered ? c.mask : c.skin);
  if (!bare) b(4, 1, 8, 3, c.hair);
  if (m == 1 || m == 4 || m == 8 || m == 9) b(4, 5, 8, 2, c.mask);
  if (covered && !closed) { b(4, 2, 8, 5, c.mask); b(5, 7, 6, 3, c.skin); }
  b(6, 5.5f, 1.4f, 1, c.maskStyle ? rgb(0xffffff) : rgb(0x181818));
  b(8.8f, 5.5f, 1.4f, 1, c.maskStyle ? rgb(0xffffff) : rgb(0x181818));
  if (m == 5) b(5, 7, 6, 3, c.mask); else if (!closed) b(7, 8.4f, 2, .6f, mix(c.skin, rgb(0x601010), .5f));
}

void Client::drawUnitTags() {
  const float u1 = ui_;
  for (auto& u : game_->units) {
    if (!u.active || u.team == Team::Civilians || (!u.down && u.team == Team::Police && u.vitals.health > u.vitals.maxHealth * .99f) || !r_->visible(u.pos, 1)) continue;
    const Vitals vit = game_->vitals(u);
    if (u.down) {
      if (u.team == Team::Heroes && vit.bleedOut > 0) {
        const Vec2 p = r_->project(u.pos + Vec3{0, 1.15f * u.scale.ratio, 0});
        const bool saving = u.reviveProgress > 0;
        const bool urgent = vit.bleedOut < 8.f;
        const float pulse = .5f + .5f * std::sin(time_ * (urgent ? 12.f : 5.5f));
        const float bob = std::sin(time_ * 5.f + float(u.id)) * 1.8f * u1;

        // Special heroic medkit badge (pulsing red + gold trim, or green while reviving) above the countdown bar.
        const float s = 15.f * u1;
        const float bx = std::round(p.x - s / 2), by = std::round(p.y - 24.f * u1 + bob);
        const Color rim = saving ? kGood : mix(rgb(0xff3028), kAmber, pulse);
        const Color fill = saving ? rgb(0x208844) : mix(rgb(0x9c1814), rgb(0xe42a22), pulse);
        r_->rect(bx - 1.5f * u1, by - 1.5f * u1, s + 3.f * u1, s + 3.f * u1, rgb(0x100c0c, 235));
        r_->rect(bx - .75f * u1, by - .75f * u1, s + 1.5f * u1, s + 1.5f * u1, rim);
        r_->rect(bx, by, s, s, fill);
        r_->rect(bx + 5.75f * u1, by + 2.5f * u1, 3.5f * u1, 10.f * u1, rgb(0xf8f6f0));
        r_->rect(bx + 2.5f * u1, by + 5.75f * u1, 10.f * u1, 3.5f * u1, rgb(0xf8f6f0));

        // Countdown label + bar right below the medkit badge.
        const float w = 32.f * u1, h = 3.f * u1;
        const float x = std::round(p.x - w / 2), y = std::round(by + s + 10.5f * u1);
        const float frac = clamp01(vit.bleedOut / std::max(vit.bleedOutMax, 1.f));
        r_->rect(x - u1 * .5f, y - u1 * .5f, w + u1, h + u1, rgb(0x080c0e, 230));
        r_->rect(x, y, w * frac, h, mix(kBad, kWarn, frac));
        if (saving) {
          r_->rect(x, y + h + u1 * .5f, w * clamp01(u.reviveProgress / 2.5f), u1 * 1.8f, kGood);
        }
        char buf[32];
        if (saving) std::snprintf(buf, sizeof buf, "REVIVING %ds", int(std::ceil(vit.bleedOut)));
        else std::snprintf(buf, sizeof buf, "DOWN %ds", int(std::ceil(vit.bleedOut)));
        const float k = std::max(1.f, std::round(u1 * .9f));
        r_->text(std::round(p.x - Renderer::textWidth(buf, k) / 2), y - 9.5f * k, k, buf, saving ? kGood : mix(rgb(0xff6858), rgb(0xffe898), pulse));
      }
      continue;
    }
    UnitView& v = views_[u.id];
    const float f = vit.health / vit.maxHealth;
    v.shownHealth = lerp(v.shownHealth, f, .12f);
    const Vec2 p = r_->project(u.pos + Vec3{0, u.height + .45f * u.scale.ratio, 0});
    const bool mate = u.team == Team::Heroes, chosen = std::find(selected_.begin(), selected_.end(), u.id) != selected_.end(), hero = mate && !u.minion;
    if (hero || (mate && chosen) || f < .999f || u.id == hover_) {
      const float w = (hero ? 24.f : u.def->boss ? 46.f : 15.f) * u1, h = 2 * u1;
      const float x = std::round(p.x - w / 2), y = std::round(p.y - h);
      r_->rect(x - u1 * .5f, y - u1 * .5f, w + u1, h + u1, rgb(0x080c0e, 200));
      r_->rect(x, y, w * v.shownHealth, h, rgb(0xfff0c0, 220));
      r_->rect(x, y, w * f, h, mate ? healthColor(f) : u.team == Team::Police ? rgb(0x6090ff) : rgb(0xe05840));
      if (hero) {
        r_->rect(x, y + h + u1 * .5f, w * vit.energy / vit.maxEnergy, u1, rgb(0x60b0e8));
        if (chosen || zoom_ > 7) { const float k = std::max(1.f, std::round(u1 * .75f)); const std::string n = u.machine() && !u.riders.empty() ? game_->driver(&u)->def->name : u.def->name; r_->text(std::round(p.x - Renderer::textWidth(n, k) / 2), y - 9 * k, k, n, chosen ? kAmber : kInk); }
      }
    }
    if (v.alertAge < 1.1f) { const float k = std::round(u1 * (1.6f + std::max(0.f, .25f - v.alertAge) * 6)); r_->text(p.x - 3 * k, p.y - 14 * u1 - 6 * k, k, v.alertMark, v.alertMark == "!" ? rgb(0xff5040) : rgb(0xffe060)); }
    else if (u.alert == Alert::Curious) r_->text(p.x - 3 * u1, p.y - 12 * u1, u1, "?", rgb(0xffe060));
  }
}

// Supreme Commander style: far out, figures become symbols that stay the same size.
void Client::drawIcons() {
  const float fade = clamp01((4.6f - zoom_) / .8f);
  if (fade <= 0) return;
  for (auto& u : game_->units) {
    if (!u.active || u.down || u.team == Team::Civilians || !r_->visible(u.pos, 1)) continue;
    const Vec2 p = r_->project(u.chest());
    const bool hero = u.team == Team::Heroes, chosen = std::find(selected_.begin(), selected_.end(), u.id) != selected_.end();
    const Color c = withAlpha(hero ? rgb(0x70e0ff) : u.team == Team::Police ? rgb(0x6090ff) : rgb(0xff5040), fade), e = withAlpha(chosen ? rgb(0xffe070) : rgb(0x081014), fade);
    auto shape = [&](float s, Color col) {
      if (u.def->boss) { r_->triangle({p.x - s, p.y}, {p.x - s * .5f, p.y - s}, {p.x + s * .5f, p.y - s}, col); r_->triangle({p.x - s, p.y}, {p.x + s * .5f, p.y - s}, {p.x + s, p.y}, col); r_->triangle({p.x - s, p.y}, {p.x + s, p.y}, {p.x + s * .5f, p.y + s}, col); r_->triangle({p.x - s, p.y}, {p.x + s * .5f, p.y + s}, {p.x - s * .5f, p.y + s}, col); }
      else if (u.def->flies) r_->triangle({p.x, p.y - s}, {p.x + s, p.y + s * .8f}, {p.x - s, p.y + s * .8f}, col);
      else if (hero && !u.minion) { r_->triangle({p.x - s, p.y}, {p.x, p.y - s}, {p.x + s, p.y}, col); r_->triangle({p.x - s, p.y}, {p.x + s, p.y}, {p.x, p.y + s}, col); }
      else r_->rect(p.x - s * .7f, p.y - s * .7f, s * 1.4f, s * 1.4f, col);
    };
    const float s = (u.def->boss ? 11.f : hero && !u.minion ? 6.5f : 3.6f) * ui_;
    shape(s + 1.5f * ui_, e);
    shape(s, c);
  }
}

void Client::drawHud() {
  const float u = ui_, W = float(w_), H = float(h_);
  buttons_.clear();
  Game& g = *game_;
  drawIcons();
  drawHurt();
  if (!strategic()) drawUnitTags();

  // Comic lettering and numbers.
  const float dt = paused ? 0 : .0167f;
  for (auto& p : popups_) {
    p.age += dt;
    Vec2 s = r_->project(p.pos);
    const float t = p.age / p.life;
    if (p.comic) {
      const float pop = t < .12f ? .5f + t / .12f * .75f : 1.25f - std::min((t - .12f) * 2, .25f);
      const float k = std::max(1.f, std::round(u * 1.7f * p.size * pop)), a = 1 - smoothstep(.7f, 1, t);
      s.x -= Renderer::textWidth(p.text, k) / 2; s.y -= 8 * k + t * 10 * u;
      const float o = std::max(1.f, std::round(k * .6f));
      for (Vec2 d : {Vec2{-o, 0}, {o, 0}, {0, -o}, {0, o}, {-o, -o}, {o, o}, {o * 2, o * 2}}) r_->text(s.x + d.x, s.y + d.y, k, p.text, withAlpha(rgb(0x14100c), a), p.tilt * 3);
      r_->text(s.x, s.y, k, p.text, withAlpha(mix(p.color, rgb(0xfff060), .35f), a), p.tilt * 3);
    } else {
      const float k = std::max(1.f, std::round(u * .75f * p.size));
      r_->text(s.x + p.drift.x * t * u * .5f - Renderer::textWidth(p.text, k) / 2, s.y + (p.drift.y * t + 40 * t * t) * u * .5f, k, p.text, withAlpha(p.color, 1 - t * t));
    }
  }
  popups_.erase(std::remove_if(popups_.begin(), popups_.end(), [](const Popup& p) { return p.age > p.life; }), popups_.end());

  drawSpeech();

  if (dragging_) {
    const float x0 = std::min(dragFrom_.x, mx_), x1 = std::max(dragFrom_.x, mx_), y0 = std::min(dragFrom_.y, my_), y1 = std::max(dragFrom_.y, my_);
    r_->rect(x0, y0, x1 - x0, y1 - y0, rgb(0xffe080, 34));
    for (auto& e : {Vec4{x0, y0, x1 - x0, u}, Vec4{x0, y1 - u, x1 - x0, u}, Vec4{x0, y0, u, y1 - y0}, Vec4{x1 - u, y0, u, y1 - y0}}) r_->rect(e.x, e.y, e.z, e.w, kAmber);
  }

  // Arrows at the edge of the screen for markers out of view.
  for (auto& m : g.markers) {
    const Vec2 p = r_->project({m.at.x, g.world.openHeight(m.at.x, m.at.z) + 1, m.at.z});
    const float side = 130 * u, top = 70 * u, bottom = H - 70 * u;
    if (p.x > 0 && p.x < W && p.y > 0 && p.y < H) continue;
    const Vec2 mid{W / 2, H / 2}, d{p.x - mid.x, p.y - mid.y};
    const float fit = std::min((W / 2 - side) / std::max(std::fabs(d.x), 1.f), (d.y < 0 ? mid.y - top : bottom - mid.y) / std::max(std::fabs(d.y), 1.f));
    const Vec2 at{mid.x + d.x * fit, mid.y + d.y * fit}, n = d * (1 / std::max(length(d), 1.f)), s{-n.y, n.x};
    const Color c = m.guard ? rgb(0x70e8ff) : rgb(0xffc040);
    auto arrow = [&](float z, Color col) { r_->triangle(at + n * z, at - n * (z * .6f) + s * (z * .7f), at - n * (z * .6f) - s * (z * .7f), col); };
    arrow(11 * u, rgb(0x081014, 220));
    arrow(8 * u, c);
  }

  // Objective. A lesson has a page of its own instead.
  const bool story = g.inStory();
  if (!g.inTraining()) {
    std::string progress = g.progress;
    if (const size_t at = progress.find("{smash}"); at != std::string::npos) progress.replace(at, 7, keyOf(Action::ForceFire));
    const float w = std::max(std::max(Renderer::textWidth(g.objective, u), Renderer::textWidth(progress, u)) + 24 * u, 150 * u), x = (W - w) / 2, y = 6 * u;
    panel(x, y, w, (progress.empty() ? 28 : 39) * u, true);
    if (!progress.empty()) label(x + 12 * u, y + 28 * u, progress, kAmber);
    label(x + 12 * u, y + 6 * u, g.objective, kInk);
    int foes = 0;
    for (auto& o : g.units) foes += o.active && !o.down && hostile(Team::Heroes, o.team) && o.team != Team::Hunters;
    char buf[64];
    const int clock = int(story ? g.storyTime : g.time);
    if (story) std::snprintf(buf, sizeof buf, "Issue %d of %d   %02d:%02d%s", std::min(g.stage + 1, int(g.defs.story.size())), int(g.defs.story.size()), clock / 60, clock % 60, paused ? "   PAUSED" : "");
    else std::snprintf(buf, sizeof buf, "%02d:%02d   Hostiles %d%s", clock / 60, clock % 60, foes, paused ? "   PAUSED" : "");
    label(x + 12 * u, y + 17 * u, buf, paused ? kAmber : kDim);
  }
  // Boss bar.
  float by = (g.progress.empty() ? 42 : 53) * u;
  for (auto& o : g.units) {
    if (!o.active || o.down || !o.def->boss) continue;
    const Vitals v = g.vitals(o);
    const float w = 220 * u, x = (W - w) / 2;
    panel(x, by, w, 18 * u);
    label(x + 5 * u, by + 3 * u, upper(o.def->name) + "  " + o.def->role, rgb(0xff9070));
    r_->rect(x + 5 * u, by + 12 * u, w - 10 * u, 3 * u, rgb(0x301814));
    r_->rect(x + 5 * u, by + 12 * u, (w - 10 * u) * v.health / v.maxHealth, 3 * u, rgb(0xe05840));
    by += 21 * u;
  }

  // The radio, over the team cards and the formation bar.
  if (story && !g.radio.empty() && g.outcome == Outcome::Playing) {
    if (g.radio != heard_) { heard_ = g.radio; audio_.playUi("ui_select"); }
    if (g.radioAge < 5 + float(g.radio.size()) * .05f) {
      std::string line = g.radio;
      if (const size_t at = line.find("{board}"); at != std::string::npos) line.replace(at, 7, keyOf(Action::Board));
      const float w = Renderer::textWidth(line, u) + 20 * u, x = (W - w) / 2, y = H - 96 * u;
      panel(x, y, w, 18 * u);
      r_->rect(x, y, 2 * u, 18 * u, kAmber);
      label(x + 10 * u, y + 5 * u, line, kInk);
    }
  }

  drawCity();

  // Team cards.
  std::vector<const Unit*> team;
  bool helpers = false, anyTopBar = false;
  for (auto& o : g.units) if (o.here() && o.team == Team::Heroes && !o.machine()) {
    if (o.minion) { if (!g.squads.empty() && !o.crew) continue; helpers = true; if (o.posted || o.held) anyTopBar = true; }
    else { team.push_back(&o); if (g.machineOf(o) || (counts_ && mayPick(o))) anyTopBar = true; }
  }
  const float cw = 86 * u, ch = 42 * u, gap = 4 * u, total = float(team.size() + helpers) * (cw + gap) - gap;
  float x = (W - total) / 2;
  const float y = H - ch - 6 * u;
  const bool hasSquads = !g.squads.empty() && g.outcome == Outcome::Playing;
  const float squadBottom = team.empty() ? H - 6 * u : y - (anyTopBar ? 17.f : 4.f) * u;
  const float squadTop = squadBottom - 27 * u;

  // Global team formation presets + Rescue toggle bar, stacked cleanly above heroes and/or squads.
  if ((!team.empty() || hasSquads) && g.outcome == Outcome::Playing) {
    struct FormBtn { const char* name; const char* tip; Formation f; bool rescue; };
    static constexpr FormBtn kBtns[] = {
        {"Free", "Free movement: default team behavior", Formation::Free, false},
        {"Stay Close", "Stay close: idle allies regroup into a tight formation", Formation::StayClose, false},
        {"Spread Out", "Spread out: keep wide spacing to avoid splash damage", Formation::SpreadOut, false},
        {"Grounded", "Grounded: flying heroes stay on the ground", Formation::Grounded, false},
        {"+ Rescue", "Auto-rescue: idle allies revive downed teammates and civilians", Formation::Free, true},
    };
    const float bh = 13 * u, bgap = 3 * u, sep = 6 * u, pad = 10 * u;
    const float ks = std::max(1.f, std::round(u * .75f));
    float widths[5], sumW = sep;
    for (int i = 0; i < 5; i++) {
      widths[i] = Renderer::textWidth(kBtns[i].name, ks) + pad;
      sumW += widths[i] + (i < 4 ? bgap : 0);
    }
    float bx = (W - sumW) / 2;
    const float by = hasSquads ? (squadTop - bh - 3 * u) : (y - (anyTopBar ? 28.f : 16.f) * u);
    const char* tip = nullptr;
    for (int i = 0; i < 5; i++) {
      if (i == 4) bx += sep;
      const float bw = widths[i];
      const bool on = kBtns[i].rescue ? g.autoRescue : (g.formation == kBtns[i].f);
      panel(bx, by, bw, bh, on && !kBtns[i].rescue);
      if (on) {
        const Color hi = kBtns[i].rescue ? kGood : kAmber;
        r_->rect(bx, by, bw, 1.5f * u, hi);
        r_->rect(bx, by + bh - 1.5f * u, bw, 1.5f * u, hi);
      }
      const Color tc = on ? (kBtns[i].rescue ? kGood : kAmber) : kInk;
      label(bx + (bw - Renderer::textWidth(kBtns[i].name, ks)) / 2, by + 3.5f * u, kBtns[i].name, tc, .75f);
      if (mx_ >= bx && mx_ < bx + bw && my_ >= by && my_ < by + bh) tip = kBtns[i].tip;
      const bool isRescue = kBtns[i].rescue;
      const Formation f = kBtns[i].f;
      buttons_.push_back({bx, by, bw, bh, [this, isRescue, f](bool) {
        if (isRescue) game_->autoRescue = !game_->autoRescue;
        else game_->formation = f;
        audio_.playUi("ui_select");
      }});
      bx += bw + bgap;
    }
    if (tip) {
      const float tw = Renderer::textWidth(tip, ks) + 12 * u;
      const float tx = (W - tw) / 2, ty = by - 15 * u;
      panel(tx, ty, tw, 13 * u);
      label(tx + 6 * u, ty + 3.5f * u, tip, kInk, .75f);
    }
  }
  int n = 0;
  for (const Unit* t : team) {
    n++;
    const Unit* ride = g.machineOf(*t);   // the card of somebody at the wheel picks what they drive
    const auto at = std::find(selected_.begin(), selected_.end(), ride ? ride->id : t->id);
    const bool chosen = at != selected_.end(), act = chosen && int(at - selected_.begin()) == active_;
    panel(x, y, cw, ch, act);
    if (chosen) r_->rect(x, y, cw, 1.5f * u, kAmber);
    drawPortrait(*t, x + 4 * u, y + 5 * u, 24 * u);
    const Vitals v = g.vitals(*t);
    const bool bleeding = t->down && v.bleedOut > 0;
    if (bleeding) {
      const float pulse = .5f + .5f * std::sin(time_ * (v.bleedOut < 8.f ? 12.f : 5.f));
      r_->rect(x + 4 * u, y + 5 * u, 24 * u, 24 * u, rgb(0x601808, uint8_t(120 + 65 * pulse)));
      char sec[16];
      std::snprintf(sec, sizeof sec, "%ds", int(std::ceil(v.bleedOut)));
      label(x + 16 * u - Renderer::textWidth(sec, u) / 2, y + 13 * u, sec, t->reviveProgress > 0 ? kGood : kAmber);
    } else if (t->down) {
      r_->rect(x + 4 * u, y + 5 * u, 24 * u, 24 * u, rgb(0x400808, 185));
      label(x + 16 * u - Renderer::textWidth("OUT", std::max(1.f, std::round(u * .75f))) / 2, y + 14 * u, "OUT", kBad, .75f);
    }
    label(x + 31 * u, y + 5 * u, std::to_string(n), kAmber, .75f);
    // Split long names over two lines.
    std::string name = t->def->name;
    if (size_t sp = name.find(' '); sp != std::string::npos) name[sp] = '\n';
    label(x + 31 * u, y + 12 * u, name, bleeding ? kWarn : t->down ? kBad : kInk, .75f);
    const float f = bleeding ? clamp01(v.bleedOut / std::max(v.bleedOutMax, 1.f)) : v.health / v.maxHealth;
    r_->rect(x + 4 * u, y + 32 * u, cw - 8 * u, 3 * u, rgb(0x282c2e));
    r_->rect(x + 4 * u, y + 32 * u, (cw - 8 * u) * f, 3 * u, bleeding ? mix(kBad, kWarn, f) : healthColor(f));
    r_->rect(x + 4 * u, y + 36.5f * u, cw - 8 * u, 2 * u, rgb(0x20282e));
    if (bleeding && t->reviveProgress > 0) r_->rect(x + 4 * u, y + 36.5f * u, (cw - 8 * u) * clamp01(t->reviveProgress / 2.5f), 2 * u, kGood);
    else r_->rect(x + 4 * u, y + 36.5f * u, (cw - 8 * u) * v.energy / v.maxEnergy, 2 * u, rgb(0x60b0e8));
    if (ride) {
      const Vitals m = g.vitals(*ride);
      r_->rect(x, y - 13 * u, cw, 13 * u, rgb(0x14181c, 215));
      label(x + 4 * u, y - 11 * u, ride->def->name.rfind("The ", 0) == 0 ? ride->def->name.substr(4) : ride->def->name, kAmber);
      r_->rect(x, y - 2.5f * u, cw, 2 * u, rgb(0x282c2e)); r_->rect(x, y - 2.5f * u, cw * m.health / m.maxHealth, 2 * u, rgb(0xe8a040));
    }
    const UnitId id = ride ? ride->id : t->id;
    buttons_.push_back({x, y, cw, ch, [this, id](bool) {
      const Unit* u = game_->unit(id);
      if (!u) return;
      if (u->down) { wantFocus_ = u->pos; return; }
      const bool dbl = (id == lastCard_ && time_ - lastCardTime_ < .35f);
      lastCard_ = id;
      lastCardTime_ = time_;
      if (dbl) {
        selected_ = {id};
        active_ = 0;
        did("pick");
        wantFocus_ = u->pos;
      } else {
        auto i = std::find(selected_.begin(), selected_.end(), id);
        if (i == selected_.end()) { selected_.push_back(id); active_ = int(selected_.size()) - 1; }
        else active_ = int(i - selected_.begin());
      }
      audio_.playUi("ui_select");
    }});
    drawCardExtras(*t, x, y, cw);
    x += cw + gap;
  }
  if (helpers) drawMinionCard(x, y, cw, ch);
  if (hasSquads) drawSquads(squadBottom);
  pointAt("cards", (W - total) / 2, y, total, ch);
  drawChapterNews();

  // Powers of the active hero.
  if (Unit* a = lead()) {
    const float pw = 92 * u, ph = 25 * u, px = 6 * u;
    float py = H - 6 * u - ph * 4 - 14 * u - 3 * 3 * u;
    if (const Object* o = g.held(*a)) {
      char buf[96];
      const std::string what = o->machine >= 0 ? g.units[size_t(o->machine)].def->name : o->chunk ? "Lump of " + o->lump.material : propDef(o->type).name;
      if (o->lump.tonnes < 1) std::snprintf(buf, sizeof buf, "%s, %d kg", upper(what).c_str(), int(o->lump.tonnes * 1000)); else std::snprintf(buf, sizeof buf, "%s, %.1f tonnes", upper(what).c_str(), double(o->lump.tonnes));
      panel(px, py - 30 * u, pw * 1.25f, 25 * u, true);
      label(px + 5 * u, py - 27 * u, buf, kInk);
      label(px + 5 * u, py - 16 * u, keyOf(Action::GrabThrow) + " throw  " + keyOf(Action::PutDown) + " put down  " + keyOf(Action::Hold) + " hide behind", kDim, .75f);
    }
    panel(px, py - 2 * u, pw * 1.25f, 14 * u);
    label(px + 5 * u, py + 1 * u, upper(a->def->name), kAmber);
    py += 15 * u;
    for (int i = 0; i < 4; i++) {
      const PowerDef* p = g.slotPower(*a, i);
      if (!p) continue;
      const float w = pw * 1.25f, cd = g.rules->cooldownLeft(a->combat, *p), e = g.vitals(*a).energy;
      const bool ready = g.rules->canUse(a->combat, *p);
      panel(px, py, w, ph);
      if (cd > 0) r_->rect(px, py, w * clamp01(cd / p->cooldown), ph, rgb(0x000000, 130));
      r_->rect(px + 3 * u, py + 4 * u, 16 * u, 16 * u, mix(p->color, rgb(0x101010), ready ? .35f : .75f));
      {
        // A long key name such as Space gets smaller letters, to stay in its square.
        const std::string k = keyOf(Action(int(Action::Power1) + i));
        const float ks = k.size() > 1 ? std::max(1.f, std::round(u * .75f)) : std::round(u * 2);
        r_->text(k.size() > 1 ? px + 3 * u + (16 * u - Renderer::textWidth(k, ks)) / 2 : px + 6 * u, py + (k.size() > 1 ? 9 : 5) * u, ks, k, ready ? rgb(0xffffff) : kDim);
      }
      label(px + 23 * u, py + 4 * u, p->name, ready ? kInk : kDim);
      char buf[48];
      if (cd > 0) std::snprintf(buf, sizeof buf, "%.1fs", double(cd)); else std::snprintf(buf, sizeof buf, "%d energy", int(p->cost));
      label(px + 23 * u, py + 14 * u, buf, e < p->cost ? kBad : kDim, .75f);
      buttons_.push_back({px, py, w, ph, [this, i](bool) { castPower(i, false); }});
      if (mx_ >= px && mx_ < px + w && my_ >= py && my_ < py + ph && !p->hint.empty()) { const float tw = Renderer::textWidth(p->hint, u) + 10 * u; panel(px + w + 4 * u, py, tw, 16 * u); label(px + w + 9 * u, py + 4 * u, p->hint, kInk); }
      py += ph + 3 * u;
    }
    pointAt("powers", px, H - 6 * u - ph * 4 - 16 * u - 9 * u, pw * 1.25f, py - 3 * u - (H - 6 * u - ph * 4 - 16 * u - 9 * u));
  }
  drawLesson();
  if (g.rebuilding()) { drawSites(); drawOffers(); }

  const float ms = 104 * u;
  drawMinimap(W - ms - 9 * u, H - ms - 9 * u, ms);
  // Clickable Menu / Options / Help buttons directly over the minimap.
  {
    const float my = H - ms - 27 * u, mh = 13 * u, mgap = 2 * u;
    const float mx0 = W - ms - 9 * u;
    const float ks = std::max(1.f, std::round(u * .75f));
    struct HudBtn { const char* name; bool on; std::function<void()> act; };
    HudBtn hbtns[3] = {
        {"Menu", pauseMenu_, [this] { if (pauseMenu_) closePauseMenu(); else openPauseMenu(); }},
        {"Options", false, [this] { wantOptions = true; audio_.playUi("ui_select"); }},
        {"Help", showHelp, [this] { showHelp = !showHelp; audio_.playUi("ui_select"); }},
    };
    float words = 0, bx = mx0;
    for (const HudBtn& b : hbtns) words += Renderer::textWidth(b.name, ks);
    const float pad = (ms - 2 * mgap - words) / 3;   // the same air around every word
    for (int i = 0; i < 3; i++) {
      const float mw = Renderer::textWidth(hbtns[i].name, ks) + pad;
      const bool hot = mx_ >= bx && mx_ < bx + mw && my_ >= my && my_ < my + mh;
      panel(bx, my, mw, mh, hbtns[i].on || hot);
      label(bx + (mw - Renderer::textWidth(hbtns[i].name, ks)) / 2, my + 3.5f * u, hbtns[i].name, hbtns[i].on || hot ? kAmber : kInk, .75f);
      auto act = hbtns[i].act;
      buttons_.push_back({bx, my, mw, mh, [act](bool) { act(); }});
      bx += mw + mgap;
    }
  }
  // The game speed, over the map: press - or +, or the comma and full stop keys.
  {
    const float bw = 15 * u, bh = 13 * u, y = H - ms - 43 * u, minus = W - ms - 9 * u, plus = W - 9 * u - bw;
    for (int side = 0; side < 2; side++) {
      const float x = side ? plus : minus;
      panel(x, y, bw, bh);
      label(x + 5 * u, y + 3 * u, side ? "+" : "-", kAmber);
      buttons_.push_back({x, y, bw, bh, [this, side](bool) { changeSpeed(side ? .1f : -.1f); }});
    }
    const std::string t = "Speed " + std::to_string(int(std::lround(speed_ * 100))) + "%";
    label((minus + bw + plus) / 2 - Renderer::textWidth(t, std::max(1.f, std::round(u))) / 2, y + 3 * u, t, speed_ == 1 ? kInk : kAmber);
    pointAt("speed", minus, y, plus + bw - minus, bh);
  }

  if (mode_ == Mode::Normal && rideHint_) label(mx_ + 10 * u, my_ + 8 * u, keyOf(Action::Board) + (hover_ >= 0 ? " throw them out" : " get in"), rgb(0x90ffc0));
  if (mode_ != Mode::Normal) { const char* s = mode_ == Mode::AttackMove ? "ATTACK-MOVE" : "SMASH"; label(mx_ + 10 * u, my_ + 8 * u, s, rgb(0xff8060)); }
  if (mode_ != Mode::Normal || hover_ >= 0) { const Color c = rgb(0xff6048); const float r = 7 * u; r_->line({mx_ - r, my_}, {mx_ - r * .4f, my_}, u, c); r_->line({mx_ + r * .4f, my_}, {mx_ + r, my_}, u, c); r_->line({mx_, my_ - r}, {mx_, my_ - r * .4f}, u, c); r_->line({mx_, my_ + r * .4f}, {mx_, my_ + r}, u, c); }

  // Banner.
  bannerAge_ += dt;
  if (bannerAge_ < 2.6f && !banner_.empty()) {
    const float k = std::round(u * 4), w = Renderer::textWidth(banner_, k), in = smoothstep(0, .18f, bannerAge_), out = 1 - smoothstep(2.1f, 2.6f, bannerAge_);
    const float bx = (W - w) / 2 + (1 - in) * -W * .4f, byy = H * .24f;
    r_->rect(0, byy - 6 * u, W, 8 * k + 12 * u, rgb(0x0c1014, uint8_t(150 * in * out)));
    const float o = 2 * u;
    r_->text(bx + o, byy + o, k, banner_, withAlpha(rgb(0x8a1c10), in * out), 2);
    r_->text(bx, byy, k, banner_, withAlpha(rgb(0xffe070), in * out), 2);
  }
  if (g.outcome != Outcome::Playing && bannerAge_ > 2.6f) {
    const std::string s = g.inTraining() ? part_ == "basics" ? "YOU CAN FIGHT" : "READY FOR ANYTHING"
        : g.rebuilding() && g.outcome == Outcome::Won ? "A GOOD NIGHT'S WORK"
        : g.inBattleRoom() ? (g.outcome == Outcome::Won ? "RACE COMPLETE" : g.battleRoomMode() == BattleMode::IronMan ? "IRON MAN OVER" : g.battleRoomMode() == BattleMode::Race ? "RACE FAILED" : "RUN OVER")
        : g.outcome == Outcome::Won ? "VICTORY" : g.inSkirmish() ? "DRIVEN BACK" : g.world.map.biome == Biome::City ? "THE CITY FALLS" : "LOST IN THE WILD";
    const std::string why = g.inTraining() ? part_ == "basics" ? "Next: powers, cars and falling buildings." : "Next: the campaign, where you take the whole city."
        : g.inSkirmish() ? g.objective
        : g.inBattleRoom() ? g.defeat
        : !story ? "" : g.outcome == Outcome::Lost ? g.defeat : g.defs.storyName + ", in " + std::to_string(int(g.storyTime) / 60) + " min " + std::to_string(int(g.storyTime) % 60) + " s";
    const float k = std::round(u * 5), w = std::max({(g.headline.empty() ? 270.f : 340.f) * u, Renderer::textWidth(why, u) + 24 * u, reportWidth() + 24 * u}), px = (W - w) / 2, py = std::max(H * .28f, g.headline.empty() ? 0.f : 54 * u + drawFrontPage(0, 0, w, false));
    const bool news = counts_ && !g.report.empty();
    panel(px, py, w, 74 * u + (news ? float(std::min<size_t>(g.report.size(), 8)) * 11 * u + 6 * u : 0), true);
    if (news) drawReport(px + 12 * u, py + 74 * u, 8);
    r_->text(px + (w - Renderer::textWidth(s, k * .6f)) / 2, py + 14 * u, k * .6f, s, g.outcome == Outcome::Won ? kAmber : kBad);
    if (!why.empty()) label(px + (w - Renderer::textWidth(why, u)) / 2, py + 43 * u, why, kInk);
    const std::string t = g.inTraining() ? "Enter: go on    F2: menu" : g.inSkirmish() ? "Enter: back to the map" : !story ? "Enter: fight again on a new map    F2: menu" : g.outcome == Outcome::Lost ? "Enter: try this chapter again    F2: menu" : "Enter: play it again    F2: menu";
    label(px + (w - Renderer::textWidth(t, u)) / 2, py + (why.empty() ? 50 : 58) * u, t, kInk);
    const float paper = drawFrontPage(px, 0, w, false);   // over it, or where there is room
    if (paper > 0) drawFrontPage(px, std::max(py - paper - 6 * u, 48 * u), w, true);
  }

  if (showHelp) {
    auto k = [&](Action x) { return keyOf(x); };
    const bool swap = controls.swapMouseButtons;
    const std::string select = swap ? "Right" : "Left", order = swap ? "Left" : "Right", p1 = k(Action::Power1), p2 = k(Action::Power2), p3 = k(Action::Power3), p4 = k(Action::Power4);
    const std::string powers = p1 + " " + p2 + " " + p3 + " " + p4;
    const bool arrows = controls.key[int(Action::CamLeft)] == Key::Left && controls.key[int(Action::CamRight)] == Key::Right && controls.key[int(Action::CamUp)] == Key::Up && controls.key[int(Action::CamDown)] == Key::Down;
    const std::string camera = arrows ? "Arrows" : k(Action::CamUp) + " " + k(Action::CamLeft) + " " + k(Action::CamDown) + " " + k(Action::CamRight);
    const std::string lines[][2] = {
        {select + " click, drag", "Select. Double click for everyone"}, {order + " click", "Move or attack"}, {order + " click twice", "Cross town in style"},
        {powers, "Use a power at the mouse"}, {k(Action::NextHero), "Switch whose powers you use"}, {"1 2 3 4  " + k(Action::SelectAll), "Pick a hero (twice jumps). " + k(Action::SelectAll) + " all"}, {k(Action::ForceFire) + ", then click", "Smash a wall, car or street"},
        {k(Action::AttackMove) + ", then click", "Attack-move"}, {k(Action::GrabThrow), "Pick up at the mouse, then throw"}, {k(Action::Board), "Get in at the mouse, get out"}, {"Stand still", "By somebody hurt, to help them up"}, {k(Action::PutDown), "Put it down. " + k(Action::Hold) + " hides behind it"}, {k(Action::Pause), "Pause, and keep giving orders"}, {"Shift", "Queue orders"},
        {k(Action::Minions) + "  " + k(Action::CallMinions), "Pick your minions, call them back"}, {k(Action::LevelUp), "Choose a perk after a new level"}, {k(Action::CrouchLand), "Sneak, land or dive"}, {k(Action::SightCones), "Show where enemies are looking"}, {k(Action::Stop) + "  " + k(Action::Hold), "Stop, hold position"},
        {"Scroll, " + k(Action::ToggleMap), "Zoom, from street to whole city"}, {camera + (controls.edgeScroll ? ", edges" : ""), "Move the camera. " + k(Action::RotateLeft) + " " + k(Action::RotateRight) + " turn it"},
        {k(Action::VolDown) + " " + k(Action::VolUp) + "  " + k(Action::Mute), "Volume, mute sound"}, {"F2", "Menu: heroes and battles"}, {k(Action::Options), "Options: keys, sound, speed test"}, {"F4  P", "Picture quality, frame rate"}, {k(Action::SpeedDown) + "  " + k(Action::SpeedUp), "Game slower, faster"}};
    const float w = 330 * u, h = (34 + 12 * 26) * u, px = (W - w) / 2, py = std::max((H - h) / 2, 40 * u);
    panel(px, py, w, h, true);
    label(px + 12 * u, py + 9 * u, "NEOHUMANS", kAmber);
    float ly = py + 25 * u;
    for (auto& l : lines) { label(px + 12 * u, ly, l[0], kInk); label(px + 118 * u, ly, l[1], kDim, l[1].size() > 34 ? .75f : 1); ly += 12 * u; }
  }

  if (perkFor_ >= 0) drawPerkChoice();
  if (pauseMenu_) drawPauseMenu();

  if (showPerf) {
    const RenderStats& s = r_->stats();
    char buf[320];
    std::snprintf(buf, sizeof buf, "%.0f fps  frame %.1f ms  picture %s%s\nsim %.2f ms  draw %.2f ms  chip %.1f ms\n%d draws  %dk triangles\n%d chunks  %zu particles  %d sfx\n%dx%d x%d  voxels %.0f MB", 1000 / std::max(double(frameMs), .1), double(frameMs), kQuality[quality()].name, autoQuality() ? " (auto)" : "", double(tickMs), double(drawMs), double(s.gpuMs), s.draws, s.triangles / 1000, s.chunksDrawn, fx_.count(), audio_.activeVoices(), s.lowW, s.lowH, s.pixelScale, double(g.world.voxels.memoryBytes()) / 1e6);
    panel(6 * u, 6 * u, 236 * u, 58 * u);
    label(11 * u, 11 * u, buf, kInk);
  }
}

void Client::drawPauseMenu() {
  const float u = ui_, W = float(w_), H = float(h_);
  const bool inSkirmish = game_ && game_->inSkirmish();
  const int rows = 5;
  const float bw = 156 * u, bh = 19 * u, gap = 5 * u;
  const float pw = bw + 28 * u, ph = 34 * u + float(rows) * (bh + gap) + 12 * u;
  const float px = (W - pw) / 2, py = (H - ph) / 2;

  buttons_.clear();
  buttons_.push_back({0, 0, W, H, [this](bool) { closePauseMenu(); }});
  r_->rect(0, 0, W, H, rgb(0x060a0e, 165));
  panel(px, py, pw, ph, true);
  buttons_.push_back({px, py, pw, ph, nullptr});

  const std::string title = "GAME PAUSED";
  label(px + (pw - Renderer::textWidth(title, std::max(1.f, std::round(u * 1.25f)))) / 2, py + 10 * u, title, kAmber, 1.25f);

  struct MenuItem { std::string text; bool accent; std::function<void()> act; };
  MenuItem items[5] = {
      {"Resume Battle", true, [this] { closePauseMenu(); }},
      {"Save / Load Game", false, [this] { closePauseMenu(); wantSaves = true; }},
      {"Options", false, [this] { closePauseMenu(); wantOptions = true; }},
      {"Controls & Help", false, [this] { closePauseMenu(); showHelp = true; }},
      {inSkirmish ? "Return to Campaign Map" : "Main Menu / Heroes", false, [this, inSkirmish] {
        closePauseMenu();
        if (inSkirmish) wantMap = true;
        else wantHeroes = true;
      }},
  };
  float y = py + 32 * u;
  for (int i = 0; i < rows; i++) {
    const float bx = px + 14 * u;
    const bool hot = mx_ >= bx && mx_ < bx + bw && my_ >= y && my_ < y + bh;
    r_->rect(bx, y, bw, bh, hot ? rgb(0x4a3c18) : items[i].accent ? rgb(0x283430) : rgb(0x1a2228));
    r_->rect(bx, y, bw, u, hot || items[i].accent ? kAmber : kEdge);
    label(bx + (bw - Renderer::textWidth(items[i].text, u)) / 2, y + 5.5f * u, items[i].text, hot || items[i].accent ? kAmber : kInk);
    auto act = items[i].act;
    buttons_.push_back({bx, y, bw, bh, [act](bool) { act(); }});
    y += bh + gap;
  }
  const std::string hint = "Esc to resume";
  const float ks = std::max(1.f, std::round(u * .75f));
  label(px + (pw - Renderer::textWidth(hint, ks)) / 2, py + ph - 12 * u, hint, kDim, .75f);
}

}  // namespace neo
