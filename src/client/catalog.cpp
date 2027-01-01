#include "client/catalog.h"
#include <cstdio>
#include <cstdlib>
#include "gfx/font.h"

namespace neo {

bool Catalog::load(const std::string& path, std::string& error) {
  std::vector<std::string> errors;
  for (auto& b : loadData(path, errors)) {
    if (b.type == "style") styles[b.id] = b.list("names");
    else if (b.type == "palette") { for (auto& c : b.list("colors")) { DataBlock one; one.values = {{"c", c}}; palettes[b.id].push_back(one.color("c", rgb(0xffffff))); } }
    else if (b.type == "body") bodies.push_back(b);
    else if (b.type == "outfit") outfits.push_back(b);
    else if (b.type == "worn") worn.push_back(b);
    else if (b.type == "form") forms.push_back(b);
    else if (b.type == "travel") travels.push_back(b);
    else if (b.type == "level") levels.push_back(b);
    else if (b.type == "hint") hints[b.id] = b.str("text");
    else if (b.type == "theme") themes.push_back(b);
    else if (b.type == "emblem") {
      Emblem e{b.id, {}};
      size_t row = 0;
      for (auto& kv : b.values) if (kv.first == "row" && row < 16) { for (size_t i = 0; i < 16 && i < kv.second.size(); i++) if (kv.second[i] == 'x') e.picture[row] |= uint16_t(1u << i); row++; }
      if (row != 16) errors.push_back(b.where + ": an emblem needs 16 rows");
      emblems.push_back(e);
    } else errors.push_back(b.where + ": unknown block type '" + b.type + "'");
  }
  for (const char* need : {"mask", "pattern", "cut", "belt", "backing", "glove_style", "boot_style", "skirt_style", "brow", "beard", "marks", "finish", "cape_style"}) if (styles[need].empty()) errors.push_back(path + ": no [style " + need + "]");
  if (bodies.empty()) errors.push_back(path + ": no [body] blocks");
  if (forms.empty() || travels.empty() || levels.empty() || themes.empty()) errors.push_back(path + ": needs [form], [travel], [level] and [theme] blocks");
  for (char c = 'A'; c <= 'Z'; c++) {  // the interface's letters, twice the size
    Emblem e{std::string("letter ") + c, {}};
    const uint8_t* g = kFont[c - 32];
    for (int y = 0; y < 14; y++) for (int x = 0; x < 10; x++) if (g[x / 2] >> (y / 2) & 1) e.picture[size_t(y + 1)] |= uint16_t(1u << (x + 3));
    emblems.push_back(e);
  }
  if (!errors.empty()) { error = errors[0]; return false; }
  return true;
}

const std::vector<std::string>& Catalog::names(const std::string& list) const { static const std::vector<std::string> none; auto i = styles.find(list); return i == styles.end() ? none : i->second; }

int Catalog::style(const std::string& list, const DataBlock& look, const std::string& key, int fallback) const {
  const std::string* v = look.find(key);
  if (!v || v->empty()) return fallback;
  const auto& all = names(list);
  for (size_t i = 0; i < all.size(); i++) if (all[i] == *v) return int(i);
  if ((*v)[0] < '0' || (*v)[0] > '9') return fallback;
  const int n = std::atoi(v->c_str());
  return n < int(all.size()) ? n : fallback;
}
const DataBlock* Catalog::body(const std::string& id) const { for (auto& b : bodies) if (b.id == id) return &b; return nullptr; }
const DataBlock* Catalog::wornGear(const std::string& id) const { for (auto& b : worn) if (b.id == id) return &b; return nullptr; }

std::string emblemText(const Bitmap16& b) { std::string s; char h[8]; for (uint16_t r : b) { std::snprintf(h, sizeof h, "%04x", r); s += h; } return s; }
bool emblemFromText(const std::string& s, Bitmap16& out) {
  if (s.size() != 64 || s.find_first_not_of("0123456789abcdef") != std::string::npos) return false;
  for (size_t i = 0; i < 16; i++) out[i] = uint16_t(std::strtoul(s.substr(i * 4, 4).c_str(), nullptr, 16));
  return true;
}
std::string colorText(Color c) { char h[12]; std::snprintf(h, sizeof h, "#%02x%02x%02x", c.r, c.g, c.b); return h; }
void setValue(DataBlock& b, const std::string& key, const std::string& value) {
  for (auto& kv : b.values) if (kv.first == key) { kv.second = value; return; }
  b.values.emplace_back(key, value);
}
void mergeValues(DataBlock& onto, const DataBlock& from) { for (auto& kv : from.values) setValue(onto, kv.first, kv.second); }

}  // namespace neo
