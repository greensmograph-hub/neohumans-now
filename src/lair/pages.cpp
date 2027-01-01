// The pages of the lair, one function each. A page only lists rows; lair.cpp draws them.
#include <cctype>
#include <cstdio>
#include "combat/data.h"
#include "lair/lair.h"

namespace neo {
namespace {
std::string titled(std::string s) { if (!s.empty()) s[0] = char(std::toupper(static_cast<unsigned char>(s[0]))); for (char& c : s) if (c == '_') c = ' '; return s; }
std::vector<std::string> titledAll(std::vector<std::string> v) { for (auto& s : v) s = titled(s); return v; }
std::string shortNumber(float v, const char* unit) { char t[32]; std::snprintf(t, sizeof t, v < 10 ? "%.1f %s" : "%.0f %s", double(v), unit); return t; }
std::string weight(float kg) { return kg < 1 ? shortNumber(kg * 1000, "g") : kg < 1000 ? shortNumber(kg, "kg") : shortNumber(kg / 1000, "t"); }
void toHsv(Color c, float out[3]) {
  const float r = c.r / 255.f, g = c.g / 255.f, b = c.b / 255.f, hi = std::max({r, g, b}), lo = std::min({r, g, b}), d = hi - lo;
  if (d > .001f) out[0] = std::fmod((hi == r ? (g - b) / d : hi == g ? 2 + (b - r) / d : 4 + (r - g) / d) / 6 + 1, 1.f);
  out[1] = hi > 0 ? d / hi : 0; out[2] = hi;
}
Color fromHsv(const float v[3]) {
  const float h = v[0] * 6;
  auto ch = [&](float shift) { const float k = std::fmod(shift + h, 6.f); return uint8_t(std::lround(255 * (v[2] - v[2] * v[1] * std::clamp(std::min(k, 4 - k), 0.f, 1.f)))); };
  return {ch(5), ch(3), ch(1), 255};
}
bool same(Color a, Color b) { return a.r == b.r && a.g == b.g && a.b == b.b; }
}  // namespace

// ---- rows that pages share. References stay good for the frame: rows are drawn right after. ----
void Lair::heading(Rows& rows, const std::string& s) { rows.push_back({15, [this, s](Rect r) { ui_.text(r.x, r.y + 5, s, ink::Gold); ui_.rect({r.x + float(s.size()) * 6 + 4, r.y + 9, r.w - float(s.size()) * 6 - 4, .5f}, ink::Edge); }}); }
void Lair::note(Rows& rows, const std::string& s, Color c) { for (auto& l : Ui::wrap(s, 30)) rows.push_back({9, [this, l, c](Rect r) { ui_.text(r.x, r.y + 1, l, c); }}); }
void Lair::number(Rows& rows, const std::string& label, float& v, float lo, float hi, float rest) { rows.push_back({13, [this, label, &v, lo, hi, rest](Rect r) { ui_.slider(r, label, v, lo, hi, rest); }}); }
void Lair::count(Rows& rows, const std::string& label, int& v, int lo, int hi) { rows.push_back({14, [this, label, &v, lo, hi](Rect r) { v += ui_.stepper(r, label, std::to_string(v), v > lo, v < hi); }}); }
void Lair::toggle(Rows& rows, const std::string& label, bool& v) {
  rows.push_back({13, [this, label, &v](Rect r) {
    const Rect box{r.x, r.y + 2, 9, 9};
    ui_.rect(box, ink::Field); ui_.frame(box, ui_.hover(r) ? rgb(0xffffff) : ink::Edge);
    if (v) ui_.rect(box.inset(2), ink::Gold);
    ui_.textIn({r.x + 14, r.y, r.w - 14, r.h}, label);
    if (ui_.clicked(r)) v = !v;
  }});
}
void Lair::choice(Rows& rows, const std::string& label, int now, const std::vector<std::string>& names, std::function<void(int)> set) {
  rows.push_back({14, [this, label, now, names, set](Rect r) {
    const int hit = ui_.chooser(r, label, titled(names[size_t(now)])), n = int(names.size());
    if (hit) set((now + (hit < 0 ? n - 1 : 1)) % n);
  }});
}
void Lair::color(Rows& rows, const std::string& label, Color& c) {
  rows.push_back({14, [this, label, &c](Rect r) {
    const bool on = picked_ == &c;
    if (on) ui_.rect(r, ink::Hot);
    ui_.textIn({r.x + 2, r.y, r.w - 40, r.h}, label, on ? ink::Gold : ink::Text);
    ui_.rect(r.right(34).inset(2), c); ui_.frame(r.right(34).inset(2), ui_.hover(r) ? rgb(0xffffff) : ink::Edge);
    if (ui_.clicked(r)) { picked_ = on ? nullptr : &c; pickedName_ = label; }
  }});
}

void Lair::pageRows(Rows& rows) {
  switch (page_) {
    case Creatures: creaturesPage(rows); break;
    case Quick: quickPage(rows); break;
    case BodyPage: bodyPage(rows); break;
    case Limbs: limbsPage(rows); break;
    case HeadPage: headPage(rows); break;
    case Parts: partsPage(rows); break;
    case Skin: skinPage(rows); break;
    case Fighting: fightingPage(rows); break;
    default: break;
  }
}

// ---- pages ----
void Lair::creaturesPage(Rows& rows) {
  rows.push_back({16, [this](Rect r) { ui_.field({r.x, r.y + 1, r.w, 13}, "name", beast_.name, 28, "Name"); }});
  auto list = [&](bool mine) {
    for (auto& b : client_.bestiary().all()) if ((own_.count(b.id) > 0) == mine && b.id != "draft") {
      const std::string id = b.id;
      rows.push_back({22, [this, id, mine](Rect r) {
        const Beast* b = client_.bestiary().find(id);
        if (!b) return;
        const bool on = beast_.id == id;
        Rect del{r.x + r.w - 50, r.y + 4, 48, 13};
        if (mine && on && ui_.button(del, erase_ == id ? "Sure?" : "Delete")) { if (erase_ == id) { remove(id); return; } erase_ = id; return; }
        if (on || ui_.hover(r)) ui_.rect({r.x, r.y, r.w, 21}, on ? ink::Hot : ink::Field);
        const float s = ui_.scale();
        drawBeastFace(r_, *b, (r.x + 2) * s, (r.y + 1) * s, 19 * s);
        ui_.textIn({r.x + 26, r.y + 1, r.w - (mine && on ? 78 : 28), 10}, b->name, on ? ink::Gold : ink::Text);
        ui_.textIn({r.x + 26, r.y + 11, r.w - (mine && on ? 78 : 28), 9}, b->size < 1 ? shortNumber(b->size * 100, "cm tall") : shortNumber(b->size, "m tall"), ink::Dim);
        if (mine && on) ui_.button(del, erase_ == id ? "Sure?" : "Delete");
        if (ui_.clicked({r.x, r.y, r.w - (mine && on ? 54 : 0), 21}) && !on) { if (now_ != saved_ && past_.empty() == false) say("The last creature was not saved."); edit(*b); }
      }});
    }
  };
  if (!own_.empty()) { heading(rows, "Yours"); list(true); }
  heading(rows, "From the game"); list(false);
}

// The whole creature as choices to step through, with dice for each group.
void Lair::quickPage(Rows& rows) {
  note(rows, "Up and Down pick a line, Left and Right change it, R rolls its group.");
  note(rows, "[ and ] change the creature.");
  traits_ = quickTraits(client_.bestiary().all());
  trait_ = std::clamp(trait_, 0, int(traits_.size()) - 1);
  for (int i = 0; i < int(traits_.size()); i++) {
    const BeastGroup g = traits_[size_t(i)].group;
    if (!i || traits_[size_t(i) - 1].group != g) rows.push_back({17, [this, g](Rect r) {
      const Rect dice{r.x + r.w - 44, r.y + 2, 42, 13};
      const std::string s = titled(groupNames()[size_t(g)]);
      ui_.text(r.x, r.y + 6, s, ink::Gold);
      ui_.rect({r.x + float(s.size()) * 6 + 4, r.y + 10, r.w - float(s.size()) * 6 - 52, .5f}, ink::Edge);
      if (ui_.hover(dice)) ui_.tip("New dice for this group. The rest stays as it is.");
      if (ui_.button(dice, "Random")) rollGroup(g);
    }});
    rows.push_back({14, [this, i](Rect r) {
      const QuickTrait& t = traits_[size_t(i)];
      if (trait_ == i) ui_.rect({r.x - 2, r.y, 1.5f, r.h}, ink::Gold);
      const int now = t.now(beast_), hit = ui_.chooser(r, t.name, now == -2 ? "None" : now < 0 ? "Custom" : titled(t.options[size_t(now)]));
      if (hit) { trait_ = i; stepTrait(t, beast_, hit < 0 ? -1 : 1); }
    }});
    if (trait_ == i && traitMoved_) {
      float end = 0;
      for (auto& row : rows) end += row.h;
      const float room = ui_.height() - 70;
      scroll_[Quick] = std::clamp(scroll_[Quick], std::max(0.f, end - room), std::max(0.f, end - 45));
      traitMoved_ = false;
    }
  }
}

void Lair::bodyPage(Rows& rows) {
  // Size runs from a rat to a kaiju, so the slider works in steps of equal proportion.
  rows.push_back({13, [this](Rect r) { float v = std::log(beast_.size); if (ui_.slider(r, "Height", v, std::log(.05f), std::log(60.f), std::log(1.8f))) beast_.size = std::exp(v); }});
  note(rows, "Everything else follows: pace, weight, strength and reach.");
  heading(rows, "Spine");
  rows.push_back({15, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    const int n = int(beast_.spine.size());
    if (ui_.button({r.x, r.y, w, 13}, "Add a point", false, n < 14)) {
      const int a = std::clamp(point_, 0, n - 2);
      const SpinePoint &p = beast_.spine[size_t(a)], &q = beast_.spine[size_t(a) + 1];
      beast_.spine.insert(beast_.spine.begin() + a + 1, SpinePoint{(p.z + q.z) / 2, (p.y + q.y) / 2, (p.r + q.r) / 2, (p.w + q.w) / 2});
      point_ = a + 1;
    }
    if (ui_.button({r.x + w + 4, r.y, w, 13}, "Remove it", false, n > 2)) { beast_.spine.erase(beast_.spine.begin() + std::clamp(point_, 0, n - 1)); point_ = std::max(0, point_ - 1); }
  }});
  rows.push_back({14, [this](Rect r) { point_ = std::clamp(point_ + ui_.stepper(r, point_ == 0 ? "Point (tail tip)" : point_ + 1 == int(beast_.spine.size()) ? "Point (neck)" : "Point", std::to_string(point_ + 1), point_ > 0, point_ + 1 < int(beast_.spine.size())), 0, int(beast_.spine.size()) - 1); }});
  point_ = std::clamp(point_, 0, int(beast_.spine.size()) - 1);
  const float L = bodyLength();
  auto point = [&](const char* label, float SpinePoint::*m, float lo, float hi, float rest) {
    rows.push_back({13, [this, label, m, lo, hi, rest](Rect r) { if (point_ < int(beast_.spine.size())) ui_.slider(r, label, beast_.spine[size_t(point_)].*m, lo, hi, rest); }});
  };
  point("Thickness", &SpinePoint::r, .01f, L * .3f, L * .08f); point("Width", &SpinePoint::w, .3f, 3, 1); point("Height", &SpinePoint::y, .01f, L * 1.2f, L * .4f);
  heading(rows, "Whole body");
  auto all = [&](const char* less, const char* more, std::function<void(float)> by) {
    rows.push_back({15, [this, less, more, by](Rect r) { const float w = (r.w - 4) / 2; if (ui_.button({r.x, r.y, w, 13}, less)) by(1 / 1.08f); if (ui_.button({r.x + w + 4, r.y, w, 13}, more)) by(1.08f); }});
  };
  all("Thinner", "Thicker", [this](float k) { for (auto& p : beast_.spine) p.r *= k; });
  all("Shorter", "Longer", [this](float k) { for (auto& p : beast_.spine) p.z *= k; });
  all("Lower", "Taller", [this](float k) { const float y = beast_.spine[size_t(point_)].y * (k - 1); for (auto& p : beast_.spine) p.y = std::max(p.y + y, .01f); });
}

