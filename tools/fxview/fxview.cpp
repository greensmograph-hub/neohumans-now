// Shows every visual effect in the real renderer, and reloads the data files while it runs.
//   fxview                       window: Left/Right next effect, Up/Down next set, Space again, R reload, +/- zoom, 1-3 speed
//   fxview --start singularity   begin there
// Without a person watching, at a fixed 60 frames a second:
//   --sheet OUT.png [--set powers|ground|status|weather|other] [--at 0.35] [--from N] [--tiles CxR]   many effects in one picture
//   --strip NAME:OUT.png         one effect at twelve moments
//   --raw OUT.rgb NAME,NAME,...  a film of them (raw rgb24), with names
//   --bench                      the cost of each effect, and of a crowded battle
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "client/effects.h"
#include "client/looks.h"
#include "core/png.h"
#include "combat/data.h"
#include "game/game.h"
#include "platform/platform.h"

using namespace neo;

struct Item { std::string set, id; };

class Stage {
 public:
  bool init(const std::string& assets, int w, int h, std::string& error) {
    dir_ = assets + "/data";
    win_.reset(createWindow("Neohumans effects", w, h, error));
    if (!win_ || !(r = Renderer::create(error)) || !looks_.load(*r, assets, error)) return false;
    std::vector<std::string> errors;
    defs_ = loadDefs(loadData(dir_ + "/units.txt", errors), errors);
    rules_.addFolder(assets + "/../combat/data");
    rules_.addFile(dir_ + "/battle.def");
    if (!rules_.link()) { error = rules_.errors().empty() ? "the combat rules did not load" : rules_.errors()[0]; return false; }
    game = std::make_unique<Game>(defs_, makeRules(rules_, loadData(dir_ + "/powers.txt", errors), 1, errors), 7);
    World& world = game->world;
    // The widest flat, open spot near the middle of town.
    float best = -1;
    for (float x = 60; x < 196; x += 4) for (float z = 60; z < 196; z += 4) {
      float open = 30;
      for (auto& p : world.props) open = std::min(open, distXZ(p.pos, {x, 0, z}) - propDef(p.type).radius);
      for (int i = 0; i < 24; i++) for (float d = 3; d < open; d += 1) { Vec3 q = Vec3{x, 0, z} + yawDir(float(i) * kTau / 24) * d; q.y = world.groundHeight(q.x, q.z); if (std::fabs(q.y - kCityLevel) > .3f || world.voxels.topBelow(q.x, 60, q.z) > q.y + .6f) open = d; }
      if (open > best) { best = open; centre = {x, kCityLevel, z}; }
    }
    centre.y = world.groundHeight(centre.x, centre.z);
    hero_ = game->spawn("skylance", Team::Heroes, centre, kPi * .5f);
    foe_ = game->spawn("enforcer", Team::Villains, centre, -kPi * .5f);
    r->setTerrain(world.heights(), kTerrainN, kTerrainStep, world.groundTypes(), kGroundN, kWaterLevel);
    r->syncVoxels(world.voxels, 1 << 30);
    errors.clear();
    if (!reload(errors)) { error = errors[0]; return false; }
    return true;
  }
  bool reload(std::vector<std::string>& errors) {
    blocks_ = Effects::read(dir_, errors);
    fx.load(blocks_, errors);
    items.clear();
    for (auto& b : blocks_) {
      auto starts = [&](const char* s) { return b.id.rfind(s, 0) == 0; };
      if (b.type == "look") items.push_back({"powers", b.id});
      else if (b.type == "effect") {
        const bool world = b.where.find("world") != std::string::npos;
        const bool once = b.id.ends_with("_start") || b.id.ends_with("_end");
        if (world && starts("field_")) items.push_back({"ground", b.id});
        else if (starts("status_") || (starts("travel_") && !once) || b.id == "event_lock_on") items.push_back({"status", b.id});
        else if (starts("scene_")) items.push_back({"weather", b.id});
        else if (!starts("p_") && b.where.find("powers") == std::string::npos) items.push_back({"other", b.id});
      }
    }
    for (auto& e : errors) std::fprintf(stderr, "%s\n", e.c_str());
    return errors.empty();
  }

