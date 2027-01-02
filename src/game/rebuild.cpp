// Damage that stays, and putting it right. A district of the campaign is the same streets every time; this
// breaks the buildings that were broken before, sets down what the institution has built, and lets the heroes
// go and mend it all with their own hands, or put up something new.
#include <cstdio>
#include "game/game.h"
#include "world/dwellings.h"
#include "world/works.h"

namespace neo {
namespace {
constexpr float kReach = 7;                  // metres from the walls, to be working on them
constexpr int kAround = 10;                  // voxels round a building that are cleared with it
constexpr int kSteps = 14;                   // big pieces that each trade sets down, not one block at a time
bool mendable(const Building& b) { for (const char* k : {"house", "shop", "apartment", "office", "bank", "warehouse", "cabin", "watchtower", "tent", "work"}) if (b.kind == k) return true; return isDwelling(b.kind); }
int solid(const World& w, const Building& b) { int n = 0; for (int y = b.lo.y; y <= b.hi.y; y++) for (int z = b.lo.z; z <= b.hi.z; z++) for (int x = b.lo.x; x <= b.hi.x; x++) n += w.voxels.get(x, y, z) != 0; return n; }
Vec3 middleOf(const Building& b) { return Vec3{float(b.lo.x + b.hi.x + 1), float(b.lo.y) * 2, float(b.lo.z + b.hi.z + 1)} * (.5f * kVoxel); }
bool lights(uint8_t m) { return m == mat::GlassLit || m == mat::LampGlow || m == mat::CyanGlow || m == mat::RedGlow; }
std::string dwellingName(std::string s) { s[0] = char(s[0] - 32); for (char& c : s) if (c == '_') c = ' '; return s; }
std::string called(const std::string& kind) { return kind == "house" ? "Family house" : kind == "shop" ? "Corner shop" : kind == "apartment" ? "Apartments" : kind == "office" ? "Office block" : kind == "bank" ? "The bank" : kind == "warehouse" ? "Warehouse" : kind == "cabin" ? "Cabin" : kind == "watchtower" ? "Lookout" : kind == "tent" ? "Field tent" : isDwelling(kind) ? dwellingName(kind) : "Our building"; }
}  // namespace

// ------------------------------------------------------------------ how the streets look
void Game::putUp(int i, const std::string& shape) {
  Building& b = world.buildings[size_t(i)];
  const int sunk = world.map.biome == Biome::City ? 0 : 6;
  world.voxels.fill(b.lo, b.hi, 0);
  const Volume v = makeWork(shape, b.hi.x - b.lo.x + 1, b.hi.z - b.lo.z + 1, sunk, world.seed + uint32_t(i));
  world.voxels.stamp(v, b.lo);
  b.kind = shape == "lot" ? "lot" : "work";   // an empty one is nothing to mend
  b.hi = {b.lo.x + v.nx - 1, std::min(b.lo.y + v.ny - 1, world.voxels.sizeY() - 1), b.lo.z + v.nz - 1};
  b.support = measureSupport(world.voxels, b.lo, b.hi);
  b.voxels = 0;
  for (int n : b.support) b.voxels += n;
  world.refreshNav(Vec3{float(b.lo.x), 0, float(b.lo.z)} * kVoxel, Vec3{float(b.hi.x + 1), 0, float(b.hi.z + 1)} * kVoxel);
}

// Knocks holes in it, low down for the most part, until about that much is gone.
void Game::breakBuilding(int i, int percent, Rng& r) {
  const Building b = world.buildings[size_t(i)];
  const int keep = b.voxels * (100 - std::min(percent, 92)) / 100;
  const Vec3 lo = Vec3{float(b.lo.x), float(b.lo.y), float(b.lo.z)} * kVoxel, hi = Vec3{float(b.hi.x), float(b.hi.y), float(b.hi.z)} * kVoxel;
  const float corner = r.range(0.f, 1.f), other = r.range(0.f, 1.f);
  for (int n = 0; n < 60 && solid(world, b) > keep; n++) {
    // From one corner inwards, so that it looks like something hit it.
    const float k = .15f + .85f * float(n) / 30;
    const Vec3 c{lerp(lo.x, hi.x, std::clamp(corner + r.range(-k, k), 0.f, 1.f)), lerp(lo.y + 1, hi.y, r.unit() * (n % 3 ? .9f : .35f)), lerp(lo.z, hi.z, std::clamp(other + r.range(-k, k), 0.f, 1.f))};
    world.gust(c, r.range(2.f, 3.8f), 260);
    for (int tries = 0; world.settling() && tries < 12; tries++) for (auto& p : world.updateStructures()) world.depositRubble(p, makeTransform(Vec3{float(p.origin.x), float(p.origin.y), float(p.origin.z)} * kVoxel, Quat{}));
  }
}

void Game::dressStreets(const Skirmish& s) {
  auto& all = world.buildings;
  std::vector<int> near;
  for (size_t i = 0; i < all.size(); i++) if (mendable(all[i])) near.push_back(int(i));
  std::stable_sort(near.begin(), near.end(), [&](int a, int b) { return distXZ(middleOf(all[size_t(a)]), scene0_) < distXZ(middleOf(all[size_t(b)]), scene0_); });
  // Something new goes where there is room for it, close to the middle of things.
  const int least = world.map.biome == Biome::City ? 32 : 18;
  for (auto& lot : s.lots) {
    auto fits = [&](int i) { if (i < 0 || i >= int(all.size()) || !mendable(all[size_t(i)]) || std::find(lots.begin(), lots.end(), i) != lots.end()) return false; const Building& b = all[size_t(i)]; return b.hi.x - b.lo.x + 1 >= least && b.hi.z - b.lo.z + 1 >= least; };
    int at = fits(lot.building) ? lot.building : -1;
    for (size_t k = 0; k < near.size() && at < 0; k++) if (fits(near[k]) && std::none_of(s.lots.begin(), s.lots.end(), [&](auto& o) { return o.building == near[k]; })) at = near[k];
    if (at < 0) break;
    lots.push_back(at);
  }
  for (size_t k = 0; k < lots.size(); k++) putUp(lots[k], s.lots[k].shape);

  Rng r(world.seed * 13u + 5);
  std::vector<std::pair<int, int>> todo;
  for (auto& [i, lost] : s.scars) if (i >= 0 && i < int(all.size()) && mendable(all[size_t(i)]) && lost > 0) todo.push_back({i, lost});
  if (todo.empty() && s.ruin >= 5) {   // nobody saw it happen: the nearest ones then
    int left = s.ruin * 4;
    for (size_t k = 0; k < near.size() && left > 0 && todo.size() < 6; k++) { if (!mendable(all[size_t(near[k])]) || (all[size_t(near[k])].kind == "work" && s.ruin < 60)) continue;  const int lost = std::min(left, r.range(35, 85)); todo.push_back({near[k], std::max(lost, 15)}); left -= lost; }
  }
  // What it looked like, before any of it is broken.
  std::vector<std::pair<IVec3, Volume>> whole;
  auto frame = [&](const Building& b) {
    const IVec3 lo{std::max(0, b.lo.x - kAround), b.lo.y, std::max(0, b.lo.z - kAround)}, hi{std::min(world.voxels.sizeX() - 1, b.hi.x + kAround), b.hi.y, std::min(world.voxels.sizeZ() - 1, b.hi.z + kAround)};
    return std::pair<IVec3, Volume>{lo, world.voxels.extract(lo, hi)};
  };
  if (s.rebuild) {
    for (auto& t : todo) whole.push_back(frame(all[size_t(t.first)]));
    for (int i : lots) lotsThen_.push_back(frame(all[size_t(i)]));
  }
  // The neighbours get away with it: what is not on the list is put back as it was.
  std::vector<std::pair<IVec3, Volume>> spared;
  for (size_t k = 0; k < near.size() && !todo.empty(); k++) {
    const Building& b = all[size_t(near[k])];
    if (std::any_of(todo.begin(), todo.end(), [&](auto& t) { return t.first == near[k]; })) continue;
    if (std::any_of(todo.begin(), todo.end(), [&](auto& t) { const Building& o = all[size_t(t.first)]; return b.lo.x - 24 <= o.hi.x && b.hi.x + 24 >= o.lo.x && b.lo.z - 24 <= o.hi.z && b.hi.z + 24 >= o.lo.z; })) spared.push_back({b.lo, world.voxels.extract(b.lo, b.hi)});
  }
  for (auto& [i, lost] : todo) breakBuilding(i, lost, r);
  for (auto& [lo, v] : spared) { const IVec3 hi{lo.x + v.nx - 1, lo.y + v.ny - 1, lo.z + v.nz - 1}; world.voxels.fill(lo, hi, 0); world.voxels.stamp(v, lo); world.refreshNav(Vec3{float(lo.x), 0, float(lo.z)} * kVoxel, Vec3{float(hi.x + 1), 0, float(hi.z + 1)} * kVoxel); }
  if (s.rebuild) for (size_t k = 0; k < todo.size(); k++) {
    if (!s.going.empty() && s.goingLot < int(lots.size()) && todo[k].first == lots[size_t(s.goingLot)]) continue;   // that one makes way
    addSite(todo[k].first, whole[k].second, whole[k].first, called(all[size_t(todo[k].first)].kind), false, todo[k].second, 0);
  }
  broken_ = todo;
  voxelsThen_.clear();
  for (auto& b : all) voxelsThen_.push_back(mendable(b) ? solid(world, b) : 0);
  for (auto& p : world.props) if (p.alive && p.hp > 0 && world.voxels.solid(p.pos + Vec3{0, .6f, 0})) p.alive = false;   // under the rubble
}

std::vector<std::pair<int, int>> Game::scarsNow() const {
  std::vector<std::pair<int, int>> out;
  for (size_t i = 0; i < world.buildings.size() && i < voxelsThen_.size(); i++) {
    const Building& b = world.buildings[i];
    if (!mendable(b) || b.voxels <= 0) continue;
    int before = 0;
    for (auto& x : broken_) if (x.first == int(i)) before = x.second;
    for (auto& x : sites) if (x.building == int(i)) before = x.fresh ? 0 : int(std::lround(float(x.lost) * (1 - x.share())));
    const bool fresh = std::any_of(sites.begin(), sites.end(), [&](const BuildSite& x) { return x.building == int(i); });
    int lost = before;
    if (!fresh) if (const int now = solid(world, b); now < voxelsThen_[i] - b.voxels / 50) lost = std::max(before, 100 - now * 100 / b.voxels);
    if (lost >= 8) out.push_back({int(i), std::min(100, lost)});
  }
  std::stable_sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.second > b.second; });
  if (out.size() > 12) out.resize(12);
  return out;
}