void Lair::limbsPage(Rows& rows) {
  const float L = bodyLength();
  auto& limbs = beast_.limbs;
  limb_ = limbs.empty() ? 0 : std::clamp(limb_, 0, int(limbs.size()) - 1);
  static const char* const add[] = {"Legs", "Arms", "Wings", "Fins", "Tentacles"};
  rows.push_back({10, [this](Rect r) { ui_.text(r.x, r.y, "Add a pair of", ink::Dim); }});
  for (int row = 0; row < 2; row++) rows.push_back({15, [this, row, L](Rect r) {
    const int from = row * 3, n = row ? 2 : 3;
    const float w = (r.w - float(n - 1) * 3) / float(n);
    for (int i = 0; i < n; i++) if (ui_.button({r.x + float(i) * (w + 3), r.y, w, 13}, add[from + i], false, beast_.limbs.size() < 8)) {
      beast_.limbs.push_back(newLimb(LimbKind(from + i), L));
      limb_ = int(beast_.limbs.size()) - 1;
      return;
    }
  }});
  if (limbs.empty()) { note(rows, "No limbs: it slithers, or swims."); return; }
  heading(rows, "On the body");
  for (int i = 0; i < int(limbs.size()); i++) rows.push_back({14, [this, i](Rect r) {
    if (i >= int(beast_.limbs.size())) return;
    const Limb& l = beast_.limbs[size_t(i)];
    std::string s = titled(limbNames()[size_t(l.kind)]) + (l.pair ? "s" : "");
    s += l.at < .5f ? ", rear" : l.at > .75f ? ", front" : ", middle";
    if (ui_.button({r.x, r.y, r.w, 13}, s, limb_ == i)) limb_ = i;
  }});
  Limb& l = limbs[size_t(limb_)];
  heading(rows, "This limb");
  rows.push_back({15, [this](Rect r) {
    const float w = (r.w - 4) / 2;
    if (ui_.button({r.x, r.y, w, 13}, "Copy", false, beast_.limbs.size() < 8)) { Limb c = beast_.limbs[size_t(limb_)]; c.at = std::min(c.at + .08f, 1.f); beast_.limbs.push_back(c); limb_ = int(beast_.limbs.size()) - 1; }
    else if (ui_.button({r.x + w + 4, r.y, w, 13}, "Remove")) { beast_.limbs.erase(beast_.limbs.begin() + limb_); limb_ = std::max(0, limb_ - 1); }
  }});
  // Rows below look the limb up again when drawn, since the buttons above may have removed it.
  auto num = [&](const char* label, float Limb::*m, float lo, float hi, float rest) { rows.push_back({13, [this, label, m, lo, hi, rest](Rect r) { if (limb_ < int(beast_.limbs.size())) ui_.slider(r, label, beast_.limbs[size_t(limb_)].*m, lo, hi, rest); }}); };
  num("Along body", &Limb::at, 0, 1, .5f); num("Round body", &Limb::side, 0, 1, .4f);
  if (l.kind != LimbKind::Leg) num("Length", &Limb::length, L * .03f, L * 2, L * .4f);
  num(l.kind == LimbKind::Leg ? "Stance" : "Outward", &Limb::out, -L * .1f, L * .6f, L * .03f);
  num("Forward", &Limb::fwd, -L * .6f, L * .6f, 0);
  if (l.kind != LimbKind::Leg) num("Upward", &Limb::up, -L * .6f, L * .6f, 0);
  num("Thickness", &Limb::thick, L * .003f, L * .14f, L * .035f); num("Taper", &Limb::taper, .05f, 1.5f, .4f);
  const bool jointed = l.kind == LimbKind::Leg || l.kind == LimbKind::Arm;
  if (jointed) {
    num("Muscle", &Limb::muscle, 0, 1, .4f); num("Bend", &Limb::bend, 0, .6f, .18f); num("Knee", &Limb::knee, -1, 1, 1); num("Spider arch", &Limb::arch, 0, 1.5f, 0);
    rows.push_back({14, [this](Rect r) { if (limb_ < int(beast_.limbs.size())) { int& j = beast_.limbs[size_t(limb_)].joints; j += ui_.stepper(r, "Joints", std::to_string(j), j > 2, j < 3); } }});
    choice(rows, "Ends in", int(l.end), endNames(), [this](int n) { if (limb_ < int(beast_.limbs.size())) beast_.limbs[size_t(limb_)].end = LimbEnd(n); });
    num("Its size", &Limb::endSize, L * .005f, L * .2f, L * .05f);
  }
  if (l.kind == LimbKind::Tentacle) num("Curve", &Limb::bend, 0, .6f, .18f);
  if (l.kind == LimbKind::Wing || l.kind == LimbKind::Fin) num("Breadth", &Limb::chord, L * .02f, L, L * .4f);
  if (l.kind == LimbKind::Wing) choice(rows, "Wing", int(l.style), wingNames(), [this](int n) { if (limb_ < int(beast_.limbs.size())) beast_.limbs[size_t(limb_)].style = WingStyle(n); });
}

