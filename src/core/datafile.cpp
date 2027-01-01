#include "core/datafile.h"
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace neo {

std::string trim(const std::string& s) {
  size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

bool readFile(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::stringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

const std::string* DataBlock::find(const std::string& key) const {
  for (auto& kv : values) if (kv.first == key) return &kv.second;
  return nullptr;
}
std::string DataBlock::str(const std::string& key, const std::string& fallback) const { auto* v = find(key); return v ? *v : fallback; }
float DataBlock::num(const std::string& key, float fallback) const {
  auto* v = find(key);
  const float f = v ? float(std::atof(v->c_str())) : fallback;
  return std::isfinite(f) ? f : fallback;
}
bool DataBlock::flag(const std::string& key, bool fallback) const { auto* v = find(key); return v ? *v == "true" || *v == "yes" || *v == "1" : fallback; }
Color DataBlock::color(const std::string& key, Color fallback) const {
  auto* v = find(key);
  if (!v || v->size() != 7 || (*v)[0] != '#') return fallback;
  return rgb(uint32_t(std::strtoul(v->c_str() + 1, nullptr, 16)));
}
std::vector<std::string> DataBlock::list(const std::string& key) const {
  std::vector<std::string> out;
  if (auto* v = find(key)) {
    std::stringstream ss(*v);
    std::string item;
    while (std::getline(ss, item, ',')) if (!(item = trim(item)).empty()) out.push_back(item);
  }
  return out;
}
Vec3 DataBlock::vec3(const std::string& key, Vec3 fallback) const {
  auto l = list(key);
  return l.size() == 3 ? Vec3{float(std::atof(l[0].c_str())), float(std::atof(l[1].c_str())), float(std::atof(l[2].c_str()))} : fallback;
}

std::vector<DataBlock> parseData(const std::string& text, const std::string& name, std::vector<std::string>& errors) {
  std::vector<DataBlock> out;
  std::stringstream ss(text);
  std::string line;
  for (int n = 1; std::getline(ss, line); n++) {
    // A # starts a comment only at the line start or after a space, and never before a hex colour.
    for (size_t i = 0; i < line.size(); i++) {
      if (line[i] != '#' || (i && line[i - 1] != ' ' && line[i - 1] != '\t')) continue;
      bool hex = line.size() >= i + 7;
      for (size_t k = 1; hex && k <= 6; k++) hex = std::isxdigit(static_cast<unsigned char>(line[i + k])) != 0;
      if (!hex) { line.resize(i); break; }
    }
    line = trim(line);
    if (line.empty()) continue;
    std::string where = name + ":" + std::to_string(n);
    if (line[0] == '[') {
      size_t sp = line.find(' ');
      if (line.back() != ']' || sp == std::string::npos) { errors.push_back(where + ": expected [type id]"); continue; }
      DataBlock b;
      b.type = line.substr(1, sp - 1);
      b.id = trim(line.substr(sp, line.size() - sp - 1));
      b.where = where;
      out.push_back(std::move(b));
      continue;
    }
    size_t eq = line.find('=');
    if (eq == std::string::npos || out.empty()) { errors.push_back(where + ": expected key = value inside a [type id] block"); continue; }
    out.back().values.emplace_back(trim(line.substr(0, eq)), trim(line.substr(eq + 1)));
  }
  return out;
}

std::vector<DataBlock> loadData(const std::string& path, std::vector<std::string>& errors) {
  std::string text;
  if (!readFile(path, text)) { errors.push_back(path + ": cannot open"); return {}; }
  return parseData(text, path, errors);
}

}  // namespace neo