// ------------------------------------------------------------------ building sites
// want: how the whole region from lo on should look in the end. ready: the share that is there already.
void Game::addSite(int i, const Volume& want, IVec3 lo, const std::string& name, bool fresh, int lost, float ready) {
  BuildSite s;
  s.building = i; s.name = name; s.fresh = fresh; s.lost = lost; s.lo = lo;
  s.hi = {lo.x + want.nx - 1, lo.y + want.ny - 1, lo.z + want.nz - 1};
  auto add = [&](int k, int x, int y, int z, uint8_t m) { s.todo[k].push_back({uint16_t(x), uint16_t(y), uint16_t(z), m}); };
  for (int y = 0; y < want.ny; y++) for (int z = 0; z < want.nz; z++) for (int x = 0; x < want.nx; x++) {
    const uint8_t m = want.v[want.idx(x, y, z)], now = world.voxels.get(lo.x + x, lo.y + y, lo.z + z);
    if (m == now) continue;
    if (now) add(0, lo.x + x, lo.y + y, lo.z + z, 0);
    if (!m) continue;
    add(1, lo.x + x, lo.y + y, lo.z + z, lights(m) ? uint8_t(mat::Glass) : m);   // dark until the power is back
    if (lights(m)) add(2, lo.x + x, lo.y + y, lo.z + z, m);
  }
  std::reverse(s.todo[0].begin(), s.todo[0].end());   // from the top down
  const float size = fresh ? 1.5f : std::clamp(std::sqrt(float(s.todo[1].size()) / 9000), .45f, 1.5f);
  for (int k = 0; k < 3; k++) s.worth[k] = s.todo[k].empty() ? 0 : (k == 1 ? 42.f : 20.f) * size;
  // What was done on other nights.
  float done = clamp01(ready) * (s.worth[0] + s.worth[1] + s.worth[2]);
  for (int k = 0; k < 3; k++) { s.done[k] = std::min(done, s.worth[k]); done -= s.done[k]; }
  sites.push_back(std::move(s));
}