void Lair::headPage(Rows& rows) {
  BeastHead& h = beast_.head;
  const float L = bodyLength();
  choice(rows, "Place", int(h.seat), seatNames(), [this](int n) { beast_.head.seat = Seat(n); });
  if (h.seat == Seat::Chest) note(rows, "No head: the face is in the body.");
  choice(rows, "Mouth", int(h.mouth), mouthNames(), [this](int n) { beast_.head.mouth = Mouth(n); });
  number(rows, "Size", h.size, L * .01f, L * .25f, L * .06f);
  number(rows, "Snout", h.snout, 0, 4, 1); number(rows, "Width", h.wide, .4f, 2.5f, 1); number(rows, "Depth", h.tall, .4f, 2.5f, 1); number(rows, "Jaw", h.jaw, .2f, 2.5f, 1);
  number(rows, "Teeth", h.teeth, 0, 2, .5f); number(rows, "Nose down", h.pitch, -1.4f, 1.6f, .1f);
  heading(rows, "How many");
  if (h.seat == Seat::Neck) count(rows, "Heads", h.count, 1, 5);
  if (h.count > 1) number(rows, "Spread", h.spread, 0, 1, .5f);
  heading(rows, "Eyes and ears");
  count(rows, "Eyes", h.eyes, 0, 8);
  choice(rows, "Kind", int(h.gaze), gazeNames(), [this](int n) { beast_.head.gaze = Gaze(n); });
  number(rows, "Eye size", h.eyeSize, .05f, .8f, .2f); number(rows, "To the side", h.eyeSide, 0, 1, .7f);
  note(rows, "Eyes ahead for hunters. Eyes at the side see nearly all round.");
  choice(rows, "Ears", int(h.ears), earNames(), [this](int n) { beast_.head.ears = Ears(n); });
  if (h.ears != Ears::None) number(rows, "Ear size", h.earSize, .2f, 4, 1);
}

