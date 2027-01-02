#include <cstdio>
#include <fstream>
#include <filesystem>
#include <cstdlib>
#include <cstring>
#include <random>
#include <sstream>
#include <utility>
#include "app/benchmark.h"
#include "client/client.h"
#include "core/png.h"
#include "creator/creator.h"
#include "creator/home.h"
#include "creator/options.h"
#include "garage/garage.h"
#include "lair/lair.h"
#include "platform/platform.h"
#include "warmap/warmap.h"

using namespace neo;

// Which screen has the window. Each has its own input and frame calls in the loop below.
enum class Screen { Home, Battle, HeroCreator, Lair, Garage, SpeedTest, Options, Map };

static const char* kUsage =
    "neohumans [options]\n"
    "  --seed N          which city to build (default 7)\n"
    "  --size WxH        window size (default 1280x720)\n"
    "  --team A,B,..     unit ids to play as, from assets/data/units.txt\n"
    "  --tour N          no fight: the team crosses the city, and the camera follows hero N\n"
    "  --harbor          fight in the bay instead of the city\n"
    "  --map NAME        city, forest, desert, mountains or coast\n"
    "  --city-edge       the city's last street along the north side of a wild map\n"
    "  --habitat ID      who lives there: jungle, hive, machine, reef or grave (habitats.txt)\n"
    "  --held            with --habitat: a human place they hold, not their own home\n"
    "  --demo            the battle plays itself\n"
    "  --battle          skip the hero creator and start with the usual four\n"
    "  --creator PAGE    start on a page of the hero creator: heroes, body, costume, powers...\n"
    "  --lair PAGE       start in the lair, where creatures are made: creatures, body, limbs, head, parts, skin, fighting\n"
    "  --beast ID        the creature to show there\n"
    "  --beasts DIR      keep saved creatures in this folder\n"
    "  --heroes DIR      keep saved heroes in this folder\n"
    "  --perf            show timings\n"
    "  --benchmark       the speed test: three fights, then one result to read out\n"
    "  --bench-scale S   a shorter or longer one\n"
    "  --quality NAME    lowest, low, medium, high or auto; kept for next time unless scripted\n"
    "  --version         print the version\n"
    "  --mute            start with sound muted\n"
    "  --fight ID[:N],ID  creatures from beasts.txt to let loose at the start, N of each\n"
    "  --play ID,ID      fight as these creatures instead of the heroes\n"
    "  --story N         play the story from chapter N\n"
    "  --lesson PART     the tutorial: basics or powers, or campaign for the one on the map\n"
    "  --campaign N      the campaign's map, after N nights played by themselves\n"
    "  --lead ID         how that campaign is led: army, for one with no heroes\n"
    "  --scale ID        of that campaign: city, region or world\n"
    "  --preset ID       what it is about: supervillain, hero_war or sandbox\n"
    "  --sheet NAME      open on the map: projects, operations, rivals, team, news, headquarters, lab or new\n"
    "  --rebuild WORK    go down and rebuild --district, where WORK stands already (or: nothing)\n"
    "  --district ID     chosen on the map\n"
    "  --career FILE     levels and injuries to start with, as in career.txt\n"
    "  --custom          sandbox test mode: no default bank job, robot or kaiju stages\n"
    "  --spawn ID[:N],.. enemies to place in custom mode (unit ids from units.txt or beast:id)\n"
    "For tests and screenshots, at a fixed 60 frames a second of game time:\n"
    "  --skip S          play the first S seconds without drawing them\n"
    "  --frames N        quit after N frames\n"
    "  --shot F:PATH     save frame F as a PNG (repeatable)\n"
    "  --press F:KEY     press a key on frame F (repeatable), such as 90:N\n"
    "  --raw N:PATH      write every Nth frame as raw rgb24 video\n"
    "  --undercut         cut the legs off the tallest building first\n"
    "  --lift            heroes, a mecha and a kaiju hold something up, to look at\n"
    "  --machines        every vehicle and mecha in a row, some with somebody in\n"
    "  --garage PAGE     the vehicle and robot builder: designs, build, arms or paint\n"
    "  --machine ID      start it on that design\n"
    "  --zoom Z --focus X,Z --yaw DEG --no-hud\n"
    "  --hero ID         the saved hero to show in the creator, or to fight with\n"
    "  --random N        a random hero instead, always the same for one N\n"
    "  --points P        how many points a random hero has\n"
    "  --pose N          0 stand, 1 ready, 2 run, 3 fly, 4 punch, 5 blast, 6 cast, 7 leap\n"
    "  --look KEY=VALUE  change one thing about the hero shown (repeatable)\n"
    "  --click F:X,Y     press the mouse there on frame F (repeatable)\n"
    "  --right-click F:X,Y  the same with the other button\n"
    "  --drag F:X,Y:X,Y  press on frame F at the first place, let go four frames later at the second\n"
    "  --saved-team      take the picked heroes, or the one shown, straight into battle\n";