int Game::siteAt(Vec3 p) const {
  for (size_t i = 0; i < sites.size(); i++) { const BuildSite& s = sites[i]; if (!s.whole() && p.x >= float(s.lo.x) * kVoxel && p.x <= float(s.hi.x + 1) * kVoxel && p.z >= float(s.lo.z) * kVoxel && p.z <= float(s.hi.z + 1) * kVoxel) return int(i); }
  return -1;
}

float Game::skill(const Unit& u, Trade t) const {
  float v = u.minion ? .14f : 1;
  if (t == Trade::Clear && rules->grip(u.combat, {2.5f, 2, "rock"}).can) v *= 2.4f;
  if (t == Trade::Raise && (u.def->flies || u.height > 4)) v *= 2.2f;
  if (t == Trade::Power) {
    bool charged = false;
    auto live = [&](const PowerDef* p) { if (!p) return; charged |= p->shape == PowerShape::Chain || p->shape == PowerShape::Beam; for (const char* k : {"electr", "arc", "volt", "static", "lightning", "plasma", "tech", "light"}) charged |= p->fx.find(k) != std::string::npos; };
    live(u.def->basic.empty() ? rules->arsenal(u.combat, -1) : rules->power(u.def->basic));
    for (int i = 0; i < kPowerSlots; i++) live(slotPower(u, i));
    if (charged) v *= 2.4f;
  }
  return v;
}

