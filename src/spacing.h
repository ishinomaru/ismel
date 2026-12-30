#pragma once

#include <array>
#include <optional>
#include <vector>

#include "engraving.h"

namespace ismel {

/// A place notes, or a bar line, are lined up at in every staff.
struct Column {
  enum Kind {
    start,  // Of the system, or in measuring one measure, a bar line.
    time,
    bar,  // The bar line that ends `measure`.
  };
  Kind kind = time;
  size_t measure = 0;
  Rational at;
  double x = 0;  // From the start of the staff lines.
};

/// Where the key and time signatures stand, the same in every staff, and where
/// they end.
struct SignPlan {
  double key = 0, time = 0, end = 0;
  /// Where a repeat starts, if the staff opens there.
  std::optional<double> repeat = std::nullopt;
  /// Within a system, how far the staff lines break off, with the bar line, for
  /// blank space. The places are then from where they go on.
  double gap = 0;
};

/// One system: which measures, and where everything stands in it.
struct SystemPlan {
  size_t first = 0, last = 0;  // Measures; `last` is past the end.
  std::vector<Column> columns;
  /// Where the columns of each measure begin; the last entry ends them.
  std::vector<size_t> measureColumns;
  std::vector<Rational> ends;  // The length of each measure.
  double end = 0;              // Where the staff lines end.
  SignPlan prefix;                // From the start of the system.
  std::vector<SignPlan> changes;  // After each measure, from its bar line.
  std::vector<Barline> bars;      // At the end of each measure.

  /// Where a time is, between columns if it has none of its own.
  double xOf(size_t measure, const Rational& at) const;
  /// Where the content of a measure starts, and its bar line.
  double startOf(size_t measure) const;
  double barOf(size_t measure) const;
  /// Whether blank space stands before a measure.
  bool isApart(size_t measure) const {
    return measure > first && measure < last &&
           changes[measure - first - 1].gap > 0;
  }
  /// Whether the staff opens with a measure: a system starts, or goes on after
  /// blank space.
  bool opens(size_t measure) const {
    return measure == first || isApart(measure);
  }
  /// The signs before a measure that opens, from leftOf() it.
  const SignPlan& openingOf(size_t measure) const {
    return measure == first ? prefix : changes[measure - first - 1];
  }
  /// Where a measure begins: at the bar line before it, or after the space.
  double leftOf(size_t measure) const;
  /// All columns of a measure, and its end.
  std::vector<Moment> momentsOf(size_t measure) const;
  bool has(size_t measure) const { return measure >= first && measure < last; }
};

/// Breaks the score into systems and spaces them. `room` gives how wide the
/// staff lines of a system may be, by whether it is the first; 0 for no end.
std::vector<SystemPlan> planSystems(const Engraving& e, bool fileBreaks,
                                    double firstRoom, double room);

/// The strokes and dots of a bar line, from its left end.
struct BarlineParts {
  struct Stroke {
    double x, width, dash;
  };
  std::array<Stroke, 3> strokes{};
  size_t strokeCount = 0;
  std::array<double, 2> dots{};  // Where each pair of repeat dots starts.
  size_t dotCount = 0;
  double width = 0;
};
BarlineParts barlineParts(Barline b);

/// The signs to draw for a key: a cancelled one's naturals, or its own.
struct KeySigns {
  const Glyph* glyph = nullptr;
  int count = 0;
  bool flats = false;  // Which order they stand in.
  double pitch() const;  // From one to the next.
  double width() const;
};
KeySigns keySigns(int from, int to);

double timeWidth(const TimeSignature& t);
double groupWidth(const TimeSignature::Group& g);
/// The plus sign between two groups, with the space around it.
constexpr double kPlusWidth = glyphs::timeSigPlus.advance + 0.4;
bool sameTime(const TimeSignature* a, const TimeSignature* b);

/// The gap after each of a clef, key and time.
constexpr double kSignGap = 0.7;
/// Before the first of them.
constexpr double kSignMargin = 0.6;
/// A clef within the line is smaller.
constexpr double kClefChange = 0.75;
/// Between it and what it stands before.
constexpr double kClefChangeGap = 0.4;
/// From a bar line, or the signs after it, to the first notes.
constexpr double kStartGap = 0.9;

}  // namespace ismel