// The player's own settings. Only the picture quality so far; saved heroes live beside it.
static std::filesystem::path settingsFile() { return userDataDir() / "settings.txt"; }
static void writeText(const std::filesystem::path& p, const std::string& text) {
  std::error_code e;
  std::filesystem::create_directories(p.parent_path(), e);
  std::ofstream(p, std::ios::binary | std::ios::trunc) << text;
}
// How far the story has got. Written as each chapter begins, so that a crash or a closed lid costs little.
static std::filesystem::path storyFile() { return userDataDir() / "story.txt"; }
static void saveStory(const Client::StoryRun& s) {
  if (s.chapter < 0) { std::error_code e; std::filesystem::remove(storyFile(), e); return; }
  writeText(storyFile(), "[save story]\nchapter = " + std::to_string(s.chapter + 1) + "\nseconds = " + std::to_string(int(s.time)) + "\nseed = " + std::to_string(s.seed) + "\nclean = " + std::to_string(s.clean) + "\n");
}
// Levels, injuries and friendships (game/team.h). Apart from the story, which starts over while these stay.
static std::filesystem::path careerFile() { return userDataDir() / "career.txt"; }
// The parts of the tutorial that are done.
static std::filesystem::path trainedFile() { return userDataDir() / "tutorial.txt"; }
static std::filesystem::path campaignFile() { return userDataDir() / "campaign.txt"; }
static int qualityNamed(const std::string& s) {   // -1 for anything else
  for (int i = 0; i < kQualities; i++) { std::string n = kQuality[i].name; n[0] = char(std::tolower(n[0])); if (s == n) return i; }
  return -1;
}
static std::string qualityName(int i) { std::string n = kQuality[i].name; n[0] = char(std::tolower(n[0])); return n; }

