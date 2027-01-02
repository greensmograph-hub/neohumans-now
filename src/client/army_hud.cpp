// Squads on the screen: a card for each, the keys that pick them, and calling in those who wait.
#include "client/client.h"

namespace neo {
namespace {
const Color kInk = rgb(0xe8e6dc), kAmber = rgb(0xe8b848), kGood = rgb(0x78d878), kWarn = rgb(0xe8c040), kBad = rgb(0xe05840);
}  // namespace

int Client::squadOf(UnitId id) const {
  for (size_t q = 0; q < game_->squads.size(); q++) for (UnitId m : game_->squads[q].ids) if (m == id) return int(q);
  return -1;
}

// Everybody of the squad who can take an order; whoever sits in a machine answers as the machine.
std::vector<UnitId> Client::squadUnits(int q) const {
  std::vector<UnitId> v;
  if (q < 0 || size_t(q) >= game_->squads.size()) return v;
  for (UnitId id : game_->squads[size_t(q)].ids) {
    const Unit* u = game_->unit(id);
    if (u && !u->down && !u->empty() && u->team == Team::Heroes) v.push_back(id);
  }
  return v;
}

void Client::pickSquad(int q, bool add) {
  if (q < 0 || size_t(q) >= game_->squads.size()) return;
  if (game_->squads[size_t(q)].waiting) {
    if (game_->nextCall > 0 || game_->outcome != Outcome::Playing) return;
    Command c;
    c.type = Command::CallIn; c.order.power = q;
    game_->command(c);
    message(game_->squads[size_t(q)].name + " on the way");
    audio_.playUi("ui_order_move");
    return;
  }
  auto v = squadUnits(q);
  if (v.empty()) return;
  if (add) { for (UnitId id : v) if (std::find(selected_.begin(), selected_.end(), id) == selected_.end()) selected_.push_back(id); }
  else {
    if (v == selected_) wantFocus_ = game_->unit(v[0])->pos;
    select(std::move(v));
  }
  audio_.playUi("ui_select");
}

// One row, centered, with its lower edge at `bottom`.
void Client::drawSquads(float bottom) {
  const float u = ui_, W = float(w_), cw = 48 * u, ch = 27 * u, gap = 3 * u, small = std::max(1.f, std::round(u * .75f));
  const int n = int(game_->squads.size());
  float x = (W - (float(n) * (cw + gap) - gap)) / 2;
  const float y = bottom - ch;
  std::string tip;
  for (int q = 0; q < n; q++, x += cw + gap) {
    const Game::Squad& squad = game_->squads[size_t(q)];
    float health = 0, most = 0;
    int up = 0, people = 0;
    const Unit* face = nullptr;
    bool chosen = false;
    for (UnitId id : squad.ids) {
      const Unit& m = game_->units[size_t(id)];
      const Vitals& v = m.vitals;
      most += v.maxHealth; people++;
      if (m.down || !m.here() || m.team != Team::Heroes) continue;
      if (!face || m.machine()) face = &m;
      up++; health += v.health;
      chosen |= std::find(selected_.begin(), selected_.end(), id) != selected_.end();
    }
    const int key = squadKey_ + q;
    const std::string name = key <= 9 ? std::to_string(key) : "";
    const bool ready = squad.waiting && game_->nextCall <= 0;
    panel(x, y, cw, ch, chosen || ready);
    if (chosen) r_->rect(x, y, cw, 1.5f * u, kAmber);
    label(x + 21 * u, y + 4 * u, name, kAmber, .75f);
    if (squad.waiting) {
      const std::string what = ready ? "CALL IN" : std::to_string(int(game_->nextCall) + 1) + " s";
      label(x + (cw - Renderer::textWidth(what, small)) / 2, y + 14 * u, what, ready ? kGood : kInk, .75f);
    } else {
      if (face) drawPortrait(*face, x + 3 * u, y + 4 * u, 16 * u);
      else r_->rect(x + 3 * u, y + 4 * u, 16 * u, 16 * u, rgb(0x400808, 170));
      label(x + 21 * u, y + 12 * u, up ? std::to_string(up) + "/" + std::to_string(people) : "LOST", up ? kInk : kBad, .75f);
      const float f = health / std::max(most, 1.f);
      r_->rect(x + 3 * u, y + 22 * u, cw - 6 * u, 2.5f * u, rgb(0x282c2e));
      r_->rect(x + 3 * u, y + 22 * u, (cw - 6 * u) * f, 2.5f * u, f > .6f ? kGood : f > .3f ? kWarn : kBad);
    }
    if (mx_ >= x && mx_ < x + cw && my_ >= y && my_ < y + ch) tip = squad.name + (squad.waiting ? ": waiting down the road. Click to call them in" : "");
    buttons_.push_back({x, y, cw, ch, [this, q](bool right) { pickSquad(q, right); }});
  }
  if (tip.empty()) return;
  const float tw = Renderer::textWidth(tip, small) + 12 * u, tx = (W - tw) / 2, ty = y - 15 * u;
  panel(tx, ty, tw, 13 * u);
  label(tx + 6 * u, ty + 3.5f * u, tip, kInk, .75f);
}

}  // namespace neo
