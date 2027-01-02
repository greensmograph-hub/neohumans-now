// Keeps modules apart: a file in src/<module>/ may include only its own headers and those of the
// modules named in the DEPS of its CMakeLists.txt.
#include "check.h"
#include <filesystem>
#include <map>
#include <set>
#include <sstream>
#include "core/datafile.h"
namespace fs = std::filesystem;

TEST(modules_include_only_what_they_declare) {
  const fs::path src = fs::path(NEO_SOURCE_DIR) / "src";
  std::map<std::string, std::set<std::string>> deps;
  for (auto& d : fs::directory_iterator(src)) {
    std::string text, name = d.path().filename().string(), word;
    if (!neo::readFile((d.path() / "CMakeLists.txt").string(), text)) continue;
    deps[name] = {name};
    const size_t at = text.find("DEPS");
    if (at == std::string::npos) { deps[name].insert({"core", "client", "creator", "lair", "garage", "platform", "gfx", "warmap"}); continue; }  // app
    std::istringstream in(text.substr(at + 4, text.find(')', at) - at - 4));
    while (in >> word) deps[name].insert(word);
  }
  CHECK(deps.size() >= 9);
  int files = 0;
  for (auto& f : fs::recursive_directory_iterator(src)) {
    const std::string ext = f.path().extension().string();
    if (ext != ".h" && ext != ".cpp" && ext != ".mm") continue;
    files++;
    const std::string mod = fs::relative(f.path(), src).begin()->string();
    std::string text, line;
    neo::readFile(f.path().string(), text);
    std::istringstream in(text);
    while (std::getline(in, line)) {
      if (line.rfind("#include \"", 0) != 0) continue;
      const std::string inc = line.substr(10), to = inc.substr(0, inc.find('/'));
      if (inc.find('/') != std::string::npos && !deps[mod].count(to)) { CHECK(false); std::printf("  %s includes %s, but %s does not list %s in DEPS\n", f.path().string().c_str(), line.c_str(), mod.c_str(), to.c_str()); }
    }
  }
  CHECK(files > 30);
}
