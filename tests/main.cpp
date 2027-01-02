#include "check.h"
#include <cstring>

int failures = 0;
std::vector<Test>& allTests() { static std::vector<Test> t; return t; }

int main(int argc, char** argv) {
  int ran = 0, bad = 0, part = 0, parts = 0, at = 0;
  if (argc > 1 && std::sscanf(argv[1], "%d/%d", &part, &parts) == 2) argc = 1;   // "2/4": the second of four shares, to run side by side
  for (auto& t : allTests()) {
    if (parts > 0 && at++ % parts != part - 1) continue;
    if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
    const int before = failures;
    t.run();
    ran++;
    if (failures != before) { bad++; std::printf("FAIL %s\n", t.name); }
  }
  std::printf("%d of %d tests passed\n", ran - bad, ran);
  return bad || !ran;
}
