#include "check.h"
#include <atomic>
#include "core/datafile.h"
#include "core/jobs.h"
using namespace neo;

TEST(datafile_reads_blocks) {
  std::vector<std::string> errors;
  auto d = parseData("# note\n[unit bob]\nname = Bob the Big # tail\nheight = 2.5\npowers = a, b , c\nskin = #ff8000\nflies = true\n[unit ann]\n", "t", errors);
  CHECK(errors.empty());
  CHECK(d.size() == 2);
  CHECK(d[0].type == "unit" && d[0].id == "bob" && d[0].str("name") == "Bob the Big");
  CHECK(d[0].num("height") == 2.5f && d[0].flag("flies"));
  CHECK(d[0].list("powers").size() == 3 && d[0].list("powers")[1] == "b");
  CHECK(d[0].color("skin", {}).r == 255 && d[0].color("skin", {}).g == 128);
  CHECK(d[1].num("height", 7) == 7);
}
TEST(datafile_reports_bad_lines) {
  std::vector<std::string> errors;
  auto d = parseData("[unit a]\nnonsense\nhp = 3\n", "t.txt", errors);
  CHECK(errors.size() == 1 && errors[0].find("t.txt:2") != std::string::npos);
  CHECK(d.size() == 1 && d[0].num("hp") == 3);
}
TEST(jobs_run_each_index_once) {
  std::vector<std::atomic<int>> hit(1000);
  for (int round = 0; round < 20; round++) parallelFor(1000, [&](int i) { hit[size_t(i)]++; });
  bool ok = true;
  for (auto& h : hit) ok = ok && h == 20;
  CHECK(ok);
}