int Game::lotAt(Vec3 p) const {
  for (size_t i = 0; i < lots.size(); i++) if (const Building& b = world.buildings[size_t(lots[i])]; lotOpen(int(i)) && p.x >= float(b.lo.x) * kVoxel && p.x <= float(b.hi.x + 1) * kVoxel && p.z >= float(b.lo.z) * kVoxel && p.z <= float(b.hi.z + 1) * kVoxel) return int(i);
  return -1;
}
void Game::choose(const std::string& id, int lot) {
  for (size_t i = 0; i < lots.size() && lot < 0; i++) if (lotOpen(int(i))) lot = int(i);
  if (!mayChoose() || !lotOpen(lot)) return;
  const int keySite = lots[size_t(lot)];
  const auto& [corner, was] = lotsThen_[size_t(lot)];
  for (auto& o : skirmish_->offers) if (o.id == id && o.why.empty()) {
    chosen = id; chosenLot = lot;
    skirmish_->going = o.shape; skirmish_->goingName = o.name;
    // Whatever stood there makes way.
    sites.erase(std::remove_if(sites.begin(), sites.end(), [&](const BuildSite& s) { return s.building == keySite; }), sites.end());
    for (auto& u : units) if (!u.orders.empty() && u.orders.front().type == Order::Mend) u.orders.clear();   // the numbers have changed
    const Building& b = world.buildings[size_t(keySite)];
    const int sunk = world.map.biome == Biome::City ? 0 : 6;
    const Volume up = makeWork(o.shape, b.hi.x - b.lo.x + 1, b.hi.z - b.lo.z + 1, sunk, world.seed + uint32_t(keySite));
    Volume want(was.nx, std::max(was.ny, up.ny), was.nz);
    std::copy(was.v.begin(), was.v.end(), want.v.begin());
    const int ox = b.lo.x - corner.x, oz = b.lo.z - corner.z;
    want.box(ox, 0, oz, ox + b.hi.x - b.lo.x, want.ny - 1, oz + b.hi.z - b.lo.z, 0);
    for (int y = 0; y < up.ny; y++) for (int z = 0; z < up.nz; z++) for (int x = 0; x < up.nx; x++) if (const uint8_t m = up.v[up.idx(x, y, z)]) want.set(ox + x, y, oz + z, m);
    addSite(keySite, want, corner, o.name, true, 0, skirmish_->raised);
    emit({Fx::Message, {}, {}, 1, {}, "GOING UP: " + o.name});
    for (auto& u : units) if (u.active && !u.down && u.team == Team::Heroes && u.orders.empty() && !u.drives()) { Order w; w.type = Order::Mend; w.prop = int(sites.size()) - 1; w.pos = sites.back().middle(); u.orders.push_back(w); }
    return;
  }
}