void Lair::partsPage(Rows& rows) {
  const float L = bodyLength();
  auto& parts = beast_.parts;
  part_ = parts.empty() ? 0 : std::clamp(part_, 0, int(parts.size()) - 1);
  if (!parts.empty()) heading(rows, "On the body");
  for (int i = 0; i < int(parts.size()); i++) rows.push_back({14, [this, i](Rect r) {
    if (i >= int(beast_.parts.size())) return;
    if (ui_.button({r.x, r.y, r.w - 16, 13}, titled(partNames()[size_t(beast_.parts[size_t(i)].kind)]), part_ == i)) part_ = i;
    if (ui_.button({r.x + r.w - 13, r.y, 13, 13}, "x")) { beast_.parts.erase(beast_.parts.begin() + i); part_ = 0; }
  }});
  if (!parts.empty()) {
    const BeastPart& p = parts[size_t(part_)];
    auto num = [&](const char* label, float BeastPart::*m, float lo, float hi, float rest) { rows.push_back({13, [this, label, m, lo, hi, rest](Rect r) { if (part_ < int(beast_.parts.size())) ui_.slider(r, label, beast_.parts[size_t(part_)].*m, lo, hi, rest); }}); };
    const bool row = p.kind <= PartKind::Shell || p.kind == PartKind::Glands;
    num("Size", &BeastPart::size, L * .005f, L * .35f, L * .05f);
    if (row) { num("From", &BeastPart::at, 0, 1, .2f); num("To", &BeastPart::to, 0, 1, .8f); }
    if (p.kind != PartKind::Mane && p.kind != PartKind::Tuft) rows.push_back({14, [this](Rect r) { if (part_ < int(beast_.parts.size())) { int& n = beast_.parts[size_t(part_)].count; n += ui_.stepper(r, "Count", std::to_string(n), n > 1, n < 24); } }});
    num("Curl", &BeastPart::curl, -1, 1.5f, .3f);
    rows.push_back({14, [this](Rect r) { if (part_ < int(beast_.parts.size()) && ui_.button({r.x, r.y, r.w, 13}, "Glows", beast_.parts[size_t(part_)].glow)) beast_.parts[size_t(part_)].glow = !beast_.parts[size_t(part_)].glow; }});
  }
  heading(rows, "Add");
  const auto names = titledAll(partNames());
  for (int i = 0; i < int(names.size()); i += 2) rows.push_back({15, [this, i, names, L](Rect r) {
    const float w = (r.w - 4) / 2;
    for (int k = 0; k < 2 && i + k < int(names.size()); k++) if (ui_.button({r.x + float(k) * (w + 4), r.y, w, 13}, names[size_t(i + k)], false, beast_.parts.size() < 10)) {
      BeastPart p;
      p.kind = PartKind(i + k);
      const bool head = p.kind == PartKind::Horns || p.kind == PartKind::Antlers || p.kind == PartKind::Tusks || p.kind == PartKind::NoseHorn || p.kind == PartKind::Crest || p.kind == PartKind::Antennae;
      p.size = head ? beast_.head.size * (p.kind == PartKind::Antlers ? 4.f : p.kind == PartKind::Antennae ? 3.f : 2.f) : p.kind == PartKind::Shell ? .15f : L * (p.kind == PartKind::Glands ? .02f : .05f);
      if (head) p.count = 2;
      beast_.parts.push_back(p);
      part_ = int(beast_.parts.size()) - 1;
    }
  }});
}

