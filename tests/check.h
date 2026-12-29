#pragma once

#include <iostream>
#include <string>
#include <vector>

/// A failed check reports itself and lets the rest run; report() gives main's
/// exit code.
inline int& failures() {
  static int count = 0;
  return count;
}

template <typename A, typename B>
void checkEqual(const A& actual, const B& expected, const char* what,
                const char* file, int line) {
  if (actual == expected) return;
  ++failures();
  std::cerr << file << ":" << line << ": " << what << "\n  is       "
            << actual << "\n  expected " << expected << "\n";
}

inline void check(bool ok, const char* what, const char* file, int line) {
  if (ok) return;
  ++failures();
  std::cerr << file << ":" << line << ": " << what << "\n";
}

#define CHECK(x) check(static_cast<bool>(x), #x, __FILE__, __LINE__)
#define CHECK_EQ(actual, expected) \
  checkEqual((actual), (expected), #actual, __FILE__, __LINE__)

inline int report() {
  if (failures()) {
    std::cerr << failures() << " failed\n";
    return 1;
  }
  std::cout << "ok\n";
  return 0;
}