void Game::startRebuild() {
  if (!skirmish_->going.empty()) {
    skirmish_->offers = {{"going", skirmish_->goingName, "", "", skirmish_->going, "", 0}};
    choose("going", skirmish_->goingLot);
    chosen.clear(); chosenLot = -1;
    skirmish_->offers.clear();
  }
  raidIn_ = 40;
  nextGroup_ = 0;
  tickRebuild();
}

void Game::packUp() {
  if (!rebuilding() || outcome != Outcome::Playing) return;
  for (auto& u : units) if (u.active && !u.down && u.team == Team::Villains && u.alert == Alert::Fighting) { emit({Fx::Message, {}, {}, 1, {}, "NOT WITH THEM HERE"}); return; }
  outcome = Outcome::Won;
  objective = "Done for tonight";
  progress.clear(); markers.clear();
}

void Game::tickRebuild() {
  // The pieces that the work so far has earned.
  for (size_t i = 0; i < sites.size(); i++) {
    BuildSite& s = sites[i];
    if ((tickCount + int(i) * 2) % 6) continue;
    const int budget = 9000;
    int laid = 0;
    IVec3 lo{1 << 30, 0, 1 << 30}, hi{-1, 0, -1};
    Vec3 mid;
    for (int k = 0; k < 3 && laid < budget; k++) {
      const auto& todo = s.todo[k];
      const float f = s.worth[k] > 0 ? s.done[k] / s.worth[k] : 1;
      const size_t upTo = f >= 1 ? todo.size() : size_t(std::floor(f * kSteps) / kSteps * float(todo.size()));
      for (; s.at[k] < upTo && laid < budget; s.at[k]++, laid++) {
        const auto& b = todo[s.at[k]];
        world.voxels.set(b.x, b.y, b.z, b.mat);
        lo = {std::min(lo.x, int(b.x)), 0, std::min(lo.z, int(b.z))}; hi = {std::max(hi.x, int(b.x)), 0, std::max(hi.z, int(b.z))};
        mid += Vec3{float(b.x), float(b.y), float(b.z)} * kVoxel;
      }
      if (s.at[k] < upTo) break;   // one trade after the other
    }
    if (!laid) continue;
    const Vec3 a = Vec3{float(lo.x), 0, float(lo.z)} * kVoxel, b = Vec3{float(hi.x + 1), 0, float(hi.z + 1)} * kVoxel;
    world.refreshNav(a, b);
    // Nobody gets walled in.
    for (auto& u : units) if (u.active && u.move == Move::Ground && u.scale.usesPaths && u.pos.x > a.x - .5f && u.pos.x < b.x + .5f && u.pos.z > a.z - .5f && u.pos.z < b.z + .5f && !world.nav.walkable(u.pos, .1f)) { u.pos = world.nav.nearestWalkable(u.pos, u.radius(), 24); u.pos.y = world.floorHeight(u.pos.x, kCityLevel + .5f, u.pos.z); u.prevPos = u.pos; u.path.clear(); }
    mid = mid * (1 / float(laid));
    if (time > 1) { emit({Fx::CollapseDust, {mid.x, world.groundHeight(mid.x, mid.z) + .3f, mid.z}, {}, 1.6f}); emit({Fx::Spark, mid, {0, 1, 0}, 1, s.trade() == Trade::Power || s.whole() ? rgb(0x70e8ff) : rgb(0xffc860)}); }
    if (s.whole() && s.at[1] == s.todo[1].size() && s.at[2] == s.todo[2].size()) {
      Building& done = world.buildings[size_t(s.building)];
      if (s.fresh) { done.kind = "work"; done.hi.y = s.hi.y; }
      done.support = measureSupport(world.voxels, done.lo, done.hi);
      done.voxels = 0;
      for (int n : done.support) done.voxels += n;
      if (time > 1) { shout(s.middle() + Vec3{0, 6, 0}, s.fresh ? "IT STANDS!" : "GOOD AS NEW!", rgb(0x90ffb0), 1.3f); for (auto& u : units) if (u.active && !u.down && u.citizen.role == Civic::Walker && distXZ(u.pos, s.middle()) < 30) u.citizen.cheer = 3; }
    }
  }
  if (outcome != Outcome::Playing) return;
  if (!standing()) { outcome = Outcome::Lost; objective = defeat = skirmish_->lost; progress.clear(); markers.clear(); emit({Fx::Message, {}, {}, 1, {}, "DRIVEN OFF"}); return; }
  for (auto& s : sites) s.hands = 0;
  for (auto& u : units) if (u.active && !u.down && u.team == Team::Heroes && !u.orders.empty() && u.orders.front().type == Order::Mend && u.orders.front().prop < int(sites.size()) && u.orders.front().prop >= 0) sites[size_t(u.orders.front().prop)].hands++;

  // Somebody would rather it stayed broken.
  const bool open = std::any_of(sites.begin(), sites.end(), [](const BuildSite& s) { return !s.whole(); });
  if (nextGroup_ < groups_.size() && open && (raidIn_ -= kTick) <= 0) {
    const Vec3 dir = normalize(Vec3{entry_.x - scene0_.x, 0, entry_.z - scene0_.z}), across{dir.z, 0, -dir.x};
    for (int k = 0; nextGroup_ < groups_.size(); k++) { Vec3 at = entry_ + across * (k % 2 ? -7.f : 7.f) + dir * float(k / 2) * 6.f; at.x = std::clamp(at.x, 10.f, kWorldSize - 10); at.z = std::clamp(at.z, 10.f, kWorldSize - 10); sendGroup(groups_[nextGroup_++], at, true); }
    emit({Fx::Message, {}, {}, 1, {}, skirmish_->theirs.empty() ? "TROUBLE" : "TROUBLE: " + skirmish_->theirs[0].name});
  }
  if (tickCount % 5) return;
  for (auto& u : units) if (u.marching && hostile(Team::Heroes, u.team) && (distXZ(u.pos, u.march) < 5 + u.radius() || u.stuck > 3)) u.marching = false;
  // The squads lend a hand wherever it is open.
  if (tickCount % 30 == 0) for (auto& u : units) if (u.active && !u.down && u.minion && u.team == Team::Heroes && u.orders.empty() && u.target < 0) {
    int best = -1;
    for (size_t i = 0; i < sites.size(); i++) if (!sites[i].whole() && distXZ(sites[i].middle(), u.pos) < 60 && (best < 0 || distXZ(sites[i].middle(), u.pos) < distXZ(sites[size_t(best)].middle(), u.pos))) best = int(i);
    if (best >= 0) { Order w; w.type = Order::Mend; w.prop = best; w.pos = sites[size_t(best)].middle(); u.orders.push_back(w); }
  }
  int foes = 0;
  markers.clear();
  for (auto& u : units) if (u.active && !u.down && hostile(Team::Heroes, u.team) && u.team != Team::Hunters && !u.vitals.fleeing) { foes++; if (tickCount % 60 == 0 && !u.marching && !unit(u.target)) u.target = nearestEnemy(u, 500, false); if (std::none_of(markers.begin(), markers.end(), [&](const Marker& m) { return distXZ(m.at, u.pos) < 18; })) markers.push_back({u.pos}); }
  int left = 0;
  for (auto& s : sites) if (!s.whole()) { left++; markers.push_back({s.middle(), float(std::max(s.hi.x - s.lo.x, s.hi.z - s.lo.z)) * kVoxel * .5f, true}); }
  char buf[96];
  if (foes) std::snprintf(buf, sizeof buf, "%d of them are spoiling the work", foes);
  else if (left) std::snprintf(buf, sizeof buf, "%d to put right. Right-click one to work on it", left);
  else std::snprintf(buf, sizeof buf, "Pick a building and an empty lot, or call it a night");
  progress = buf;
  if (!left && !foes && !mayChoose()) {
    outcome = Outcome::Won;
    objective = skirmish_->won; progress.clear(); markers.clear();
    emit({Fx::Message, {}, {}, 1, {}, "WHOLE AGAIN"});
  }
}

