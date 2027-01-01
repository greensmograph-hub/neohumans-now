// A test is TEST(name) { CHECK(...); }. They register themselves; main.cpp runs them all, or only
// those whose name contains the first argument.
#pragma once
#include <cstdio>
#include <string>
#include <vector>

struct Test { const char* name; void (*run)(); };
std::vector<Test>& allTests();
extern int failures;
struct Register { Register(const char* n, void (*f)()) { allTests().push_back({n, f}); } };
#define TEST(n) static void n(); static Register reg_##n(#n, n); static void n()
#define CHECK(c) do { if (!(c)) { failures++; std::printf("  %s:%d: failed: %s\n", __FILE__, __LINE__, #c); } } while (0)
