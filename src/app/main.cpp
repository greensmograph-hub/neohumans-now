#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "client/client.h"
#include "core/png.h"
#include "platform/platform.h"

using namespace neo;

static const char* kUsage =
    "neohumans [options]\n"
    "  --seed N          which city to build (default 7)\n"
    "  --size WxH        window size (default 1280x720)\n"
    "  --team A,B,..     unit ids to play as, from assets/data/units.txt (F4 swaps teams in the game)\n"
    "  --tour N          no fight: the team crosses the city, and the camera follows hero N\n"
    "  --harbor          fight in the bay instead of the city (F2 swaps in the game)\n"
    "  --map NAME        city, forest, desert, mountains or coast (F4 goes through them in the game)\n"
    "  --city-edge       the city's last street along the north side of a wild map (F5)\n"
    "  --demo            the battle plays itself\n"
    "  --perf            show timings\n"
    "For tests and screenshots, at a fixed 60 frames a second of game time:\n"
    "  --skip S          play the first S seconds without drawing them\n"
    "  --frames N        quit after N frames\n"
    "  --shot F:PATH     save frame F as a PNG (repeatable)\n"
    "  --raw N:PATH      write every Nth frame as raw rgb24 video\n"
    "  --undercut         cut the legs off the tallest building first\n"
    "  --zoom Z --focus X,Z --yaw DEG --no-hud\n";

int main(int argc, char** argv) {
  uint32_t seed = 7;
  MapSpec map;
  int w = 1280, h = 720, frames = 0;
  bool harbour = false, demo = false, perf = false, hud = true, undercut = false;
  float skip = 0, zoom = 0, fx = -1, fz = -1, yaw = 1e9f;
  int tour = -1;
  std::vector<std::string> team;
  std::vector<std::pair<int, std::string>> shots;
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
    else if (a == "--no-hud") hud = false;
    else if (a == "--undercut") undercut = true;
    else if (a == "--frames") frames = std::atoi(next());
    else if (a == "--skip") skip = float(std::atof(next()));
    else if (a == "--zoom") zoom = float(std::atof(next()));
    else if (a == "--yaw") yaw = float(std::atof(next())) * kPi / 180;
    else if (a == "--focus") std::sscanf(next(), "%f,%f", &fx, &fz);
    else if (a == "--raw") { std::string s = next(); size_t c = s.find(':'); if (c != std::string::npos) { rawEvery = std::max(1, std::atoi(s.c_str())); raw = std::fopen(s.c_str() + c + 1, "wb"); } }
    else if (a == "--shot") { std::string s = next(); size_t c = s.find(':'); if (c != std::string::npos) { shots.push_back({std::atoi(s.c_str()), s.substr(c + 1)}); frames = std::max(frames, shots.back().first + 1); } }
    else { std::fputs(kUsage, a == "--help" ? stdout : stderr); return a == "--help" ? 0 : 2; }
  }

  std::string error;
  std::unique_ptr<Window> win(createWindow("Neohumans", w, h, error));
  if (!win) { showError("Could not open a window: " + error); return 1; }
  auto renderer = Renderer::create(error);
  if (!renderer) { showError("Could not start the renderer: " + error); return 1; }

  std::string assets = executableDir() + "/assets", probe;
  if (!readFile(assets + "/data/units.txt", probe)) assets = NEO_SOURCE_ASSETS;
  Client client;
  if (!client.init(*renderer, assets, error)) { showError("Could not load the game files: " + error); return 1; }
  client.harbour = harbour;
  client.map = map;
  const double t0 = timeSeconds();
  for (auto& id : team) if (!client.unitDefs().find(id)) { showError("There is no character called " + id); return 1; }
  if (tour >= 0) client.tour(seed, team.empty() ? movers() : team, tour); else client.newBattle(seed, team);
  std::printf("Map ready in %.2f s\n", timeSeconds() - t0);
  client.showPerf = perf;
  client.showHud = hud;
  client.setDemo(demo);
  const bool scripted = frames > 0;
  if (scripted || demo) client.showHelp = false;
  if (undercut) client.undercutTallest();
  client.skip(skip);
  if (zoom > 0) client.setZoom(zoom);
  if (fx >= 0) client.focusOn({fx, client.focusHeight(fx, fz), fz});
  if (yaw < 1e8f) client.setYaw(yaw);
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
    client.input(in, dt, fw, fh, std::max(1.f, std::round(float(fh) / 540)));
    if (std::exchange(client.wantFullscreen, false)) win->toggleFullscreen();
    client.frame(dt, fw, fh);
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
                s.triangles / 1000, static_cast<unsigned long long>(client.game().checksum()));
  }
  if (raw) std::fclose(raw);
  renderer.reset();
  return 0;
}