void Lair::skinPage(Rows& rows) {
  SkinPaint& p = beast_.paint;
  choice(rows, "Surface", p.surface, surfaceNames(), [this](int n) { beast_.paint.surface = n; });
  note(rows, "Shell, stone and metal turn blows aside. Stone and metal are heavy.");
  choice(rows, "Pattern", p.pattern, patternNames(), [this](int n) { beast_.paint.pattern = n; });
  number(rows, "Pattern size", p.patternSize, .2f, 4, 1); number(rows, "Strength", p.patternStrength, 0, 1, .8f); number(rows, "Gloss", p.gloss, 0, 1, .15f); number(rows, "Shining veins", p.glowing, 0, 1, 0);
  heading(rows, "Colors");
  color(rows, "Back", p.base); color(rows, "Belly", p.belly); color(rows, "Markings", p.mark); color(rows, "Horn and claw", p.horn); color(rows, "Eyes", p.eye); color(rows, "Glow", p.glow);
}

void Lair::fightingPage(Rows& rows) {
  static const std::vector<std::string> tempers{"timid", "wild", "fierce"};
  const int now = beast_.temper == "timid" ? 0 : beast_.temper == "fierce" ? 2 : 1;
  choice(rows, "Temper", now, tempers, [this](int n) { beast_.temper = tempers[size_t(n)]; });
  note(rows, "Claws, horns, tails, wings and weight already give it ways to fight. Gifts are for what no body can do.");
  heading(rows, "Gifts");
  const auto& db = client_.combatData();
  for (const char* id : {"venom", "leaper", "super_speed", "teleporter", "furnace_breath", "flash_freeze", "atomic_exhale", "static_bolt", "plague_wind", "psychic_scream", "earthshaker", "mend", "healing_factor", "hyper_regeneration", "super_strength", "dense_body", "invulnerable", "danger_sense", "burning_body", "storm_proof", "terrifying"}) {
    const std::string g = id;
    const auto t = db.traits.find(g), p = db.powers.find(g);
    const bool trait = t != nh::combat::kNone, power = p != nh::combat::kNone;
    if (!trait && !power && g != "venom") continue;
    const std::string name = trait ? db.traits[t].name : power ? db.powers[p].name : "Venom";
    rows.push_back({14, [this, g, name, trait, t, p, power](Rect r) {
      const auto it = std::find(beast_.gifts.begin(), beast_.gifts.end(), g);
      const bool on = it != beast_.gifts.end();
      const auto& db = client_.combatData();
      if (ui_.hover(r)) ui_.tip(trait ? nh::combat::describeKit(db, db.traits[t]) : power ? nh::combat::describe(db, db.powers[p]) : "Its bite or sting poisons, and it can spit.");
      if (ui_.button({r.x, r.y, r.w, 13}, name, on, on || beast_.gifts.size() < 4)) { if (on) beast_.gifts.erase(it); else beast_.gifts.push_back(g); }
    }});
  }
}

