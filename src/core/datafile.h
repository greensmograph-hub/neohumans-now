// The one text format for game content (units, powers, missions):
//   [type id]
//   key = value        # comment
// Lists are written "a, b, c". Keep content here rather than in C++ so it can change without a rebuild.
#pragma once
#include <string>
#include <utility>
#include <vector>
#include "core/math.h"

namespace neo {

struct DataBlock {
  std::string type, id, where;  // where = "file:line", for error messages
  std::vector<std::pair<std::string, std::string>> values;

  const std::string* find(const std::string& key) const;
  std::string str(const std::string& key, const std::string& fallback = "") const;
  float num(const std::string& key, float fallback = 0) const;
  int integer(const std::string& key, int fallback = 0) const { return int(num(key, float(fallback))); }
  bool flag(const std::string& key, bool fallback = false) const;
  Color color(const std::string& key, Color fallback) const;   // #rrggbb
  Vec3 vec3(const std::string& key, Vec3 fallback = {}) const;
  std::vector<std::string> list(const std::string& key) const;
};

// Parses text. On a malformed line, appends a message to errors and carries on.
std::vector<DataBlock> parseData(const std::string& text, const std::string& name, std::vector<std::string>& errors);
std::vector<DataBlock> loadData(const std::string& path, std::vector<std::string>& errors);

bool readFile(const std::string& path, std::string& out);
std::string trim(const std::string& s);

}  // namespace neo
