// The choices that make up a character's looks, read from assets/data/creator.txt. Looks uses it to
// turn a unit's look keys into something drawable, and the hero creator uses it to fill its menus.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/datafile.h"
#include "gfx/costume.h"

namespace neo {

struct Emblem { std::string name; Bitmap16 picture; };

struct Catalog {
  std::map<std::string, std::vector<std::string>> styles;    // in the order the body shader knows
  std::map<std::string, std::vector<Color>> palettes;
  std::vector<Emblem> emblems;                               // the letters A to Z follow the drawn ones
  std::vector<DataBlock> bodies, outfits, worn;
  std::vector<DataBlock> forms, travels, levels, themes;     // for the hero creator
  std::map<std::string, std::string> hints;

  bool load(const std::string& path, std::string& error);
  // A style by name or number. Unknown names give the fallback.
  int style(const std::string& list, const DataBlock& look, const std::string& key, int fallback = 0) const;
  const std::vector<std::string>& names(const std::string& list) const;
  const DataBlock* body(const std::string& id) const;
  const DataBlock* wornGear(const std::string& gearId) const;
};

// An emblem is kept as 64 hex digits, so a hand-drawn one travels inside the hero's file.
std::string emblemText(const Bitmap16& b);
bool emblemFromText(const std::string& s, Bitmap16& out);
std::string colorText(Color c);
void setValue(DataBlock& b, const std::string& key, const std::string& value);   // adds or replaces
void mergeValues(DataBlock& onto, const DataBlock& from);

}  // namespace neo