  void start(const Item& it, bool wipe = true) {
    if (wipe) { fx.clear(); flash_ = rgb(0, 0); cam.focus = centre; }
    fx.update(0, game->world);
    item = it;
    t = 0; stage_ = 0; hitAt_ = -1; aura_.clear(); bolt_ = false;
    const Vec3 right = normalize(Vec3{cam.right.x, 0, cam.right.z} + Vec3{1e-4f, 0, 0});
    from = centre - right * 5.5f; to = centre + right * 5.5f;
    Unit &h = *game->unit(hero_), &f = *game->unit(foe_);
    for (Unit* u : {&h, &f}) { u->down = false; }
    h.pos = h.prevPos = from; h.yaw = h.prevYaw = dirYaw(to - from);
    f.pos = f.prevPos = to; f.yaw = f.prevYaw = dirYaw(from - to);
    if (it.set != "powers") { f.pos = f.prevPos = it.set == "status" ? centre : centre + Vec3{400, 0, 0}; h.pos = h.prevPos = centre + Vec3{400, 0, 0}; if (it.set == "ground") f.pos = f.prevPos = centre; }
  }
  // Acts the power out: cast, flight or beam, then the hit, using only what this look defines itself.
  void step(float dt) {
    const Vec3 hand = from + Vec3{0, 1.2f, 0} + normalize(to - from) * .6f, chest = to + Vec3{0, 1.1f, 0};
    if (item.set == "powers") {
      const DataBlock* b = look(item.id);
      auto own = [&](const char* k) { return b && b->find(k); };
      const bool self = own("cast") && !own("hit") && !own("area") && !own("wave") && !own("bolt");
      if (stage_ == 0) {
        fx.power(item.id, Moment::Cast, self ? from : hand, self ? 1.9f : 1.2f, self ? Vec3{0, 1, 0} : to - from, tint);
        if (own("dash")) fx.power(item.id, Moment::Dash, from, 1.6f, {0, 1, 0}, tint);
        stage_ = 1;
      }
      if (stage_ == 1 && t >= .12f) {
        static const char* near[] = {"heat_drain", "transfusion", "mend", "aegis", "untouchable", "back_on_your_feet", "field_repair", "mind_link", "help_up", "haymaker", "flurry", "nerve_strike", "swat", "mecha_grab", "kaiju_swat", "unmake", "withering_touch", "rapid_healing", "share_luck", "drown_grip", "deep_gift"};
        const bool touch = std::any_of(std::begin(near), std::end(near), [&](const char* c) { return item.id == c; });
        stage_ = 2;
        if (self) { aura_ = fx.moment(item.id, Moment::Aura); }
        else if (own("wave")) {
          static const char* cones[] = {"furnace_breath", "gale_punch", "tidal_wave", "force_wall", "grave_chill", "dazzle", "wing_gale", "static_wave"};
          const bool cone = std::any_of(std::begin(cones), std::end(cones), [&](const char* c) { return item.id == c; });
          fx.power(item.id, Moment::Wave, from, cone ? 11.f : 8.f, cone ? to - from : Vec3{0, 1, 0}, tint);
        }
        else if (own("beam") && !touch) { fx.powerBeam(item.id, hand, chest, .9f, tint); hitAt_ = t; }
        else if (own("slash")) { fx.power(item.id, Moment::Slash, chest, 1.5f, to - from, tint); hitAt_ = t; }
        else if (touch) { fx.power(item.id, Moment::Slash, chest, 1.2f, to - from, tint); fx.power(item.id, Moment::Hit, chest, 1.5f, to - from, tint); hitAt_ = t; }
        else if (own("bolt") || (own("hit") && !own("area"))) { bolt_ = true; shot_ = hand; }
        else hitAt_ = t;
        if (own("area") && !bolt_) { fx.power(item.id, Moment::Area, centre + (to - centre) * .4f, 4.5f, {0, 1, 0}, tint); }
        if (own("dash")) fx.power(item.id, Moment::Dash, to, 1.6f, {0, 1, 0}, tint);
      }
      if (bolt_) {
        const Vec3 v = normalize(chest - shot_) * 46;
        fx.powerBolt(item.id, shot_, v, .6f, tint, dt);
        shot_ += v * dt;
        if (dot(chest - shot_, v) < 0) { bolt_ = false; hitAt_ = t; if (own("area")) fx.power(item.id, Moment::Area, to + Vec3{0, .4f, 0}, 2.6f, {0, 1, 0}, tint); else fx.power(item.id, Moment::Hit, chest, 1.5f, normalize(from - to), tint); }
      }
      if (hitAt_ >= 0 && own("aura")) aura_ = fx.moment(item.id, Moment::Aura);
      if (!aura_.empty() && t < 2.4f) fx.sustain(aura_, self ? from : to, 1.9f, dt, tint);
    } else if (item.set == "ground") { if (stage_ == 0) { fx.field(item.id, centre, 4.5f, 2.2f, tint); stage_ = 1; } }
    else if (item.set == "status") fx.sustain(item.id, centre, 1.9f, dt, tint);
    else if (item.set == "weather") fx.sustain(item.id, centre, 22, dt, tint);
    else if (stage_ == 0) { fx.play(item.id, centre + Vec3{0, item.id.rfind("field", 0) == 0 ? 0 : .5f, 0}, item.id == "collapse_big" ? 5.f : 2.6f, {0, 1, 0}, tint); stage_ = 1; }
    t += dt;
    time += dt;
    fx.update(dt, game->world);
    fx.takeShake();
  }
  void draw(int w, int h, bool bodies = true) {
    r->begin(cam, w, h, time);
    for (auto& p : game->world.props) {
      if (!p.alive || !r->sceneryVisible(p.pos, 6)) continue;
      ModelInstance m;
      m.model = looks_.prop(p.type);
      m.xform = makeTransform(p.pos, rotY(p.yaw), {p.scale, p.scale, p.scale});
      m.tintA = p.tint; m.tintB = rgb(0xd0ccc0); m.fixed = true;
      r->model(m);
    }
    if (bodies) for (UnitId id : {hero_, foe_}) {
      const Unit& u = *game->unit(id);
      if (!r->visible(u.pos, 3)) continue;
      const Look& l = looks_.forUnit(*r, *u.def);
      Mat4 bones[kBones];
      poseToMatrices(targetPose(u, time), l.rig->joints, l.rig->body >= 0 ? l.rig->align : nullptr, rootTransform(u, 1, l.rig->baseHeight), bones);
      if (l.rig->body >= 0) { BodyInstance b; b.body = l.rig->body; b.bones = bones; b.costume = &l.costume; r->body(b); }
    }
    fx.draw(*r, cam, game->world);
    const Color f = fx.takeFlash();
    if (f.a > flash_.a) flash_ = f;
    if (flash_.a > 1) { r->setFlash(flash_); flash_.a = uint8_t(flash_.a * .78f); }
    r->end();
  }
  float length() const { return item.set == "powers" ? 2.2f : item.set == "ground" ? 2.8f : item.set == "other" ? 1.8f : 1.6f; }
  const DataBlock* look(const std::string& id) const { for (auto& b : blocks_) if (b.type == "look" && b.id == id) return &b; return nullptr; }