// ---- the right-hand side ----
void Lair::sidePanel(Rect r) {
  if (picked_ && page_ == Skin) { colorDetail(r); return; }
  const BeastNature& n = nature_;
  float y = r.y;
  ui_.textIn({r.x, y, r.w, 9}, beast_.name.empty() ? "Nameless" : beast_.name, ink::Gold); y += 13;
  const std::string moves = n.waterOnly ? "Lives in water" : n.flies ? (n.hover ? "Flies and hovers" : "Flies, and circles") : kind_.shape.skeleton.legs == 0 ? "Slithers" : "Goes on " + std::to_string(kind_.shape.skeleton.legs) + " legs";
  ui_.textIn({r.x, y, r.w, 9}, moves, ink::Text); y += 11;
  auto row = [&](const char* label, const std::string& v, float share) {
    ui_.textIn({r.x, y, 52, 10}, label, ink::Dim);
    ui_.rect({r.x + 54, y + 1, r.w - 102, 7}, ink::Field);
    ui_.rect({r.x + 54, y + 1, (r.w - 102) * clamp01(share), 7}, rgb(0x8a6c28));
    ui_.textIn({r.x + r.w - 46, y, 46, 10}, v, ink::Text, 1);
    y += 11;
  };
  y += 3;
  auto log01 = [](float v, float lo, float hi) { return std::log(std::max(v, lo) / lo) / std::log(hi / lo); };
  row("Weight", weight(n.mass), log01(n.mass, .1f, 3e6f));
  row("Health", std::to_string(n.hp), log01(float(n.hp), 2, 6000));
  row("Strength", std::to_string(n.might), float(n.might) / 80);
  row("Hide", std::to_string(n.hide), float(n.hide) / 30);
  row("Dodging", std::to_string(n.evade), float(n.evade) / 16);
  row("On foot", shortNumber(n.speed, "m/s"), n.speed / 17);
  if (n.flies) row("Flying", shortNumber(n.flySpeed, "m/s"), n.flySpeed / 42);
  row("Swimming", shortNumber(n.swimSpeed, "m/s"), n.swimSpeed / 24);
  y += 5;
  ui_.text(r.x, y, "Attacks with", ink::Gold); y += 12;
  for (size_t i = 0; i < n.weapons.size() && i < 5; i++) { ui_.textIn({r.x, y, r.w - 50, 10}, n.weapons[i].name, i ? ink::Dim : ink::Text); ui_.textIn({r.x + r.w - 60, y, 60, 10}, shortNumber(n.weapons[i].reach, "m"), ink::Dim, 1); y += 10; }
  y += 5;
  ui_.text(r.x, y, "Powers", ink::Gold); y += 12;
  if (n.powers.empty()) { ui_.textIn({r.x, y, r.w, 10}, "None", ink::Dim); y += 10; }
  for (auto& p : n.powers) { ui_.textIn({r.x, y, r.w, 10}, p.name); y += 10; }
  const auto& db = client_.combatData();
  for (auto& t : n.traits) if (const auto id = db.traits.find(t); id != nh::combat::kNone && y + 10 < r.y + r.h) { ui_.textIn({r.x, y, r.w, 10}, db.traits[id].name, ink::Good); y += 10; }
}

