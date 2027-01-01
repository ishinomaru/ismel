#include "ismel/rational.h"

#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>

namespace ismel {
namespace {

constexpr int64_t kMax = std::numeric_limits<int64_t>::max();

/// INT64_MIN has no positive counterpart; every stored term stays above it.
int64_t clampMin(int64_t v) { return v < -kMax ? -kMax : v; }

std::optional<int64_t> checkedAdd(int64_t a, int64_t b) {
  if (b > 0 ? a > kMax - b : a < -kMax - b) return std::nullopt;
  return a + b;
}

std::optional<int64_t> checkedMul(int64_t a, int64_t b) {
  if (a == 0 || b == 0) return 0;
  const int64_t x = a < 0 ? -a : a;
  const int64_t y = b < 0 ? -b : b;
  if (x > kMax / y) return std::nullopt;
  return a * b;
}

/// The multiple of 1/kGrid nearest `v`, or the integer when that is out of
/// the grid's range.
Rational onGrid(double v) {
  constexpr double kLimit = 9.2e18;  // Just inside int64_t.
  const double scaled = v * static_cast<double>(Rational::kGrid);
  if (std::abs(scaled) < kLimit) {
    return Rational(std::llround(scaled), Rational::kGrid);
  }
  if (std::abs(v) < kLimit) return Rational(std::llround(v));
  return Rational(v < 0 ? -kMax : kMax);
}

}  // namespace

Rational::Rational(int64_t numerator, int64_t denominator) {
  numerator = clampMin(numerator);
  denominator = clampMin(denominator);
  if (denominator == 0) denominator = 1;
  if (denominator == 1) {
    num_ = numerator;
    return;
  }
  if (denominator < 0) {
    numerator = -numerator;
    denominator = -denominator;
  }
  const int64_t g = std::gcd(numerator, denominator);
  num_ = numerator / g;
  den_ = denominator / g;
}

std::string Rational::toString() const {
  return den_ == 1 ? std::to_string(num_)
                   : std::to_string(num_) + "/" + std::to_string(den_);
}

Rational Rational::operator-() const {
  return lowest(-num_, den_);
}

Rational operator+(const Rational& a, const Rational& b) {
  if (a.den_ == b.den_) {
    if (const auto n = checkedAdd(a.num_, b.num_)) return Rational(*n, a.den_);
  }
  const int64_t g = std::gcd(a.den_, b.den_);
  const auto x = checkedMul(a.num_, b.den_ / g);
  const auto y = checkedMul(b.num_, a.den_ / g);
  const auto n = x && y ? checkedAdd(*x, *y) : std::nullopt;
  if (n) {
    // All that the terms can still have in common.
    const int64_t t = std::gcd(*n, g);
    const auto d = checkedMul(a.den_ / g, b.den_ / t);
    if (d) return Rational::lowest(*n / t, *d);
  }
  return onGrid(a.toDouble() + b.toDouble());
}

Rational operator-(const Rational& a, const Rational& b) { return a + -b; }

Rational operator*(const Rational& a, const Rational& b) {
  // Cancel across first: the product of what is left is in lowest terms.
  const int64_t g1 = std::gcd(a.num_, b.den_);
  const int64_t g2 = std::gcd(b.num_, a.den_);
  const auto n = checkedMul(a.num_ / g1, b.num_ / g2);
  const auto d = checkedMul(a.den_ / g2, b.den_ / g1);
  if (n && d) return Rational::lowest(*n, *d);
  return onGrid(a.toDouble() * b.toDouble());
}

int Rational::compare(const Rational& a, const Rational& b) {
  if (a.den_ == b.den_) return a.num_ < b.num_ ? -1 : a.num_ > b.num_;
  if (a.isNegative() != b.isNegative()) return a.isNegative() ? -1 : 1;
  const auto isSmall = [](const Rational& r) {
    constexpr int64_t kSmall = int64_t{1} << 31;
    return r.num_ < kSmall && r.num_ > -kSmall && r.den_ < kSmall;
  };
  if (isSmall(a) && isSmall(b)) {
    const int64_t x = a.num_ * b.den_, y = b.num_ * a.den_;
    return x < y ? -1 : x > y;
  }
  // Both have the same sign: walk the continued fractions, which never
  // multiplies.
  int64_t an = a.num_ < 0 ? -a.num_ : a.num_;
  int64_t bn = b.num_ < 0 ? -b.num_ : b.num_;
  int64_t ad = a.den_;
  int64_t bd = b.den_;
  int sign = a.isNegative() ? -1 : 1;
  while (true) {
    const int64_t aq = an / ad;
    const int64_t bq = bn / bd;
    if (aq != bq) return aq < bq ? -sign : sign;
    an %= ad;
    bn %= bd;
    if (an == 0 || bn == 0) {
      if (an == bn) return 0;
      return an == 0 ? -sign : sign;
    }
    // Compare the reciprocals of the remainders, which reverses the order.
    std::swap(an, ad);
    std::swap(bn, bd);
    sign = -sign;
  }
}

}  // namespace ismel