int main(int argc, char** argv) {
  uint32_t seed = 7;
  MapSpec map;
  int w = 1280, h = 720, frames = 0;
  bool lift = false, motors = false, harbour = false, demo = false, perf = false, hud = true, undercut = false, mute = false;
  float skip = 0, zoom = 0, fx = -1, fz = -1, yaw = 1e9f;
  int tour = -1;
  std::vector<std::string> team;
  std::vector<std::pair<int, std::string>> shots;
  bool bench = false;
  float benchScale = 1;
  std::string quality;
  bool battle = false, creating = false, lurking = false, garaged = false, savedTeam = false, custom = false;
  std::vector<SpawnEntry> spawns;
  int chapter = 0, nights = -1;
  std::string sheet, district, scale, preset, lesson, lead, standing;
  bool rebuild = false;
  std::string page = "heroes", heroId, beastId, machineId, career;
  std::filesystem::path heroDir = userDataDir() / "heroes", beastDir = userDataDir() / "creatures", machineDir = userDataDir() / "machines";
  int dice = -1, points = 100, pose = 0;
  struct Click { int frame; float x, y; MouseButton button = MouseButton::Left; };
  struct Drag { int frame; float x, y, toX, toY; };
  std::vector<Drag> drags;
  std::vector<Click> clicks;
  std::vector<std::pair<int, Key>> presses;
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
    else if (a == "--habitat") map.habitat = next();
    else if (a == "--held") map.home = false;
    else if (a == "--perf") perf = true;
    else if (a == "--benchmark") bench = true;
    else if (a == "--bench-scale") benchScale = std::max(.02f, float(std::atof(next())));
    else if (a == "--quality") { quality = next(); if (quality != "auto" && qualityNamed(quality) < 0) { std::fprintf(stderr, "no such quality: %s\n", quality.c_str()); return 2; } }
    else if (a == "--mute") mute = true;
    else if (a == "--lift") lift = true;
    else if (a == "--machines") motors = true;
    else if (a == "--battle") battle = true;
    else if (a == "--creator") { creating = true; page = next(); }
    else if (a == "--lair") { lurking = true; page = next(); }
    else if (a == "--beast") beastId = next();
    else if (a == "--garage") { garaged = true; page = next(); }
    else if (a == "--machine") machineId = next();
    else if (a == "--machine-dir") machineDir = next();
    else if (a == "--beasts") beastDir = next();
    else if (a == "--heroes") heroDir = next();
    else if (a == "--hero") heroId = next();
    else if (a == "--random") dice = std::atoi(next());
    else if (a == "--points") points = std::atoi(next());
    else if (a == "--pose") pose = std::atoi(next());
    else if (a == "--saved-team") savedTeam = true;
    else if (a == "--story") { chapter = std::max(1, std::atoi(next())); battle = true; }
    else if (a == "--lesson") { lesson = next(); if (lesson != "basics" && lesson != "powers" && lesson != "campaign") { std::fprintf(stderr, "no such lesson: %s\n", lesson.c_str()); return 2; } battle = true; }
    else if (a == "--campaign") nights = std::max(0, std::atoi(next()));
    else if (a == "--scale") scale = next();
    else if (a == "--preset") preset = next();
    else if (a == "--lead") lead = next();
    else if (a == "--sheet") sheet = next();
    else if (a == "--rebuild") { rebuild = true; standing = next(); }
    else if (a == "--district") district = next();
    else if (a == "--career") career = next();
    else if (a == "--custom") { custom = true; battle = true; }
    else if (a == "--spawn") {
      std::stringstream list(next());
      for (std::string one; std::getline(list, one, ',');) {
        if (one.empty()) continue;
        const size_t c = one.rfind(':');
        bool hasCount = c != std::string::npos && c + 1 < one.size() && std::isdigit(static_cast<unsigned char>(one[c + 1]));
        const int n = hasCount ? std::clamp(std::atoi(one.c_str() + c + 1), 1, 200) : 1;
        const std::string id = hasCount ? one.substr(0, c) : one;
        spawns.push_back({id, n});
      }
      custom = true;
      battle = true;
    }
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
    else if (a == "--right-click") { Click c{}; c.button = MouseButton::Right; if (std::sscanf(next(), "%d:%f,%f", &c.frame, &c.x, &c.y) == 3) clicks.push_back(c); }
    else if (a == "--press") { const std::string k = next(); const size_t c = k.find(':'); if (c != std::string::npos) presses.push_back({std::atoi(k.c_str()), keyFromName(k.substr(c + 1))}); }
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
    const bool useCustomSeed = client.customBattle || client.battleMode == BattleMode::Sandbox;
    const uint32_t runSeed = client.story.on ? client.story.seed
        : useCustomSeed ? client.customSeed
        : scripted ? seed
        : (seed = Client::nextStory(seed ^ uint32_t(std::random_device{}())));
    client.newBattle(runSeed, heroes);
    for (auto& [id, n] : foes) client.unleash(id, n);
    std::printf("Map ready in %.2f s\n", timeSeconds() - t0);
  };
  // Scripted runs always look the same. Players start where the last session left off; the first time,
  // at a level that suits the graphics chip, and from there it finds its own way.
  {
    int level = kQualities - 1;
    bool automatic = !scripted;
    const std::string chip = renderer->chip();
    if (!scripted) {
      auto has = [&](const char* s) { return chip.find(s) != std::string::npos; };
      if (has("Intel") && !has("Arc") && !has("Iris")) level = kQualities - 2;
      if (has("llvmpipe") || has("Basic Render") || has("softpipe")) level = 0;
      std::vector<std::string> ignored;
      for (auto& b : std::filesystem::exists(settingsFile()) ? loadData(settingsFile().string(), ignored) : std::vector<DataBlock>{}) {
        if (b.type == "settings" && b.id == "picture") {
          if (const int q = qualityNamed(b.str("quality")); q >= 0) level = q;
          automatic = b.flag("automatic", true);
          client.setSpeed(b.num("speed", 1));
          client.audio().setVolume(std::clamp(b.num("volume", 0.85f), 0.f, 1.f));
          client.setMuted(b.flag("muted", false));
          client.cityLife = std::clamp(b.integer("city_life", 2), 1, 3);
          client.showPerf = b.flag("perf", false);
        } else if (b.type == "settings" && b.id == "mouse") {
          auto& c = client.controls;
          c.edgeScroll = b.flag("edge_scroll", true);
          c.invertZoom = b.flag("invert_zoom", false);
          c.invertPan = b.flag("invert_pan", false);
          c.swapMouseButtons = b.flag("swap_buttons", false);
          c.scrollSpeed = std::clamp(b.num("scroll_speed", 1.f), 0.4f, 2.5f);
          c.panSpeed = std::clamp(b.num("pan_speed", 1.f), 0.4f, 2.5f);
          c.zoomSpeed = std::clamp(b.num("zoom_speed", 1.f), 0.5f, 2.5f);
        } else if (b.type == "settings" && b.id == "keys") {
          for (int i = 0; i < int(Action::Count); i++) {
            const std::string kn = b.str(actionId(Action(i)));
            if (const Key k = keyFromName(kn); k != Key::None) client.controls.key[i] = k;
          }
        } else if (b.type == "settings" && b.id == "difficulty") {
          auto& d = client.difficulty;
          d.heroDamage = std::clamp(b.num("hero_damage", 1.f), 0.25f, 3.f);
          d.heroToughness = std::clamp(b.num("hero_toughness", 1.f), 0.50f, 3.f);
          d.enemyDamage = std::clamp(b.num("enemy_damage", 1.f), 0.25f, 3.f);
          d.enemyToughness = std::clamp(b.num("enemy_toughness", 1.f), 0.50f, 3.f);
          d.knockback = std::clamp(b.num("knockback", 1.f), 0.25f, 2.5f);
          d.destruction = std::clamp(b.num("destruction", 1.f), 0.25f, 2.5f);
          d.bleedOutScale = std::clamp(b.num("bleed_out", 1.f), 0.35f, 3.f);
          d.xpScale = std::clamp(b.num("xp_scale", 1.f), 0.50f, 3.f);
        } else if (b.type == "settings" && b.id == "formation") {
          client.formationConfig.stayCloseMax = std::clamp(b.num("stay_close_max", 7.5f), 3.f, 20.f);
          client.formationConfig.spreadOutMin = std::clamp(b.num("spread_out_min", 8.5f), 3.f, 24.f);
        }
      }
    }
    if (!quality.empty()) { automatic = quality == "auto"; if (!automatic) level = qualityNamed(quality); }
    client.setQuality(level, automatic);
  }
  Benchmark speed(client);
  client.harbour = harbour;
  client.map = map;
  client.story = {chapter > 0, chapter - 1, 0, seed};
  std::vector<std::string> unread;   // a damaged save is no save
  if (std::filesystem::exists(storyFile())) for (auto& b : loadData(storyFile().string(), unread)) if (b.type == "save") {
    const int n = b.integer("chapter", 0) - 1;
    if (n >= 0 && n < int(client.unitDefs().story.size())) client.saved = {false, n, std::max(0.f, b.num("seconds")), uint32_t(std::max(1, b.integer("seed", 7))), uint32_t(b.integer("clean"))};
    if (client.saved.chapter >= 0) client.castStory(client.saved.seed);
  }
  if (!scripted && std::filesystem::exists(careerFile())) client.record = loadTeam(client.unitDefs().team, loadData(careerFile().string(), unread));
  if (!career.empty()) client.record = loadTeam(client.unitDefs().team, loadData(career, unread));
  if (scripted) client.trained = {"basics", "powers", "campaign"};
  else if (std::filesystem::exists(trainedFile())) for (auto& b : loadData(trainedFile().string(), unread)) if (b.type == "tutorial") for (auto& p : b.list("done")) client.trained.insert(p);
  client.customBattle = custom;
  if (custom) client.battleMode = BattleMode::Sandbox;
  client.customSeed = seed;
  for (auto& s : spawns) client.setCustomSpawn(s.unit, client.customSpawnCount(s.unit) + s.count);
  Creator creator(*renderer, client, heroDir, assets + "/heroes");
  const Rulebook rules{client.combatData(), client.looks().catalog()};
  if (const auto* e = creator.roster().find(heroId)) creator.edit(e->hero); else if (!heroId.empty()) { showError("There is no hero called " + heroId); return 1; }
  if (dice >= 0) creator.edit(randomHero(rules, uint32_t(dice), points, false));
  if (!dress.values.empty()) { Hero h = creator.hero(); mergeValues(h.look, dress); if (const std::string* b = dress.find("body")) h.body = *b; if (const std::string* f = dress.find("form")) h.form = *f; creator.edit(h); }
  creator.open(page);
  creator.pose(pose);
  Garage garage(*renderer, client, machineDir);
  if (!machineId.empty() && !garage.show(machineId)) { showError("There is no vehicle or robot called " + machineId); return 1; }
  garage.open(page);
  Lair lair(*renderer, client, beastDir);
  if (!beastId.empty() && !lair.show(beastId)) { showError("There is no creature called " + beastId); return 1; }
  lair.open(page);
  lair.pose(pose);
  std::vector<std::string> wrong;
  const std::vector<CampaignRules> scales = readCampaigns(assets + "/data", wrong);
  if (!wrong.empty()) { showError("Could not read the campaign: " + wrong[0]); return 1; }
  WarMap warMap(*renderer, client, scales);
  warMap.roster = &creator.roster();
  if (!scripted && std::filesystem::exists(campaignFile())) {
    // One that cannot be read is kept beside the new one, in case a later version can.
    const auto data = loadData(campaignFile().string(), unread);
    std::error_code e;
    if (!warMap.load(data)) std::filesystem::rename(campaignFile(), userDataDir() / "campaign unread.txt", e);
  }
  auto openMap = [&](const std::string& on) {
    if (!creator.enlistTeam(error)) creator.battleTeam = {"skylance", "big_monday", "quickstep", "madame_static"};
    warMap.team = creator.battleTeam;
    warMap.recruits = creator.enlistAll();
    warMap.open(on);
  };
  SaveManager saves(userDataDir() / "saves");
  // A save slot takes the campaign along. Loaded one day, it has to fit the careers beside it.
  saves.campaign.text = [&] { return warMap.campaign().started() ? warMap.text() : std::string(); };
  saves.campaign.title = [&] { return warMap.title(); };
  saves.campaign.restore = [&](const std::vector<DataBlock>& data) { const bool ok = warMap.load(data); warMap.changed |= ok; return ok; };
  Home home(*renderer, client, creator);
  Options options(*renderer, client, saves, creator.roster());
  Screen optionsReturn = Screen::Home;
  // Normal launch opens the Play / Home main menu; --creator/--hero/--dice open the Hero Studio; demos/scripted runs go straight to battle.
  const bool explicitCreator = creating || !heroId.empty() || dice >= 0 || !dress.values.empty() || (!garaged && !lurking && page != "heroes");
  Screen screen = explicitCreator ? Screen::HeroCreator
      : (!battle && !demo && !scripted && team.empty() && tour < 0) ? Screen::Home
      : Screen::Battle;
  if (lurking) screen = Screen::Lair;
  if (garaged) screen = Screen::Garage;
  if (bench) screen = Screen::SpeedTest;
  if (lesson == "campaign") {
    screen = Screen::Map;
    openMap("");
    warMap.teach();
  } else if (nights >= 0) {
    screen = Screen::Map;
    openMap("");
    if (!team.empty()) warMap.team = team;
    if (!scale.empty() && !warMap.setScale(scale)) { std::fprintf(stderr, "no such scale: %s\n", scale.c_str()); return 2; }
    if (!preset.empty() && !warMap.setPreset(preset)) { std::fprintf(stderr, "no such preset: %s\n", preset.c_str()); return 2; }
    Campaign& c = warMap.campaign();
    warMap.lead = lead;
    if (nights > 0 || !sheet.empty()) warMap.begin(seed, 4, 1);
    for (int i = 1; i < nights; i++) { planNight(c); c.endNight(); while (c.s.phase == Phase::Battle) c.settle(); }
    if (!sheet.empty() && sheet != "news" && !c.s.happening.empty()) c.answer(0);
    if (sheet == "lab") warMap.stageLab();
    warMap.open(sheet);
    if (!district.empty()) warMap.select(district);
    if (rebuild) warMap.stageRebuild(standing);
  }
  if (savedTeam) { if (!creator.enlistTeam(error)) { showError(error); return 1; } screen = Screen::Battle; }
  for (auto& id : team) if (!client.unitDefs().find(id)) { showError("There is no character called " + id); return 1; }
  for (auto& id : play) if (!client.unitDefs().find(id)) { showError("There is no creature called " + id.substr(6)); return 1; }
  for (auto& f : foes) if (!client.unitDefs().find(f.first)) { showError("There is no creature called " + f.first.substr(6)); return 1; }
  for (auto& s : spawns) if (!client.unitDefs().find(s.unit)) { showError("There is no enemy called " + s.unit); return 1; }
  if (!play.empty()) team = play;
  if (tour >= 0) client.tour(seed, team.empty() ? movers() : team, tour);
  else if (screen == Screen::Battle && !lesson.empty()) client.train(lesson);
  else if (screen == Screen::Battle) startBattle(savedTeam ? creator.battleTeam : team);
  if (perf) client.showPerf = true;
  client.showHud = hud;
  client.setDemo(demo);
  if (mute) client.setMuted(true);
  if (!scripted) client.startAudio();
  if (scripted || demo) client.showHelp = false;
  if (screen == Screen::Battle) { if (undercut) client.undercutTallest(); if (lift) client.stageLifting(); if (motors) client.stageMachines(); client.skip(skip); }
  if (zoom > 0) client.setZoom(zoom);
  if (fx >= 0) client.focusOn({fx, screen == Screen::Battle ? client.focusHeight(fx, fz) : kCityLevel, fz});
  if (yaw < 1e8f) { client.setYaw(yaw); creator.turn(yaw); lair.turn(yaw); garage.turn(yaw); }
  win->setVsync(!scripted && !bench);
  if (bench) speed.start(benchScale);
  auto menu = [&] { screen = Screen::Home; home.open(); };

  InputState in;
  double began = timeSeconds(), last = began, simMax = 0, total = 0;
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
      if (c.frame == f) pushMouse(in, InputEvent::MouseDown, c.button, c.x, c.y);
      if (c.frame + 1 == f) pushMouse(in, InputEvent::MouseUp, c.button, c.x, c.y);
    }
    for (auto& [frame, key] : presses) if (frame == f) { InputEvent e{}; e.type = InputEvent::KeyDown; e.key = key; in.events.push_back(e); }
    for (auto& c : drags) if (f >= c.frame && f <= c.frame + 4) {
      const float t = float(f - c.frame) / 4;
      pushMouse(in, f == c.frame ? InputEvent::MouseDown : f == c.frame + 4 ? InputEvent::MouseUp : InputEvent::MouseMove, MouseButton::Left, lerp(c.x, c.toX, t), lerp(c.y, c.toY, t));
    }
    client.audio().setAmbientEnabled(screen == Screen::Battle);
    switch (screen) {
      case Screen::Home:
        home.campaignNight = warMap.going() ? warMap.campaign().s.night : 0;
        home.input(in);
        home.frame(dt, fw, fh);
        if (std::exchange(home.wantOptions, false)) { optionsReturn = Screen::Home; options.open(false); screen = Screen::Options; break; }
        if (std::exchange(home.wantSaves, false)) { optionsReturn = Screen::Home; options.open(true); screen = Screen::Options; break; }
        if (std::exchange(home.wantHeroes, false)) { screen = Screen::HeroCreator; creator.open("heroes"); break; }
        if (std::exchange(home.wantTeam, false)) { screen = Screen::HeroCreator; creator.open("team"); break; }
        if (std::exchange(home.wantGarage, false)) { screen = Screen::Garage; garage.open("designs"); break; }
        if (std::exchange(home.wantLair, false)) { screen = Screen::Lair; lair.open("creatures"); break; }
        if (std::exchange(home.wantCampaign, false)) { client.skirmish.reset(); screen = Screen::Map; openMap(""); break; }
        if (std::exchange(home.wantNewCampaign, false)) { client.skirmish.reset(); screen = Screen::Map; openMap("new"); break; }
        if (const std::string part = std::exchange(home.wantLesson, ""); part == "campaign") { client.skirmish.reset(); screen = Screen::Map; openMap(""); warMap.teach(); break; }
        else if (!part.empty()) { client.skirmish.reset(); screen = Screen::Battle; client.train(part); last = timeSeconds(); break; }
        if (std::exchange(home.wantBattle, false)) { screen = Screen::Battle; startBattle(creator.battleTeam); last = timeSeconds(); break; }
        if (std::exchange(home.wantReturn, false)) { screen = Screen::Battle; break; }
        if (std::exchange(home.wantQuit, false)) { in.quit = true; break; }
        break;
      case Screen::Battle:
        client.input(in, dt, fw, fh, std::max(1.f, std::round(float(fh) / 540)));
        client.frame(dt, fw, fh);
        if (!scripted && client.checkpoint()) {
          saveStory(client.saved);
          std::string ignoredErr;
          saves.save("autosave", "Autosave", client, creator.roster().team, ignoredErr, true);
        }
        if (client.skirmish && client.game().outcome != Outcome::Playing) warMap.conclude();   // at once, so that nothing is lost if the lid closes
        if (client.wantMap && client.hasBattle() && client.game().rebuilding()) warMap.conclude();   // going home early keeps what was done
        if (std::exchange(client.wantMap, false)) { client.skirmish.reset(); client.map = map; screen = Screen::Map; openMap(""); warMap.showNews(); }
        if (std::exchange(client.wantMapLesson, false)) { client.skirmish.reset(); screen = Screen::Map; openMap(""); warMap.teach(); }
        if (std::exchange(client.wantHeroes, false)) menu();
        if (std::exchange(client.wantOptions, false)) { optionsReturn = Screen::Battle; options.open(false); screen = Screen::Options; }
        if (std::exchange(client.wantSaves, false)) { optionsReturn = Screen::Battle; options.open(true); screen = Screen::Options; }
        break;
      case Screen::HeroCreator:
        creator.input(in);
        creator.frame(dt, fw, fh);
        if (std::exchange(creator.wantHome, false)) { screen = Screen::Home; home.open(true); break; }
        if (std::exchange(creator.wantOptions, false)) { optionsReturn = Screen::HeroCreator; options.open(false); screen = Screen::Options; break; }
        if (std::exchange(creator.wantSaves, false)) { optionsReturn = Screen::HeroCreator; options.open(true); screen = Screen::Options; break; }
        if (std::exchange(creator.wantSpeedTest, false)) { client.story.on = false; screen = Screen::SpeedTest; win->setVsync(false); speed.start(benchScale); last = timeSeconds(); break; }
        creator.campaignNight = warMap.going() ? warMap.campaign().s.night : 0;
        if (std::exchange(creator.wantCampaign, false)) { client.skirmish.reset(); screen = Screen::Map; openMap(""); break; }
        if (const std::string part = std::exchange(creator.wantLesson, ""); part == "campaign") { client.skirmish.reset(); screen = Screen::Map; openMap(""); warMap.teach(); break; }
        else if (!part.empty()) { client.skirmish.reset(); screen = Screen::Battle; client.train(part); last = timeSeconds(); break; }
        if (std::exchange(creator.wantLair, false)) { screen = Screen::Lair; lair.open("creatures"); }
        if (std::exchange(creator.wantBattle, false)) { screen = Screen::Battle; startBattle(creator.battleTeam); last = timeSeconds(); }
        else if (std::exchange(creator.wantReturn, false)) screen = Screen::Battle;
        break;
      case Screen::SpeedTest: {
        bool stop = false, again = false;
        for (auto& e : in.events) if (e.type == InputEvent::KeyDown) { stop |= e.key == Key::Escape; again |= e.key == Key::Enter && speed.finished(); if (e.key == Key::F11) client.wantFullscreen = true; }
        if (stop) { speed.close(); win->setVsync(!scripted); menu(); break; }
        if (again) { win->setVsync(false); speed.start(benchScale); last = timeSeconds(); }
        InputState still;
        still.focused = false;
        client.input(still, dt, fw, fh, std::max(1.f, std::round(float(fh) / 540)));
        client.frame(dt, fw, fh);
        speed.draw(*renderer, fw, fh);
        renderer->flushUi();
        break;
      }
      case Screen::Lair:
        lair.input(in);
        lair.frame(dt, fw, fh);
        if (std::exchange(lair.wantHome, false)) { screen = Screen::Home; home.open(true); break; }
        if (std::exchange(lair.wantOptions, false)) { optionsReturn = Screen::Lair; options.open(false); screen = Screen::Options; break; }
        if (std::exchange(lair.wantSaves, false)) { optionsReturn = Screen::Lair; options.open(true); screen = Screen::Options; break; }
        if (std::exchange(lair.wantHeroes, false)) { screen = Screen::HeroCreator; creator.open("heroes"); }
        if (std::exchange(lair.wantBattle, false)) {
          if (!creator.enlistTeam(error)) creator.battleTeam.clear();   // the usual four then
          std::vector<std::string> side = creator.battleTeam;
          if (lair.playAs) { side.insert(side.begin(), lair.unit); if (side.size() > 4) side.resize(4); if (side.size() == 1) for (const char* friendly : {"big_monday", "quickstep", "madame_static"}) side.push_back(friendly); }
          screen = Screen::Battle;
          client.story.on = false;
          startBattle(side);
          if (!lair.playAs) client.unleash(lair.unit, lair.howMany);
          last = timeSeconds();
        }
        break;
      case Screen::Garage:
        garage.input(in);
        garage.frame(dt, fw, fh);
        if (std::exchange(garage.wantHome, false)) { screen = Screen::Home; home.open(true); break; }
        if (std::exchange(garage.wantOptions, false)) { optionsReturn = Screen::Garage; options.open(false); screen = Screen::Options; break; }
        if (std::exchange(garage.wantSaves, false)) { optionsReturn = Screen::Garage; options.open(true); screen = Screen::Options; break; }
        if (std::exchange(garage.wantBattle, false)) {
          if (!creator.enlistTeam(error)) creator.battleTeam.clear();
          screen = Screen::Battle;
          client.story.on = false;
          startBattle(creator.battleTeam);
          client.deploy(garage.unit, garage.playAs ? 1 : garage.howMany, garage.playAs, garage.playAs);
          last = timeSeconds();
        }
        break;
      case Screen::Map:
        warMap.input(in);
        warMap.frame(dt, fw, fh);
        if (std::exchange(warMap.wantOptions, false)) { optionsReturn = Screen::Map; options.open(); screen = Screen::Options; break; }
        if (std::exchange(warMap.wantHeroes, false)) menu();
        else if (std::exchange(warMap.wantBattle, false)) {
          map = client.map;   // the one picked for other battles
          client.story.on = false; client.customBattle = false; client.harbour = false;
          client.map = warMap.briefing.map;
          client.skirmish = std::make_unique<Skirmish>(warMap.briefing.fight);
          screen = Screen::Battle;
          client.newBattle(warMap.briefing.seed, warMap.briefing.fight.heroes);
          if (scripted) { client.skip(skip); if (zoom > 0) client.setZoom(zoom); if (fx >= 0) client.focusOn({fx, client.focusHeight(fx, fz), fz}); }
          last = timeSeconds();
        }
        break;
      case Screen::Options:
        options.input(in);
        options.frame(dt, fw, fh);
        const bool slotLoaded = std::exchange(options.wantSyncLegacy, false);
        if (slotLoaded && !scripted) {
          saveStory(client.saved);
          writeText(careerFile(), saveTeam(client.record));
        }
        if (slotLoaded) {
          // A campaign battle that was going on belongs to the time before. The map has the one that waits now, if any.
          if (client.skirmish) { client.skirmish.reset(); client.map = map; optionsReturn = Screen::Map; }
          if (optionsReturn == Screen::Map) openMap("");
        }
        if (std::exchange(options.wantStartStory, false)) {
          options.wantClose = false;
          if (!creator.enlistTeam(error)) creator.battleTeam.clear();
          client.story = client.saved;
          client.story.on = true;
          screen = Screen::Battle;
          startBattle(creator.battleTeam);
          client.game().formation = options.loaded.formation;
          client.game().autoRescue = options.loaded.autoRescue;
          last = timeSeconds();
          break;
        }
        if (std::exchange(options.wantSpeedTest, false)) {
          options.wantClose = false;
          client.story.on = false;
          if (client.skirmish) { client.skirmish.reset(); client.map = map; }   // or the test would play that battle; the campaign still has it waiting
          screen = Screen::SpeedTest;
          win->setVsync(false);
          speed.start(benchScale);
          last = timeSeconds();
          break;
        }
        if (std::exchange(options.wantClose, false)) {
          screen = optionsReturn; last = timeSeconds();
          if (screen == Screen::Battle && !client.hasBattle()) menu();   // a save was loaded, which ends the battle
        }
        break;
    }
    if (std::exchange(warMap.changed, false) && !scripted) writeText(campaignFile(), warMap.text());
    if (std::exchange(client.trainedChanged, false) && !scripted) {
      std::string done;
      for (auto& p : client.trained) done += (done.empty() ? "" : ", ") + p;
      writeText(trainedFile(), "[tutorial save]\ndone = " + done + "\n");
    }
    if (std::exchange(client.recordChanged, false) && !scripted) writeText(careerFile(), saveTeam(client.record));
    if (std::exchange(home.wantFullscreen, false) || std::exchange(client.wantFullscreen, false) || std::exchange(creator.wantFullscreen, false) || std::exchange(lair.wantFullscreen, false) || std::exchange(warMap.wantFullscreen, false) || std::exchange(options.wantFullscreen, false)) win->toggleFullscreen();
    for (auto& s : shots) if (s.first == f) { std::vector<uint8_t> px; renderer->readPixels(fw, fh, px); if (!writePng(s.second, fw, fh, px.data())) std::fprintf(stderr, "could not write %s\n", s.second.c_str()); }
    if (raw && f % rawEvery == 0) { std::vector<uint8_t> px; renderer->readPixels(fw, fh, px); std::fwrite(px.data(), 1, px.size(), raw); }
    const float cpuMs = float(timeSeconds() - now) * 1000, frameMs = f ? float(now - began) * 1000 : 0;
    began = now;
    win->swap();
    if (!scripted && in.focused && (screen == Screen::Battle || speed.running())) client.tune(frameMs, cpuMs);
    if (speed.running()) {
      speed.frame(frameMs, cpuMs, renderer->stats().gpuMs);
      if (speed.finished()) {
        win->setVsync(!scripted);
        std::fputs((speed.report() + "Version " NEO_VERSION "\n").c_str(), stdout);
        std::fflush(stdout);
        writeText(userDataDir() / "speed test.txt", speed.report() + "Version " NEO_VERSION "\n");
      }
    }
    const double spent = timeSeconds() - now;
    total += spent;
    simMax = std::max(simMax, spent);
    // Without working vsync (some drivers ignore it) do not spin flat out.
    if (!scripted && spent < 1 / 250.) sleepSeconds(1 / 250. - spent);
    if (!scripted && !in.focused && !speed.running()) sleepSeconds(.02);
  }
  if (scripted) {
    const RenderStats& s = renderer->stats();
    std::printf("%d frames, %.1f ms average, %.1f ms worst; sim %.2f ms, draw %.2f ms; last frame %d draws, %dk triangles; checksum %016llx\n", frames, total / frames * 1000, simMax * 1000, double(client.tickMs), double(client.drawMs), s.draws,
                s.triangles / 1000, static_cast<unsigned long long>(client.hasBattle() ? client.game().checksum() : 0));
  }
  if (!scripted) {
    std::ostringstream out;
    out << "[settings picture]\n"
        << "quality = " << qualityName(client.quality()) << "\n"
        << "automatic = " << (client.autoQuality() ? "true" : "false") << "\n"
        << "speed = " << client.speed() << "\n"
        << "volume = " << client.audio().volume() << "\n"
        << "muted = " << (client.audio().muted() ? "true" : "false") << "\n"
        << "city_life = " << client.cityLife << "\n"
        << "perf = " << (client.showPerf ? "true" : "false") << "\n\n"
        << "[settings mouse]\n"
        << "edge_scroll = " << (client.controls.edgeScroll ? "true" : "false") << "\n"
        << "invert_zoom = " << (client.controls.invertZoom ? "true" : "false") << "\n"
        << "invert_pan = " << (client.controls.invertPan ? "true" : "false") << "\n"
        << "swap_buttons = " << (client.controls.swapMouseButtons ? "true" : "false") << "\n"
        << "scroll_speed = " << client.controls.scrollSpeed << "\n"
        << "pan_speed = " << client.controls.panSpeed << "\n"
        << "zoom_speed = " << client.controls.zoomSpeed << "\n\n"
        << "[settings keys]\n";
    for (int i = 0; i < int(Action::Count); i++) out << actionId(Action(i)) << " = " << keyName(client.controls.key[i]) << "\n";
    out << "\n[settings difficulty]\n"
        << "hero_damage = " << client.difficulty.heroDamage << "\n"
        << "hero_toughness = " << client.difficulty.heroToughness << "\n"
        << "enemy_damage = " << client.difficulty.enemyDamage << "\n"
        << "enemy_toughness = " << client.difficulty.enemyToughness << "\n"
        << "knockback = " << client.difficulty.knockback << "\n"
        << "destruction = " << client.difficulty.destruction << "\n"
        << "bleed_out = " << client.difficulty.bleedOutScale << "\n"
        << "xp_scale = " << client.difficulty.xpScale << "\n\n"
        << "[settings formation]\n"
        << "stay_close_max = " << client.formationConfig.stayCloseMax << "\n"
        << "spread_out_min = " << client.formationConfig.spreadOutMin << "\n";
    writeText(settingsFile(), out.str());
  }
  if (raw) std::fclose(raw);
  renderer.reset();
  return 0;
}