  std::unique_ptr<Window> win_;
  std::unique_ptr<Renderer> r;
  std::unique_ptr<Game> game;
  Effects fx;
  std::vector<Item> items;
  Item item;
  Camera cam;
  Vec3 centre, from, to;
  float t = 0, time = 0;
  Color tint = rgb(0xffd060);

 private:
  nh::combat::Database rules_;
  std::string dir_, aura_;
  std::vector<DataBlock> blocks_;
  Defs defs_;
  Looks looks_;
  UnitId hero_ = -1, foe_ = -1;
  int stage_ = 0;
  float hitAt_ = -1;
  bool bolt_ = false;
  Vec3 shot_;
  Color flash_ = rgb(0, 0);
};

int main(int argc, char** argv) {
  std::string sheet, strip, film, set, start, names, error;
  float at = .34f, zoom = 0;
  int first = 0, cols = 6, rows = 5, w = 1280, h = 720;
  bool bench = false;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--sheet") sheet = next(); else if (a == "--strip") strip = next(); else if (a == "--set") set = next(); else if (a == "--at") at = float(std::atof(next()));
    else if (a == "--from") first = std::atoi(next()); else if (a == "--tiles") std::sscanf(next(), "%dx%d", &cols, &rows); else if (a == "--start") start = next();
    else if (a == "--raw") { film = next(); names = next(); } else if (a == "--bench") bench = true; else if (a == "--size") std::sscanf(next(), "%dx%d", &w, &h); else if (a == "--zoom") zoom = float(std::atof(next()));
    else { std::puts("see the top of tools/fxview/fxview.cpp for the options"); return 2; }
  }
  const bool tiles = !sheet.empty() || !strip.empty();
  if (tiles) { w = 480; h = 300; }
  std::string assets = NEO_SOURCE_ASSETS, probe;
  if (!readFile(assets + "/data/effects.txt", probe)) assets = executableDir() + "/assets";
  Stage s;
  if (!s.init(assets, w, h, error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
  s.cam.pixelsPerMetre = zoom > 0 ? zoom : tiles ? 14.f : 11.f;
  auto caption = [&](const std::string& c) { s.r->rect(6, 6, Renderer::textWidth(c, 2) + 10, 22, rgb(0x101418, 190)); s.r->text(11, 9, 2, c, rgb(0xffe9a0)); s.r->flushUi(); };
  auto find = [&](const std::string& n) { for (size_t i = 0; i < s.items.size(); i++) if (s.items[i].id == n) return int(i); return -1; };
  s.start({"other", ""}); s.draw(w, h);
  std::vector<uint8_t> px;

  if (tiles) {
    if (!strip.empty()) { cols = 4; rows = 3; }
    std::vector<uint8_t> out(size_t(w * cols) * size_t(h * rows) * 3, 20);
    auto paste = [&](int n) {
      s.r->readPixels(w, h, px);
      for (int y = 0; y < h; y++) std::memcpy(&out[(size_t(n / cols * h + y) * size_t(w * cols) + size_t(n % cols * w)) * 3], &px[size_t(y * w) * 3], size_t(w) * 3);
    };
    if (!strip.empty()) {
      const size_t c = strip.find(':');
      const int i = find(strip.substr(0, c));
      if (i < 0) { std::fprintf(stderr, "no effect called %s\n", strip.substr(0, c).c_str()); return 1; }
      sheet = strip.substr(c + 1);
      s.start(s.items[size_t(i)]);
      const float when[12] = {.03f, .1f, .16f, .22f, .30f, .36f, .42f, .52f, .7f, .95f, 1.3f, 1.8f};
      for (int n = 0, f = 0; n < 12; f++) { s.fx.draw(*s.r, s.cam, s.game->world); s.step(1 / 60.f); if (s.t >= when[n]) { s.draw(w, h); caption(s.item.id + " " + std::to_string(int(s.t * 1000)) + " ms"); paste(n++); } }
    } else {
      int n = 0, k = 0;
      for (auto& it : s.items) {
        if (!set.empty() && it.set != set) continue;
        if (k++ < first || n >= cols * rows) continue;
        s.start(it);
        // Ground effects and weather need a moment to fill up.
        const float stop = it.set == "powers" ? at + (s.look(it.id) && (s.look(it.id)->find("hit") || s.look(it.id)->find("bolt")) && !s.look(it.id)->find("beam") ? .14f : 0.f) : it.set == "other" ? at * .6f : 1.3f;
        while (s.t < stop) { s.fx.draw(*s.r, s.cam, s.game->world); s.step(1 / 60.f); }
        s.draw(w, h);
        caption(it.id);
        paste(n++);
      }
    }
    return writePng(sheet, w * cols, h * rows, out.data()) ? 0 : 1;
  }

  if (!film.empty()) {
    FILE* f = std::fopen(film.c_str(), "wb");
    if (!f) return 1;
    std::string n;
    for (size_t i = 0; i <= names.size(); i++) {
      if (i < names.size() && names[i] != ',') { n += names[i]; continue; }
      const int k = find(n);
      n.clear();
      if (k < 0) continue;
      s.start(s.items[size_t(k)]);
      const float len = s.length() * .78f;
      for (int q = 0; s.t < len; q++) { if (q % 2) s.fx.draw(*s.r, s.cam, s.game->world); s.step(1 / 60.f); if (q % 2) continue; s.draw(w, h); std::string c = s.item.id; for (char& ch : c) if (ch == '_') ch = ' '; caption(c); s.r->readPixels(w, h, px); std::fwrite(px.data(), 1, px.size(), f); }
    }
    std::fclose(f);
    return 0;
  }

  if (bench) {
    struct Row { std::string id; size_t most; float cover; };
    std::vector<Row> all;
    for (auto& it : s.items) {
      s.start(it);
      Row q{it.id, 0, 0};
      while (s.t < 1.6f) { s.step(1 / 30.f); s.fx.draw(*s.r, s.cam, s.game->world); q.most = std::max(q.most, s.fx.count()); q.cover = std::max(q.cover, s.fx.coverage()); }
      all.push_back(q);
    }
    std::sort(all.begin(), all.end(), [](const Row& a, const Row& b) { return a.most > b.most; });
    std::printf("%zu effects. Most particles:\n", all.size());
    for (size_t i = 0; i < 12; i++) std::printf("  %-28s %5zu particles, smoke and fire over %.2f screens\n", all[i].id.c_str(), all[i].most, double(all[i].cover));
    std::printf("  median %zu\n", all[all.size() / 2].most);
    // A crowded battle: a power going off twelve times a second, five hazards, twenty bodies with statuses.
    for (int pass = 0; pass < 2; pass++) {
      const bool crowd = pass == 1;
      s.start({"other", ""});
      s.cam.pixelsPerMetre = 9;
      Rng g{5};
      std::vector<std::string> looks = s.fx.lookNames();
      double tUpdate = 0, tDraw = 0, tFrame = 0, worst = 0;
      size_t most = 0; float cover = 0;
      if (crowd) for (const char* f : {"field_flames", "field_toxic_cloud", "field_gravity_well", "field_smoke", "field_ice_sheet"}) s.fx.field(f, s.centre + Vec3{g.range(-14.f, 14.f), 0, g.range(-14.f, 14.f)}, 5, 60);
      const int frames = 240, warm = 60;
      for (int f = 0; f < frames; f++) {
        const double a = timeSeconds();
        if (crowd) {
          if (f % 5 == 0) { const std::string& l = looks[g.next() % looks.size()]; const Vec3 p = s.centre + Vec3{g.range(-16.f, 16.f), .4f, g.range(-12.f, 12.f)}; s.fx.power(l, Moment(g.range(0, 3)), p, g.range(1.5f, 6.f)); }
          const char* st[] = {"status_burning", "status_charged", "status_poisoned", "status_force_field", "status_stunned"};
          for (int u = 0; u < 20; u++) s.fx.sustain(st[u % 5], s.centre + Vec3{float(u % 5) * 5 - 10, 0, float(u / 5) * 5 - 8}, 1.8f, 1 / 60.f);
        }
        s.fx.update(1 / 60.f, s.game->world);
        const double b = timeSeconds();
        s.time += 1 / 60.f;
        s.draw(w, h, false);
        const double c = timeSeconds();
        s.r->readPixels(8, 8, px);   // wait for the picture to be finished
        s.win_->swap();
        const double d = timeSeconds();
        if (f >= warm) { tUpdate += b - a; tDraw += c - b; tFrame += d - a; worst = std::max(worst, d - a); most = std::max(most, s.fx.count()); cover = std::max(cover, s.fx.coverage()); }
      }
      const double k = 1000.0 / (frames - warm);
      std::printf("%s: update %.2f ms, submit %.2f ms, whole frame %.1f ms (worst %.1f); up to %zu particles, %.1f screens of smoke and fire asked for, %d draws\n", crowd ? "Crowded battle" : "Empty street", tUpdate * k, tDraw * k, tFrame * k, worst * 1000, most, double(cover), s.r->stats().draws);
    }
    return 0;
  }

  InputState in;
  int cur = std::max(0, start.empty() ? 0 : find(start));
  float speed = 1;
  double last = timeSeconds();
  s.start(s.items[size_t(cur)]);
  s.win_->setVsync(true);
  while (!in.quit) {
    s.win_->poll(in);
    const int n = int(s.items.size());
    for (auto& e : in.events) {
      if (e.type != InputEvent::KeyDown) continue;
      const int was = cur;
      if (e.key == Key::Right) cur = (cur + 1) % n;
      else if (e.key == Key::Left) cur = (cur + n - 1) % n;
      else if (e.key == Key::Down || e.key == Key::Up) { const int d = e.key == Key::Down ? 1 : n - 1; do cur = (cur + d) % n; while (s.items[size_t(cur)].set == s.items[size_t(was)].set && cur != was); }
      else if (e.key == Key::R) { const std::string id = s.item.id; std::vector<std::string> errors; s.reload(errors); cur = std::max(0, find(id)); }
      else if (e.key == Key::Equals) s.cam.pixelsPerMetre = std::min(s.cam.pixelsPerMetre * 1.2f, 30.f);
      else if (e.key == Key::Minus) s.cam.pixelsPerMetre = std::max(s.cam.pixelsPerMetre / 1.2f, 3.f);
      else if (e.key == Key::Num1) speed = .2f; else if (e.key == Key::Num2) speed = .5f; else if (e.key == Key::Num3) speed = 1;
      else if (e.key == Key::Escape) in.quit = true;
      else if (e.key != Key::Space) continue;
      s.start(s.items[size_t(cur)]);
    }
    const double now = timeSeconds();
    s.step(std::min(float(now - last), .05f) * speed);
    last = now;
    if (s.t > s.length()) s.start(s.items[size_t(cur)], false);
    int fw, fh;
    s.win_->framebufferSize(fw, fh);
    if (fw < 16 || fh < 16) { sleepSeconds(.05); continue; }
    s.draw(fw, fh);
    caption(s.item.set + "  " + s.item.id + "   " + std::to_string(cur + 1) + "/" + std::to_string(n) + "   " + std::to_string(s.fx.count()) + " particles");
    s.win_->swap();
    sleepSeconds(.002);
  }
  return 0;
}
