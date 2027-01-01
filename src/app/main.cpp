#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "client/client.h"
#include "client/creature_lab.h"
#include "client/quick_menu.h"
#include "core/png.h"
#include "platform/platform.h"

using namespace neo;

static const char* kUsage =
    "neohumans [options]\n"
    "  --debug           quick battle setup (F2 in game or Creature Lab)\n"
    "  --creatures       edit a biped and press Enter to try it in battle\n"
    "  --species N       select a creature (1-based) for the lab or first hero\n"
    "  --seed N          which city to build (default 7)\n"
    "  --size WxH        window size (default 1280x720)\n"
    "  --demo            the battle plays itself\n"
    "  --perf            show timings\n"
    "For tests and screenshots, at a fixed 60 frames a second of game time:\n"
    "  --skip S          play the first S seconds without drawing them\n"
    "  --frames N        quit after N frames\n"
    "  --shot F:PATH     save frame F as a PNG (repeatable)\n"
    "  --raw N:PATH      write every Nth frame as raw rgb24 video\n"
    "  --zoom Z --focus X,Z --yaw DEG --no-hud\n";

int main(int argc, char** argv) {
  uint32_t seed = 7;
  int w = 1280, h = 720, frames = 0;
  bool lab = false, setup = false, explicitSeed = false;
  int species = 0;
  bool demo = false, perf = false, hud = true;
  float skip = 0, zoom = 0, fx = -1, fz = -1, yaw = 1e9f;
  std::vector<std::pair<int, std::string>> shots;
  FILE* raw = nullptr;
  int rawEvery = 1;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--seed") { seed = uint32_t(std::atoi(next())); explicitSeed = true; }
    else if (a == "--size") std::sscanf(next(), "%dx%d", &w, &h);
    else if (a == "--debug") setup = true;
    else if (a == "--creatures") lab = true;
    else if (a == "--species") species = std::max(1, std::atoi(next()));
    else if (a == "--demo") demo = true;
    else if (a == "--perf") perf = true;
    else if (a == "--no-hud") hud = false;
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
  if (!win) { std::fprintf(stderr, "Could not open a window: %s\n", error.c_str()); return 1; }
  auto renderer = Renderer::create(error);
  if (!renderer) { std::fprintf(stderr, "Could not start the renderer: %s\n", error.c_str()); return 1; }

  std::string assets = executableDir() + "/assets", probe;
  if (!readFile(assets + "/data/units.txt", probe)) assets = NEO_SOURCE_ASSETS;
  Client client;
  if (!client.init(*renderer, assets, error)) { std::fprintf(stderr, "Could not load the game files: %s\n", error.c_str()); return 1; }
  std::unique_ptr<CreatureLab> editor;
  if (lab || species) editor = std::make_unique<CreatureLab>(client.looks(), seed, std::max(0, species - 1));
  auto battle = [&]() {
    if (editor) {
      client.unitDefs().units.at("skylance").look = editor->design();
      editor.reset();
    }
    const double t0 = timeSeconds();
    client.newBattle(seed);
    std::printf("City ready in %.2f s\n", timeSeconds() - t0);
  };
  std::unique_ptr<QuickMenu> menu;
  auto openMenu = [&]() {
    bool first = !menu;
    if (first) {
      // Keep roster rolls separate from city generation and scripted replays.
      uint32_t rollSeed = explicitSeed || frames ? seed : uint32_t(uint64_t(timeSeconds()*1000000));
      menu = std::make_unique<QuickMenu>(client.unitDefs(), client.looks().bestiary(), rollSeed, client.looks().catalog());
    }
    menu->refresh(client.looks().bestiary(), editor ? &editor->design() : nullptr);
    if (first && editor) { menu->key(Key::C); menu->key(Key::A); }
    setup = true;
  };
  bool started = !lab && !setup;
  if (started) battle();
  if (setup) openMenu();
  client.showPerf = perf;
  client.showHud = hud;
  client.setDemo(demo);
  const bool scripted = frames > 0;
  if (scripted || demo) client.showHelp = false;
  if (started) client.skip(skip);
  if (zoom > 0) client.setZoom(zoom);
  if (fx >= 0) client.focusOn({fx, kCityLevel, fz});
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
    if (!setup && std::any_of(in.events.begin(), in.events.end(), [](const auto& e) {
      return e.type==InputEvent::KeyDown && e.key==Key::F2;
    })) {
      openMenu();
      in.events.clear();
    }
    if (setup) {
      auto result = menu->frame(*renderer, client.looks(), in, dt, fw, fh);
      if (result != QuickMenu::Editing) {
        setup = false;
        in.events.clear();
        if (result == QuickMenu::Start) {
          editor.reset();
          client.quickBattle(seed, menu->squad(), menu->foes());
          started = true;
        } else if (!started && !lab) {
          battle();
          started = true;
        }
      }
    }
    if (!setup && editor && editor->frame(*renderer, in, dt, fw, fh)) {
      battle();
      started = true;
      client.showHelp = false;
      in.events.clear();
    }
    if (!setup && !editor) {
      client.input(in, dt, fw, fh, std::max(1.f, std::round(float(fh) / 540)));
      if (std::exchange(client.wantFullscreen, false)) win->toggleFullscreen();
      client.frame(dt, fw, fh);
    }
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
                s.triangles / 1000, static_cast<unsigned long long>(started ? client.game().checksum() : 0));
  }
  if (raw) std::fclose(raw);
  renderer.reset();
  return 0;
}
