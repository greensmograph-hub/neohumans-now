#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <utility>
#include "client/client.h"
#include "core/png.h"
#include "creator/creator.h"
#include "lair/lair.h"
#include "platform/platform.h"

using namespace neo;

// Which screen has the window. Each has its own input and frame calls in the loop below.
enum class Screen { Battle, HeroCreator, Lair };

static const char* kUsage =
    "neohumans [options]\n"
    "  --seed N          which city to build (default 7)\n"
    "  --size WxH        window size (default 1280x720)\n"
    "  --team A,B,..     unit ids to play as, from assets/data/units.txt\n"
    "  --tour N          no fight: the team crosses the city, and the camera follows hero N\n"
    "  --harbor          fight in the bay instead of the city\n"
    "  --map NAME        city, forest, desert, mountains or coast\n"
    "  --city-edge       the city's last street along the north side of a wild map\n"
    "  --demo            the battle plays itself\n"
    "  --battle          skip the hero creator and start with the usual four\n"
    "  --creator PAGE    start on a page of the hero creator: heroes, body, costume, powers...\n"
    "  --lair PAGE       start in the lair, where creatures are made: creatures, body, limbs, head, parts, skin, fighting\n"
    "  --beast ID        the creature to show there\n"
    "  --beasts DIR      keep saved creatures in this folder\n"
    "  --heroes DIR      keep saved heroes in this folder\n"
    "  --perf            show timings\n"
    "  --version         print the version\n"
    "  --mute            start with sound muted\n"
    "  --fight ID[:N],ID  creatures from beasts.txt to let loose at the start, N of each\n"
    "  --play ID,ID      fight as these creatures instead of the heroes\n"
    "For tests and screenshots, at a fixed 60 frames a second of game time:\n"
    "  --skip S          play the first S seconds without drawing them\n"
    "  --frames N        quit after N frames\n"
    "  --shot F:PATH     save frame F as a PNG (repeatable)\n"
    "  --raw N:PATH      write every Nth frame as raw rgb24 video\n"
    "  --undercut         cut the legs off the tallest building first\n"
    "  --lift            heroes, a mecha and a kaiju hold something up, to look at\n"
    "  --zoom Z --focus X,Z --yaw DEG --no-hud\n"
    "  --hero ID         the saved hero to show in the creator, or to fight with\n"
    "  --random N        a random hero instead, always the same for one N\n"
    "  --points P        how many points a random hero has\n"
    "  --pose N          0 stand, 1 ready, 2 run, 3 fly, 4 punch, 5 blast, 6 cast, 7 leap\n"
    "  --look KEY=VALUE  change one thing about the hero shown (repeatable)\n"
    "  --click F:X,Y     press the mouse there on frame F (repeatable)\n"
    "  --drag F:X,Y:X,Y  press on frame F at the first place, let go four frames later at the second\n"
    "  --saved-team      take the picked heroes, or the one shown, straight into battle\n";

