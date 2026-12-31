#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>

#include "check.h"
#include "ismel/rational.h"

using ismel::Rational;

namespace {

void termsAndOrder() {
  CHECK_EQ(Rational(2, -4).toString(), "-1/2");
  CHECK(Rational(1, 3) + Rational(1, 6) == Rational(1, 2));
  CHECK_EQ((Rational(1, 4) + Rational(1, 4)).toString(), "1/2");
  CHECK_EQ((Rational(1, 4) - Rational(1, 4)).toString(), "0");
  CHECK(Rational(1, 3) < Rational(1, 2));
  CHECK(Rational(-1, 2) < Rational(-1, 3));
  CHECK(Rational(-1, 2) < Rational(0));
  CHECK(Rational(0) < Rational(1, 9));
  CHECK_EQ(Rational(3, 0).toString(), "3");
  CHECK(Rational(3, 4) * Rational(int64_t{1} << 40, 3) ==
        Rational(int64_t{1} << 38));
}

void noOverflow() {
  const Rational a(1, 2147483659);  // A prime above 2^31.
  const Rational b(1, 2147483693);  // Another.
  CHECK(a + b > a);
  CHECK((a + b) - b == a);
  // 1/3 + 1/(ab) has no 64-bit denominator. The grid it is rounded to
  // holds 1/3.
  CHECK(Rational(1, 3) + a * b == Rational(1, 3));
  CHECK(Rational(-1, 3) - a * b == Rational(-1, 3));

  const int64_t max = std::numeric_limits<int64_t>::max();
  const int64_t min = std::numeric_limits<int64_t>::min();
  CHECK(Rational(max) + Rational(max) == Rational(max));
  CHECK(Rational(min) + Rational(min) == Rational(-max));
  CHECK(Rational(max) * Rational(-2) == Rational(-max));
  CHECK(Rational(min, min) == Rational(1));
  CHECK(Rational(max, max - 1) > Rational(max - 1, max));
  CHECK(Rational(max, max - 1) > Rational(1));
}

/// Against doubles, on terms of every size.
void againstDoubles() {
  std::mt19937_64 gen(1);
  const auto term = [&](bool sign) {
    const auto v = static_cast<int64_t>(gen() >> (1 + gen() % 62)) + 1;
    return sign && gen() % 2 ? -v : v;
  };
  const auto near = [](double x, double y) {
    const double size = std::max({1.0, std::abs(x), std::abs(y)});
    return std::abs(x - y) <= 1e-8 * size;
  };
  for (int i = 0; i < 200000; ++i) {
    const Rational a(term(true), term(false));
    const Rational b(term(true), term(false));
    const double x = a.toDouble(), y = b.toDouble();
    if (std::abs(x + y) < 9e18) CHECK(near((a + b).toDouble(), x + y));
    if (std::abs(x * y) < 9e18) CHECK(near((a * b).toDouble(), x * y));
    CHECK_EQ(Rational::compare(a, b), -Rational::compare(b, a));
    if (!near(x, y)) CHECK_EQ(a < b, x < y);
  }
}

}  // namespace

int main() {
  // What fits once reduced is exact.
  const int64_t two = int64_t{1} << 21;
  CHECK(Rational(1, two * 2097151) + Rational(1, two * 2097155) ==
        Rational(2097153, 4611690416470753280));
  termsAndOrder();
  noOverflow();
  againstDoubles();
  return report();
}