void Lair::colorDetail(Rect r) {
  ui_.text(r.x, r.y, pickedName_, ink::Gold);
  ui_.rect({r.x + r.w - 40, r.y - 2, 40, 12}, *picked_); ui_.frame({r.x + r.w - 40, r.y - 2, 40, 12}, ink::Edge);
  static const uint32_t natural[] = {0x17161a, 0x3a3634, 0x6c665e, 0x9a948a, 0xd8d2c4, 0xf0ece0, 0x2c1c12, 0x4e3420, 0x7a5230, 0xa87844, 0xd0a868, 0xe8d0a0, 0x5c2414, 0x8a3418, 0xc0602a, 0xe09040,
                                     0x26301c, 0x465a2c, 0x6c8a3c, 0xa0b860, 0x143434, 0x1e5a58, 0x3c8c80, 0x80c0a8, 0x18243c, 0x2c4878, 0x4c7cb0, 0x94bcd8, 0x3a1c40, 0x6c3470, 0xa83048, 0xe86070};
  const float w = r.w / 8;
  float y = r.y + 16;
  for (int i = 0; i < 32; i++) if (ui_.swatch({r.x + float(i % 8) * w, y + float(i / 8) * 17, w - 3, 14}, rgb(natural[i]), same(rgb(natural[i]), *picked_))) *picked_ = rgb(natural[i]);
  y += 74;
  // Hue has no meaning for a gray, so the sliders remember it while they are in use.
  if (!same(hueOf_, *picked_) || hueOf_.a == 0) { toHsv(*picked_, hue_); hueOf_ = *picked_; }
  ui_.text(r.x, y, "Or mix your own", ink::Dim);
  static const char* const names[] = {"Hue", "Strength", "Brightness"};
  for (int i = 0; i < 3; i++) if (ui_.slider({r.x, y + 12 + float(i) * 14, r.w, 13}, names[i], hue_[i], 0, i ? 1 : .999f, i ? 1 : 0)) hueOf_ = *picked_ = fromHsv(hue_);
  if (ui_.button({r.x, r.y + r.h - 14, r.w, 13}, "Done")) picked_ = nullptr;
}

}  // namespace neo
