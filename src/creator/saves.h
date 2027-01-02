// Multi-slot save game manager: stores named campaign & team saves as self-contained .sav files
// inside userDataDir()/saves/ using the engine's DataBlock text format.
#pragma once
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include "client/client.h"

namespace neo {

// The campaign map is a module above this one, so the app says how to get at it. Any of these may be empty.
struct CampaignLink {
  std::function<std::string()> text;    // as its own save file has it; nothing when none was begun
  std::function<std::string()> title;   // for the list, such as "The Long Coast, night 12"
  std::function<bool(const std::vector<DataBlock>&)> restore;   // false when this version cannot read it
};

struct SaveSlot {
  std::string id;
  std::string name;
  std::string savedAt;
  int64_t sortKey = 0;
  int chapter = -1;            // 0-based story chapter, or -1 for free play
  std::string chapterTitle;
  float seconds = 0;
  uint32_t seed = 7, clean = 0;
  float reputation = 0;
  int savedCivilians = 0;
  int heroesCount = 0;
  std::vector<std::string> team;
  Formation formation = Formation::Free;
  bool autoRescue = false;
  bool autosave = false;
  std::string campaign;        // its title; empty when there is none in here
  enum class Campaign : uint8_t { None, Restored, Unreadable } campaignBack = Campaign::None;   // filled in by load()
};

class SaveManager {
 public:
  explicit SaveManager(const std::filesystem::path& folder);
  CampaignLink campaign;

  const std::filesystem::path& folder() const { return folder_; }
  std::vector<SaveSlot> list() const;
  std::string defaultName(Client& client) const;

  bool save(const std::string& id, const std::string& name, Client& client, const std::vector<std::string>& team, std::string& error, bool autosave = false);
  bool saveNew(const std::string& name, Client& client, const std::vector<std::string>& team, std::string& outId, std::string& error);
  bool load(const std::string& id, Client& client, std::vector<std::string>& teamOut, SaveSlot& metaOut, std::string& error) const;
  bool duplicate(const std::string& id, std::string& outId, std::string& error);
  bool rename(const std::string& id, const std::string& newName, std::string& error);
  bool remove(const std::string& id, std::string& error);

 private:
  std::filesystem::path pathFor(const std::string& id) const { return folder_ / (id + ".sav"); }
  std::string makeUniqueId(const std::string& base) const;
  static bool parseMeta(const DataBlock& b, SaveSlot& out);

  std::filesystem::path folder_;
};

}  // namespace neo