int main(int argc, char** argv) {
  uint32_t seed = 7;
  MapSpec map;
  int w = 1280, h = 720, frames = 0;
  bool lift = false, harbour = false, demo = false, perf = false, hud = true, undercut = false, mute = false;
  float skip = 0, zoom = 0, fx = -1, fz = -1, yaw = 1e9f;
  int tour = -1;
  std::vector<std::string> team;
  std::vector<std::pair<int, std::string>> shots;
  bool battle = false, creating = false, lurking = false, savedTeam = false;
  std::string page = "heroes", heroId, beastId;
  std::filesystem::path heroDir = userDataDir() / "heroes", beastDir = userDataDir() / "creatures";
  int dice = -1, points = 100, pose = 0;
  struct Click { int frame; float x, y; };
  struct Drag { int frame; float x, y, toX, toY; };
  std::vector<Drag> drags;
  std::vector<Click> clicks;
  std::vector<std::pair<std::string, int>> foes;
  std::vector<std::string> play;
  DataBlock dress;
  FILE* raw = nullptr;
  int rawEvery = 1;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--seed") seed = uint32_t(std::atoi(next()));
    else if (a == "--size") std::sscanf(next(), "%dx%d", &w, &h);
    else if (a == "--demo") demo = true;
    else if (a == "--tour") tour = std::atoi(next());
    else if (a == "--team") { std::string s = next(); for (size_t at = 0, c; at <= s.size(); at = c + 1) { c = std::min(s.find(',', at), s.size()); if (c > at) team.push_back(s.substr(at, c - at)); } }
    else if (a == "--harbor") harbour = true;
    else if (a == "--map") { const std::string n = next(); if (!biomeFromName(n, map.biome)) { std::fprintf(stderr, "no such map: %s\n", n.c_str()); return 2; } }
    else if (a == "--city-edge") map.cityEdge = true;
    else if (a == "--perf") perf = true;
    else if (a == "--mute") mute = true;
    else if (a == "--lift") lift = true;
    else if (a == "--battle") battle = true;
    else if (a == "--creator") { creating = true; page = next(); }
    else if (a == "--lair") { lurking = true; page = next(); }
    else if (a == "--beast") beastId = next();
    else if (a == "--beasts") beastDir = next();
    else if (a == "--heroes") heroDir = next();
    else if (a == "--hero") heroId = next();
    else if (a == "--random") dice = std::atoi(next());
    else if (a == "--points") points = std::atoi(next());
    else if (a == "--pose") pose = std::atoi(next());
    else if (a == "--saved-team") savedTeam = true;
    else if (a == "--fight" || a == "--play") {
      std::stringstream list(next());
      for (std::string one; std::getline(list, one, ',');) {
        const size_t c = one.find(':');
        const int n = c == std::string::npos ? 1 : std::clamp(std::atoi(one.c_str() + c + 1), 1, 200);
        const std::string id = "beast:" + one.substr(0, c);
        if (a == "--fight") foes.push_back({id, n}); else play.insert(play.end(), size_t(n), id);
      }
      battle = true;
    }
    else if (a == "--look") { const std::string s = next(); const size_t c = s.find('='); if (c != std::string::npos) setValue(dress, s.substr(0, c), s.substr(c + 1)); }
    else if (a == "--click") { Click c{}; if (std::sscanf(next(), "%d:%f,%f", &c.frame, &c.x, &c.y) == 3) clicks.push_back(c); }
    else if (a == "--drag") { Drag c{}; if (std::sscanf(next(), "%d:%f,%f:%f,%f", &c.frame, &c.x, &c.y, &c.toX, &c.toY) == 5) drags.push_back(c); }
    else if (a == "--no-hud") hud = false;
    else if (a == "--undercut") undercut = true;
    else if (a == "--frames") frames = std::atoi(next());
    else if (a == "--skip") skip = float(std::atof(next()));
    else if (a == "--zoom") zoom = float(std::atof(next()));
    else if (a == "--yaw") yaw = float(std::atof(next())) * kPi / 180;
    else if (a == "--focus") std::sscanf(next(), "%f,%f", &fx, &fz);
    else if (a == "--raw") { std::string s = next(); size_t c = s.find(':'); if (c != std::string::npos) { rawEvery = std::max(1, std::atoi(s.c_str())); raw = std::fopen(s.c_str() + c + 1, "wb"); } }
    else if (a == "--shot") { std::string s = next(); size_t c = s.find(':'); if (c != std::string::npos) { shots.push_back({std::atoi(s.c_str()), s.substr(c + 1)}); frames = std::max(frames, shots.back().first + 1); } }
    else if (a == "--version") { std::puts("Neohumans " NEO_VERSION); return 0; }
    else { std::fputs(kUsage, a == "--help" ? stdout : stderr); return a == "--help" ? 0 : 2; }
  }

  std::string error;
  std::unique_ptr<Window> win(createWindow("Neohumans " NEO_VERSION, w, h, error));
  if (!win) { showError("Could not open a window: " + error); return 1; }
  auto renderer = Renderer::create(error);
  if (!renderer) { showError("Could not start the renderer: " + error); return 1; }

  std::string assets = executableDir() + "/assets", probe;
  if (!readFile(assets + "/data/units.txt", probe)) assets = NEO_SOURCE_ASSETS;
  Client client;
  if (!client.init(*renderer, assets, error)) { showError("Could not load the game files: " + error); return 1; }
  const bool scripted = frames > 0;
  auto startBattle = [&](const std::vector<std::string>& heroes) {
    const double t0 = timeSeconds();
    client.newBattle(seed, heroes);
    for (auto& [id, n] : foes) client.unleash(id, n);
    std::printf("Map ready in %.2f s\n", timeSeconds() - t0);
  };
  client.harbour = harbour;
  client.map = map;
  Creator creator(*renderer, client, heroDir, assets + "/heroes");
  const Rulebook rules{client.combatData(), client.looks().catalog()};
  if (const auto* e = creator.roster().find(heroId)) creator.edit(e->hero); else if (!heroId.empty()) { showError("There is no hero called " + heroId); return 1; }
  if (dice >= 0) creator.edit(randomHero(rules, uint32_t(dice), points, false));
  if (!dress.values.empty()) { Hero h = creator.hero(); mergeValues(h.look, dress); if (const std::string* b = dress.find("body")) h.body = *b; if (const std::string* f = dress.find("form")) h.form = *f; creator.edit(h); }
  creator.open(page);
  creator.pose(pose);
  Lair lair(*renderer, client, beastDir);
  if (!beastId.empty() && !lair.show(beastId)) { showError("There is no creature called " + beastId); return 1; }
  lair.open(page);
  lair.pose(pose);
  // Players meet their heroes first; demos and scripted runs go straight to the fight.
  Screen screen = creating || (!battle && !demo && !scripted && team.empty() && tour < 0) ? Screen::HeroCreator : Screen::Battle;
  if (lurking) screen = Screen::Lair;
  if (savedTeam) { if (!creator.enlistTeam(error)) { showError(error); return 1; } screen = Screen::Battle; }
  for (auto& id : team) if (!client.unitDefs().find(id)) { showError("There is no character called " + id); return 1; }
  for (auto& id : play) if (!client.unitDefs().find(id)) { showError("There is no creature called " + id.substr(6)); return 1; }
  for (auto& f : foes) if (!client.unitDefs().find(f.first)) { showError("There is no creature called " + f.first.substr(6)); return 1; }
  if (!play.empty()) team = play;
  if (tour >= 0) client.tour(seed, team.empty() ? movers() : team, tour);
  else if (screen == Screen::Battle) startBattle(savedTeam ? creator.battleTeam : team);
  client.showPerf = perf;
  client.showHud = hud;
  client.setDemo(demo);
  if (mute) client.setMuted(true);
  if (!scripted) client.startAudio();
  if (scripted || demo) client.showHelp = false;
  if (screen == Screen::Battle) { if (undercut) client.undercutTallest(); if (lift) client.stageLifting(); client.skip(skip); }
  if (zoom > 0) client.setZoom(zoom);
  if (fx >= 0) client.focusOn({fx, screen == Screen::Battle ? client.focusHeight(fx, fz) : kCityLevel, fz});
  if (yaw < 1e8f) { client.setYaw(yaw); creator.turn(yaw); lair.turn(yaw); }
  win->setVsync(!scripted);

  InputState in;
  double last = timeSeconds(), simMax = 0, total = 0;
  for (int f = 0; !in.quit && (!scripted || f < frames); f++) {
    win->poll(in);
    const double now = timeSeconds();
    float dt = float(now - last);
    last = now;
    if (scripted) dt = 1 / 60.f;
    int fw, fh;
    win->framebufferSize(fw, fh);
    if (fw < 16 || fh < 16) { sleepSeconds(.05); continue; }  // minimised
    for (auto& c : clicks) {
      if (c.frame == f) pushMouse(in, InputEvent::MouseDown, MouseButton::Left, c.x, c.y);
      if (c.frame + 1 == f) pushMouse(in, InputEvent::MouseUp, MouseButton::Left, c.x, c.y);
    }
    for (auto& c : drags) if (f >= c.frame && f <= c.frame + 4) {
      const float t = float(f - c.frame) / 4;
      pushMouse(in, f == c.frame ? InputEvent::MouseDown : f == c.frame + 4 ? InputEvent::MouseUp : InputEvent::MouseMove, MouseButton::Left, lerp(c.x, c.toX, t), lerp(c.y, c.toY, t));
    }
    client.audio().setAmbientEnabled(screen == Screen::Battle);
    switch (screen) {
      case Screen::Battle:
        client.input(in, dt, fw, fh, std::max(1.f, std::round(float(fh) / 540)));
        client.frame(dt, fw, fh);
        if (std::exchange(client.wantHeroes, false)) { screen = Screen::HeroCreator; creator.open("heroes"); }
        break;
      case Screen::HeroCreator:
        creator.input(in);
        creator.frame(dt, fw, fh);
        if (std::exchange(creator.wantLair, false)) { screen = Screen::Lair; lair.open("creatures"); }
        if (std::exchange(creator.wantBattle, false)) { screen = Screen::Battle; startBattle(creator.battleTeam); last = timeSeconds(); }
        else if (std::exchange(creator.wantReturn, false)) screen = Screen::Battle;
        break;
      case Screen::Lair:
        lair.input(in);
        lair.frame(dt, fw, fh);
        if (std::exchange(lair.wantHeroes, false)) { screen = Screen::HeroCreator; creator.open("heroes"); }
        if (std::exchange(lair.wantBattle, false)) {
          if (!creator.enlistTeam(error)) creator.battleTeam.clear();   // the usual four then
          std::vector<std::string> side = creator.battleTeam;
          if (lair.playAs) { side.insert(side.begin(), lair.unit); if (side.size() > 4) side.resize(4); if (side.size() == 1) for (const char* friendly : {"big_monday", "quickstep", "madame_static"}) side.push_back(friendly); }
          screen = Screen::Battle;
          startBattle(side);
          if (!lair.playAs) client.unleash(lair.unit, lair.howMany);
          last = timeSeconds();
        }
        break;
    }
    if (std::exchange(client.wantFullscreen, false) || std::exchange(creator.wantFullscreen, false) || std::exchange(lair.wantFullscreen, false)) win->toggleFullscreen();
    for (auto& s : shots) if (s.first == f) { std::vector<uint8_t> px; renderer->readPixels(fw, fh, px); if (!writePng(s.second, fw, fh, px.data())) std::fprintf(stderr, "could not write %s\n", s.second.c_str()); }
    if (raw && f % rawEvery == 0) { std::vector<uint8_t> px; renderer->readPixels(fw, fh, px); std::fwrite(px.data(), 1, px.size(), raw); }
    win->swap();
    const double spent = timeSeconds() - now;
    total += spent;
    simMax = std::max(simMax, spent);
    // Without working vsync (some drivers ignore it) do not spin flat out.
    if (!scripted && spent < 1 / 250.) sleepSeconds(1 / 250. - spent);
    if (!scripted && !in.focused) sleepSeconds(.02);
  }
  if (scripted) {
    const RenderStats& s = renderer->stats();
    std::printf("%d frames, %.1f ms average, %.1f ms worst; sim %.2f ms, draw %.2f ms; last frame %d draws, %dk triangles; checksum %016llx\n", frames, total / frames * 1000, simMax * 1000, double(client.tickMs), double(client.drawMs), s.draws,
                s.triangles / 1000, static_cast<unsigned long long>(client.hasBattle() ? client.game().checksum() : 0));
  }
  if (raw) std::fclose(raw);
  renderer.reset();
  return 0;
}
