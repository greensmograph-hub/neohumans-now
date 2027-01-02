#include "creator/saves.h"
#include <algorithm>
#include <cctype>
#include <ctime>
#include <fstream>
#include <sstream>

namespace neo {
namespace {

std::string nowStamp(int64_t& epochOut) {
  const std::time_t t = std::time(nullptr);
  epochOut = int64_t(t);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char buf[80];
  std::snprintf(buf, sizeof buf, "%04d-%02d-%02d %02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
  return buf;
}

std::string sanitizeName(const std::string& raw) {
  std::string s;
  for (char c : raw) {
    if (c == '\r' || c == '\n' || c == '#') continue;   // # starts a comment in these files
    s.push_back(c);
  }
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
  return s.empty() ? "Unnamed Save" : s;
}

std::string slugify(const std::string& raw) {
  std::string s;
  for (char c : raw) {
    if (std::isalnum(static_cast<unsigned char>(c))) s.push_back(char(std::tolower(static_cast<unsigned char>(c))));
    else if ((c == ' ' || c == '-' || c == '_') && !s.empty() && s.back() != '_') s.push_back('_');
    if (s.size() >= 28) break;
  }
  while (!s.empty() && s.back() == '_') s.pop_back();
  return s.empty() ? "save" : s;
}

// Everything after this block is the campaign, in the form of its own save file.
constexpr const char* kCampaignStarts = "[slot campaign]";
std::vector<DataBlock> takeCampaign(std::vector<DataBlock>& blocks) {
  const auto at = std::find_if(blocks.begin(), blocks.end(), [](auto& b) { return b.type == "slot" && b.id == "campaign"; });
  std::vector<DataBlock> out;
  if (at == blocks.end()) return out;
  out.assign(std::make_move_iterator(at + 1), std::make_move_iterator(blocks.end()));
  blocks.erase(at, blocks.end());
  return out;
}

bool writeWholeFile(const std::filesystem::path& p, const std::string& text) {
  std::error_code ec;
  std::filesystem::create_directories(p.parent_path(), ec);
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  if (!out) return false;
  out.write(text.data(), std::streamsize(text.size()));
  return bool(out);
}

bool readWholeFile(const std::filesystem::path& p, std::string& text) {
  std::ifstream in(p, std::ios::binary);
  if (!in) return false;
  std::ostringstream ss;
  ss << in.rdbuf();
  text = ss.str();
  return true;
}

}  // namespace

SaveManager::SaveManager(const std::filesystem::path& folder) : folder_(folder) {
  std::error_code ec;
  std::filesystem::create_directories(folder_, ec);
}

bool SaveManager::parseMeta(const DataBlock& b, SaveSlot& out) {
  if (b.type != "save" || b.id != "meta") return false;
  out.name = b.str("name", out.id);
  out.savedAt = b.str("saved_at", "");
  out.sortKey = int64_t(std::strtoll(b.str("epoch", "0").c_str(), nullptr, 10));
  out.chapter = b.integer("chapter", 0) - 1;
  out.chapterTitle = b.str("chapter_title", "");
  out.seconds = std::max(0.f, b.num("seconds", 0.f));
  out.seed = uint32_t(std::max(1, b.integer("seed", 7)));
  out.clean = uint32_t(b.integer("clean"));
  out.reputation = b.num("reputation", 0.f);
  out.savedCivilians = b.integer("saved_civilians", 0);
  out.heroesCount = b.integer("heroes_count", 0);
  out.team = b.list("team");
  out.formation = Formation(std::clamp(b.integer("formation", 0), 0, 3));
  out.autoRescue = b.flag("auto_rescue", false);
  out.autosave = b.flag("autosave", false);
  out.campaign = b.str("campaign", "");
  return true;
}

std::vector<SaveSlot> SaveManager::list() const {
  std::vector<SaveSlot> out;
  std::error_code ec;
  if (!std::filesystem::exists(folder_, ec)) return out;
  for (auto& entry : std::filesystem::directory_iterator(folder_, ec)) {
    if (!entry.is_regular_file() || entry.path().extension() != ".sav") continue;
    std::vector<std::string> ignored;
    auto blocks = loadData(entry.path().string(), ignored);
    SaveSlot slot;
    slot.id = entry.path().stem().string();
    bool ok = false;
    for (auto& b : blocks) if (parseMeta(b, slot)) { ok = true; break; }
    if (ok) out.push_back(std::move(slot));
  }
  std::sort(out.begin(), out.end(), [](const SaveSlot& a, const SaveSlot& b) {
    if (a.sortKey != b.sortKey) return a.sortKey > b.sortKey;
    return a.name < b.name;
  });
  return out;
}

std::string SaveManager::defaultName(Client& client) const {
  const bool inStory = client.hasBattle() && client.game().inStory();
  const int ch = inStory ? client.story.chapter : client.saved.chapter;
  const auto& story = client.unitDefs().story;
  if (ch >= 0 && ch < int(story.size())) {
    return "Ch " + std::to_string(ch + 1) + " - " + story[size_t(ch)].title;
  }
  const auto existing = list();
  return "Save " + std::to_string(existing.size() + 1);
}

std::string SaveManager::makeUniqueId(const std::string& base) const {
  std::string stem = slugify(base);
  if (stem == "autosave") stem = "save";
  std::error_code ec;
  if (!std::filesystem::exists(pathFor(stem), ec)) return stem;
  for (int i = 2; i < 9999; i++) {
    const std::string cand = stem + "_" + std::to_string(i);
    if (!std::filesystem::exists(pathFor(cand), ec)) return cand;
  }
  return stem + "_x";
}

bool SaveManager::save(const std::string& id, const std::string& name, Client& client, const std::vector<std::string>& team, std::string& error, bool autosave) {
  int64_t epoch = 0;
  const std::string stamp = nowStamp(epoch);
  const std::string clean = sanitizeName(name);

  // Pull live story progress if currently playing a story chapter, otherwise use client.saved.
  int ch = client.saved.chapter;
  float secs = client.saved.time;
  uint32_t seed = client.saved.seed, cleared = client.saved.clean;
  if (client.hasBattle() && client.game().inStory()) {
    ch = client.story.chapter;
    secs = client.game().storyTime;
    seed = client.story.seed;
    cleared = client.game().storyClean;
  }
  std::string chTitle;
  const auto& story = client.unitDefs().story;
  if (ch >= 0 && ch < int(story.size())) chTitle = story[size_t(ch)].title;

  const Formation form = client.hasBattle() ? client.game().formation : Formation::Free;
  const bool rescue = client.hasBattle() ? client.game().autoRescue : false;

  const std::string map = campaign.text ? campaign.text() : "";

  std::ostringstream out;
  out << "[save meta]\n"
      << "name = " << clean << "\n"
      << "saved_at = " << stamp << "\n"
      << "epoch = " << epoch << "\n"
      << "chapter = " << (ch + 1) << "\n"
      << "chapter_title = " << chTitle << "\n"
      << "seconds = " << int(secs) << "\n"
      << "seed = " << seed << "\n"
      << "clean = " << cleared << "\n"
      << "reputation = " << client.record.reputation << "\n"
      << "saved_civilians = " << client.record.saved << "\n"
      << "heroes_count = " << client.record.careers.size() << "\n"
      << "formation = " << int(form) << "\n"
      << "auto_rescue = " << (rescue ? "true" : "false") << "\n"
      << "autosave = " << (autosave ? "true" : "false") << "\n";
  if (!team.empty()) {
    out << "team = ";
    for (size_t i = 0; i < team.size(); i++) {
      if (i) out << ", ";
      out << team[i];
    }
    out << "\n";
  }
  if (!map.empty()) out << "campaign = " << (campaign.title ? campaign.title() : "Campaign") << "\n";
  out << "\n" << saveTeam(client.record);
  if (!map.empty()) out << "\n" << kCampaignStarts << "\n" << map;

  if (!writeWholeFile(pathFor(id), out.str())) {
    error = "Could not write save file.";
    return false;
  }
  return true;
}

bool SaveManager::saveNew(const std::string& name, Client& client, const std::vector<std::string>& team, std::string& outId, std::string& error) {
  const std::string clean = sanitizeName(name);
  outId = makeUniqueId(clean);
  return save(outId, clean, client, team, error, false);
}

bool SaveManager::load(const std::string& id, Client& client, std::vector<std::string>& teamOut, SaveSlot& metaOut, std::string& error) const {
  const auto p = pathFor(id);
  std::error_code ec;
  if (!std::filesystem::exists(p, ec)) {
    error = "Save file not found.";
    return false;
  }
  std::vector<std::string> ignored;
  auto blocks = loadData(p.string(), ignored);
  metaOut = {};
  metaOut.id = id;
  bool hasMeta = false;
  for (auto& b : blocks) if (parseMeta(b, metaOut)) { hasMeta = true; break; }
  if (!hasMeta) {
    error = "Save file is damaged or unreadable.";
    return false;
  }
  // The campaign. Where the slot has none, the one being played is left alone.
  const auto map = takeCampaign(blocks);
  if (!map.empty()) metaOut.campaignBack = campaign.restore && campaign.restore(map) ? SaveSlot::Campaign::Restored : SaveSlot::Campaign::Unreadable;
  // Restore story checkpoint.
  if (metaOut.chapter >= 0 && metaOut.chapter < int(client.unitDefs().story.size())) {
    client.saved = {false, metaOut.chapter, metaOut.seconds, metaOut.seed, metaOut.clean};
    client.castStory(metaOut.seed);
  } else {
    client.saved = {};
  }
  // Restore full team career record (XP, levels, perks, injuries, bonds, reputation, crew).
  client.record = loadTeam(client.unitDefs().team, blocks);
  client.recordChanged = true;
  teamOut = metaOut.team;
  // A battle still going on would write its own progress over what was just loaded.
  client.leaveBattle();
  return true;
}

bool SaveManager::duplicate(const std::string& id, std::string& outId, std::string& error) {
  std::string raw;
  if (!readWholeFile(pathFor(id), raw)) { error = "Could not read save file."; return false; }
  std::vector<std::string> ignored;
  auto blocks = loadData(pathFor(id).string(), ignored);
  SaveSlot meta;
  meta.id = id;
  for (auto& b : blocks) if (parseMeta(b, meta)) break;
  const std::string copyName = sanitizeName(meta.name + " (copy)");
  outId = makeUniqueId(copyName);

  int64_t epoch = 0;
  const std::string stamp = nowStamp(epoch);
  // Replace name, saved_at, epoch, autosave lines inside [save meta].
  std::istringstream in(raw);
  std::ostringstream out;
  std::string line;
  bool inMeta = false;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty() && line[0] == '[') inMeta = (line == "[save meta]");
    if (inMeta) {
      if (line.rfind("name =", 0) == 0) { out << "name = " << copyName << "\n"; continue; }
      if (line.rfind("saved_at =", 0) == 0) { out << "saved_at = " << stamp << "\n"; continue; }
      if (line.rfind("epoch =", 0) == 0) { out << "epoch = " << epoch << "\n"; continue; }
      if (line.rfind("autosave =", 0) == 0) { out << "autosave = false\n"; continue; }
    }
    out << line << "\n";
  }
  if (!writeWholeFile(pathFor(outId), out.str())) { error = "Could not copy save file."; return false; }
  return true;
}

bool SaveManager::rename(const std::string& id, const std::string& newName, std::string& error) {
  std::string raw;
  if (!readWholeFile(pathFor(id), raw)) { error = "Could not read save file."; return false; }
  const std::string clean = sanitizeName(newName);
  std::istringstream in(raw);
  std::ostringstream out;
  std::string line;
  bool inMeta = false;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty() && line[0] == '[') inMeta = (line == "[save meta]");
    if (inMeta && line.rfind("name =", 0) == 0) { out << "name = " << clean << "\n"; continue; }
    out << line << "\n";
  }
  if (!writeWholeFile(pathFor(id), out.str())) { error = "Could not rename save file."; return false; }
  return true;
}

bool SaveManager::remove(const std::string& id, std::string& error) {
  std::error_code ec;
  if (!std::filesystem::remove(pathFor(id), ec) || ec) {
    error = "Could not delete save file.";
    return false;
  }
  return true;
}

}  // namespace neo
