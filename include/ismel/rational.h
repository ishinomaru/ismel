#pragma once

#include <cstdint>
#include <string>

namespace ismel {

/// An exact fraction in lowest terms with a positive denominator.
///
/// Score time is measured in whole notes: a quarter is 1/4, a triplet eighth
/// 1/12. Exact arithmetic keeps tuplets and `divisions` changes from drifting
/// the way doubles would.
///
/// No operation overflows. A result whose terms do not fit in 64 bits is
/// worked out as a double and rounded to a multiple of 1/kGrid, which holds
/// every tuplet of up to 13 exactly; past the range of 64 bits it saturates.
class Rational {
 public:
  /// 2^12 * 3^4 * 5^2 * 7 * 11 * 13.
  static constexpr int64_t kGrid = 8302694400;

  constexpr Rational() = default;

  /// `denominator` must not be 0; a 0 reads as 1 rather than trapping.
  Rational(int64_t numerator, int64_t denominator = 1);

  int64_t numerator() const { return num_; }
  int64_t denominator() const { return den_; }

  bool isZero() const { return num_ == 0; }
  bool isNegative() const { return num_ < 0; }
  Rational abs() const { return isNegative() ? -*this : *this; }
  double toDouble() const {
    return static_cast<double>(num_) / static_cast<double>(den_);
  }
  std::string toString() const;

  Rational operator-() const;
  friend Rational operator+(const Rational& a, const Rational& b);
  friend Rational operator-(const Rational& a, const Rational& b);
  friend Rational operator*(const Rational& a, const Rational& b);
  Rational& operator+=(const Rational& o) { return *this = *this + o; }
  Rational& operator-=(const Rational& o) { return *this = *this - o; }

  /// -1, 0 or 1. Exact for all values.
  static int compare(const Rational& a, const Rational& b);

  friend bool operator==(const Rational& a, const Rational& b) {
    return a.num_ == b.num_ && a.den_ == b.den_;
  }
  friend bool operator!=(const Rational& a, const Rational& b) {
    return !(a == b);
  }
  friend bool operator<(const Rational& a, const Rational& b) {
    return compare(a, b) < 0;
  }
  friend bool operator>(const Rational& a, const Rational& b) {
    return compare(a, b) > 0;
  }
  friend bool operator<=(const Rational& a, const Rational& b) {
    return compare(a, b) <= 0;
  }
  friend bool operator>=(const Rational& a, const Rational& b) {
    return compare(a, b) >= 0;
  }

 private:
  /// Of terms that are in lowest terms already.
  static Rational lowest(int64_t numerator, int64_t denominator) {
    Rational r;
    r.num_ = numerator;
    r.den_ = denominator;
    return r;
  }

  int64_t num_ = 0;
  int64_t den_ = 1;
};

}  // namespace ismel