// One tick of working on a site: getting there, then hammering, lifting or wiring.
void Game::mendStep(Unit& u, Order& o, bool& finished) {
  if (o.prop < 0 || o.prop >= int(sites.size()) || u.drives()) { finished = true; return; }
  if (sites[size_t(o.prop)].whole()) {   // on to the next one, without being asked
    int next = -1;
    for (size_t i = 0; i < sites.size(); i++) if (!sites[i].whole() && (next < 0 || distXZ(sites[i].middle(), u.pos) < distXZ(sites[size_t(next)].middle(), u.pos))) next = int(i);
    if (next < 0 || u.orders.size() > 1) { finished = true; return; }
    o.prop = next; o.pos = sites[size_t(next)].middle(); u.path.clear();
  }
  // Whoever comes to stop it comes first.
  if (const UnitId foe = nearestEnemy(u, 15, true); foe >= 0 && engage(u, foe)) return;
  BuildSite& s = sites[size_t(o.prop)];
  const float edge = float(kAround) * kVoxel, x0 = float(s.lo.x) * kVoxel + edge, x1 = float(s.hi.x + 1) * kVoxel - edge, z0 = float(s.lo.z) * kVoxel + edge, z1 = float(s.hi.z + 1) * kVoxel - edge;
  const Vec3 wall{std::clamp(u.pos.x, x0, x1), u.pos.y, std::clamp(u.pos.z, z0, z1)};
  const float d = distXZ(u.pos, wall);
  const Trade t = s.trade();
  const float high = s.at[1] < s.todo[1].size() ? float(s.todo[1][s.at[1]].y) * kVoxel : float(s.hi.y) * kVoxel;
  if (d > kReach + u.radius() || (u.move == Move::Travel)) {
    // To its own place along the walls, so that they do not all stand in one spot.
    const float turn = float(u.id % 8) * kTau / 8;
    const Vec3 to{std::clamp(s.middle().x + std::sin(turn) * 99, x0 - 2.5f, x1 + 2.5f), 0, std::clamp(s.middle().z + std::cos(turn) * 99, z0 - 2.5f, z1 + 2.5f)};
    const Vec3 near{std::clamp(u.pos.x, x0 - 2.f, x1 + 2.f), 0, std::clamp(u.pos.z, z0 - 2.f, z1 + 2.f)};
    steerTo(u, u.def->flies ? to : world.nav.nearestWalkable(u.orders.size() == 1 && u.stuck < .5f && distXZ(to, scene0_) < 70 ? to : near, u.radius(), 12), 1.2f);
    return;
  }
  if (u.move == Move::Air) { u.pathGoal = Vec3{u.pathGoal.x, high + 1, u.pathGoal.z}; if (distXZ(u.pathGoal, u.pos) > 6) u.pathGoal = {u.pos.x, high + 1, u.pos.z}; }
  else moveGround(u, {});
  faceTowards(u, s.middle(), 1.5f);
  const float good = skill(u, t);
  s.done[size_t(t)] = std::min(s.worth[size_t(t)], s.done[size_t(t)] + kTick * good);
  if (u.act == Act::None && (tickCount + u.id * 7) % 20 == 0) {
    const Vec3 at{lerp(wall.x, s.middle().x, .15f), t == Trade::Raise ? std::min(high, u.pos.y + 6) : world.groundHeight(wall.x, wall.z) + 1.2f, lerp(wall.z, s.middle().z, .15f)};
    startAct(u, t == Trade::Clear ? Act::Strike : t == Trade::Raise ? Act::Lift : Act::Beam, .55f, at);
    u.combo++;
    const PowerDef* p = basicPower(u);
    emit({Fx::Spark, at, normalize(u.pos - at) + Vec3{0, 1, 0}, 1, good > 2 && p ? p->color : rgb(0xffd080)});
  }
}

}  // namespace neo
