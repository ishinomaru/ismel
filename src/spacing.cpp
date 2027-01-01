#include "spacing.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace ismel {
namespace {

/// The space after a note of `length` when nothing else asks for more.
double springFor(double length) {
  return std::max(1.4, 3.6 + 1.1 * std::log2(length * 4));
}

/// The natural width of a long rest.
constexpr double kLongRest = 11;

struct Rod {
  size_t from, to;
  double length;
};

/// The columns of a run of measures, and what holds them apart: springs
/// between neighbours, which stretch, and rods between any two, which do not.
struct Frame {
  SystemPlan plan;
  std::vector<double> springs;  // Before each column.
  std::vector<Rod> rods;        // By where they end.

  /// Places the columns with the springs `stretch` times their length.
  double solve(double stretch) {
    auto& columns = plan.columns;
    size_t rod = 0;
    columns[0].x = 0;
    for (size_t i = 1; i < columns.size(); ++i) {
      double x = columns[i - 1].x + springs[i] * stretch;
      for (; rod < rods.size() && rods[rod].to == i; ++rod) {
        x = std::max(x, columns[rods[rod].from].x + rods[rod].length);
      }
      columns[i].x = x;
    }
    return width();
  }

  /// With the signs after the last bar line.
  double width() const {
    return plan.columns.back().x + plan.changes.back().end;
  }
};

class Spacer {
 public:
  explicit Spacer(const Engraving& e) : e_(e) {
    findTimes();
    afterBars_.push_back(0);
    for (size_t m = 1; m <= e.measures.size(); ++m) {
      const SignPlan signs = change(m, barAfter(m - 1, false), false);
      afterBars_.push_back(signs.gap + signs.end);
    }
  }

  /// Starts with the clefs and signatures of a system, or a bar line.
  Frame frame(size_t first, size_t last, bool startsSystem) const {
    Frame f;
    f.plan.first = first;
    f.plan.last = last;
    auto& columns = f.plan.columns;
    columns.push_back({Column::start, first, Rational(0), 0});
    f.springs.push_back(0);
    for (size_t m = first; m < last; ++m) {
      f.plan.measureColumns.push_back(columns.size());
      const auto& measure = times_[m];
      for (size_t i = 0; i < measure.times.size(); ++i) {
        columns.push_back({Column::time, m, measure.times[i], 0});
        f.springs.push_back(i == 0 ? 0 : measure.springs[i - 1]);
      }
      columns.push_back({Column::bar, m, Rational(0), 0});
      f.plan.ends.push_back(measure.end);
      f.springs.push_back(measure.springs.back());
    }
    f.plan.measureColumns.push_back(columns.size());

    if (startsSystem) f.plan.prefix = opening(first);
    for (size_t m = first; m < last; ++m) {
      f.plan.bars.push_back(barAfter(m, startsSystem && m + 1 == last));
      f.plan.changes.push_back(change(m + 1, f.plan.bars.back(), m + 1 == last));
    }
    const double start = startsSystem ? f.plan.prefix.end : afterBar(first);
    f.rods.push_back({0, 1, start + kStartGap});
    for (size_t i = 1; i + 1 < columns.size(); ++i) {
      if (columns[i].kind == Column::bar) {
        const size_t next = columns[i].measure + 1;
        if (isInside(next)) continue;
        f.rods.push_back({i, i + 1, afterBar(next) + kStartGap});
      }
    }
    for (size_t staff = 0; staff < e_.staves.size(); ++staff) {
      hold(f, staff, start);
      holdLyrics(f, static_cast<int>(staff));
    }
    holdNames(f);
    // Most staves have one between the same two columns: the longest holds.
    std::sort(f.rods.begin(), f.rods.end(), [](const Rod& a, const Rod& b) {
      return std::tie(a.to, a.from, b.length) < std::tie(b.to, b.from, a.length);
    });
    f.rods.erase(std::unique(f.rods.begin(), f.rods.end(),
                             [](const Rod& a, const Rod& b) {
                               return a.to == b.to && a.from == b.from;
                             }),
                 f.rods.end());
    return f;
  }

  SignPlan prefix(size_t m) const {
    double key = kSignMargin;
    for (size_t s = 0; s < e_.staves.size(); ++s) {
      const auto& clef = e_.clefAt(static_cast<int>(s), m, Rational(0));
      if (!clef.glyph) continue;
      key = std::max(key, kSignMargin + clef.glyph->advance + kSignGap);
    }
    return signs(key, true, m);
  }

  /// Of one measure within a system, with nothing stretched.
  double measureWidth(size_t m) const {
    return frame(m, nextOf(m), false).solve(1) - afterBar(m);
  }

  /// How much more a measure takes that is not the first of its system, for the
  /// blank space before it.
  double gapWidth(size_t m) const {
    if (gapOf(m) <= 0) return 0;
    return afterBar(m) - change(m, barAfter(m - 1, true), true).end;
  }

  /// The next measure, past the long rest that [m] may start.
  size_t nextOf(size_t m) const {
    return m + static_cast<size_t>(std::max(1, e_.measures[m].run));
  }

 private:
  /// Whether a measure goes on a long rest.
  bool isInside(size_t m) const {
    return e_.measures[m].run > 0 && !e_.measures[m].startsRun;
  }

  struct Times {
    std::vector<Rational> times;
    std::vector<double> springs;  // After each.
    Rational end;  // Of the measure, which may be past its last chord's.
  };

  /// The blank space before a measure that is not the first.
  double gapOf(size_t m) const {
    if (m >= e_.measures.size() || e_.measures[m - 1].goesOn) return 0;
    return e_.measures[m].gapBefore;
  }

  int keyAt(size_t staff, size_t m) const {
    return m < e_.measures.size() ? e_.keys[staff][m] : 0;
  }

  bool showsTime(size_t staff, size_t m, bool prefix) const {
    const auto& times = e_.times[staff];
    if (m >= times.size() || !times[m] || times[m]->groups.empty()) {
      return false;
    }
    if (m == 0) return prefix;
    return !sameTime(times[m - 1], times[m]);
  }

  /// The signs before measure `m`, from `x`: all of them where a system opens,
  /// else those that change.
  SignPlan signs(double x, bool opens, size_t m) const {
    SignPlan plan{x, x, x};
    for (size_t s = 0; s < e_.staves.size(); ++s) {
      const int from = opens ? 0 : keyAt(s, m - 1), to = keyAt(s, m);
      if (from == to) continue;
      plan.time =
          std::max(plan.time, x + keySigns(from, to).width() + kSignGap);
    }
    plan.end = plan.time;
    for (size_t s = 0; s < e_.staves.size(); ++s) {
      if (!showsTime(s, m, opens)) continue;
      plan.end = std::max(plan.end,
                          plan.time + timeWidth(*e_.times[s][m]) + kSignGap);
    }
    return plan;
  }

  /// All that stands where the staff opens with a measure.
  SignPlan opening(size_t m) const {
    SignPlan plan = prefix(m);
    if (opensRepeat(m)) {
      plan.repeat = plan.end;
      plan.end += barlineParts(Barline::repeatStart).width;
    }
    return plan;
  }

  /// The signs of a change after the bar line before measure `m`, or all where
  /// blank space comes first, but at the end of a system.
  SignPlan change(size_t m, Barline line, bool endsSystem) const {
    const double bar = barlineParts(line).width;
    if (m >= e_.measures.size()) return {bar, bar, bar};
    if (const double gap = gapOf(m); gap > 0 && !endsSystem) {
      SignPlan plan = opening(m);
      plan.gap = bar + gap;
      return plan;
    }
    SignPlan plan = signs(bar + kSignGap, false, m);
    if (plan.end == plan.key) plan.end = bar;
    return plan;
  }

  double afterBar(size_t m) const { return afterBars_[m]; }

  /// At the end of a system, or before blank space, the start of a repeat is
  /// left to what comes next.
  Barline barAfter(size_t m, bool endsSystem) const {
    const MeasureInfo& info = e_.measures[m];
    return endsSystem || gapOf(m + 1) > 0 ? info.endAlone : info.end;
  }

  bool opensRepeat(size_t m) const {
    if (m == 0) return e_.measures[0].start == Barline::repeatStart;
    const Barline b = e_.measures[m - 1].end;
    return b == Barline::repeatStart || b == Barline::repeatBoth;
  }

  void findTimes() {
    times_.resize(e_.measures.size());
    // Chord names stand at times of their own.
    names_.resize(times_.size());
    for (const Direction& d : e_.directions) {
      if (d.kind == DirectionKind::harmony) names_[d.measure].push_back(&d);
    }
    for (auto& names : names_) {
      std::stable_sort(names.begin(), names.end(),
                       [](const auto* a, const auto* b) { return a->at < b->at; });
    }
    for (size_t m = 0; m < times_.size(); ++m) {
      Times& t = times_[m];
      t.times.push_back(Rational(0));
      Rational end;
      for (const auto& staff : e_.columns) {
        for (const int i : staff[m]) {
          const Chord& c = e_.chords[i];
          end = std::max(end, c.onset + c.duration);
          if (!c.fillsMeasure) t.times.push_back(c.onset);
        }
      }
      for (const Direction* d : names_[m]) t.times.push_back(d->at);
      std::sort(t.times.begin(), t.times.end());
      t.times.erase(std::unique(t.times.begin(), t.times.end()),
                    t.times.end());
      if (end <= t.times.back()) end = t.times.back() + Rational(1, 4);
      t.end = std::max(e_.measures[m].length, t.times.back());

      // Each time is as wide as its share of the shortest note sounding.
      std::vector<double> shortest(t.times.size(), 1e9);
      for (const auto& staff : e_.columns) {
        for (const int i : staff[m]) {
          const Chord& c = e_.chords[i];
          if (c.fillsMeasure || c.duration.isZero()) continue;
          const Rational until = c.onset + c.duration;
          auto at = std::lower_bound(t.times.begin(), t.times.end(), c.onset);
          for (; at != t.times.end() && *at < until; ++at) {
            double& s = shortest[static_cast<size_t>(at - t.times.begin())];
            s = std::min(s, c.duration.toDouble());
          }
        }
      }
      for (size_t i = 0; i < t.times.size(); ++i) {
        const Rational next = i + 1 < t.times.size() ? t.times[i + 1] : end;
        const double gap = (next - t.times[i]).toDouble();
        const double note = std::max(gap, shortest[i] < 1e8 ? shortest[i] : gap);
        if (e_.measures[m].run > 0) {
          t.springs.push_back(kLongRest / e_.measures[m].run);
          continue;
        }
        // Two times may be too close to tell apart.
        t.springs.push_back(note > 0 ? springFor(note) * gap / note : 0.1);
      }
    }
  }

  /// Keeps what stands on a staff from running into its neighbours.
  void hold(Frame& f, size_t staff, double start) const {
    const auto& columns = f.plan.columns;
    size_t before = 0;
    double right = start + 0.5;
    const auto place = [&](size_t i, double left, double newRight) {
      f.rods.push_back({before, i, right + left});
      before = i;
      right = newRight;
    };
    const auto& clefs = e_.clefs[staff];
    auto clef = std::upper_bound(
        clefs.begin(), clefs.end(), f.plan.first,
        [](size_t m, const ClefChange& c) {
          return m < c.measure || (m == c.measure && c.at > Rational(0));
        });
    size_t i = 1;
    for (size_t m = f.plan.first; m < f.plan.last; ++m) {
      const auto& chords = e_.columns[staff][m];
      size_t next = 0;
      double after = 0;
      for (; columns[i].kind == Column::time; ++i) {
        double left = 0, reach = -1;
        for (; next < chords.size(); ++next) {
          const Chord& c = e_.chords[chords[next]];
          if (c.fillsMeasure) {
            // The rest has room, but graces around it need their own.
            if (!c.graces.empty()) {
              left = std::max(left, c.before);
              reach = std::max(reach, 0.0);
            }
            after = std::max(after, gracesWidth(e_, c.afterGraces));
            continue;
          }
          if (c.onset != columns[i].at) break;
          left = std::max(left, c.before);
          reach = std::max(reach, c.after);
        }
        for (; clef != clefs.end() && clef->measure == m &&
               clef->at <= columns[i].at;
             ++clef) {
          left += clefWidth(*clef);
          reach = std::max(reach, 0.0);
        }
        if (reach >= 0) place(i, left, reach + 0.4);
      }
      if (m + 1 < f.plan.last && isInside(m + 1)) {
        ++i;
        continue;
      }
      if (e_.measures[m].run > 0) right += 4;
      // A clef that changes with the next measure stands before the line.
      double left = 0.2 + after;
      for (; clef != clefs.end() &&
             (clef->measure == m ||
              (clef->measure == m + 1 && clef->at.isZero()));
           ++clef) {
        if (clef->measure > m && f.plan.isApart(m + 1)) continue;
        left += clefWidth(*clef);
      }
      place(i, left, 0);
      right = afterBar(m + 1) + 0.4;
      ++i;
    }
  }

  static double clefWidth(const ClefChange& c) {
    return c.clef.glyph
               ? c.clef.glyph->advance * kClefChange + kClefChangeGap + 0.1
               : 0;
  }

  /// Keeps the syllables of each verse apart.
  void holdLyrics(Frame& f, int staff) const {
    if (!e_.staves[staff].isSung()) return;
    struct Last {
      size_t column = 0;
      double right = 0;
    };
    std::map<int, Last> verses;
    const auto& columns = f.plan.columns;
    size_t i = 1;
    for (size_t m = f.plan.first; m < f.plan.last; ++m) {
      for (const int index : e_.columns[staff][m]) {
        const Chord& c = e_.chords[index];
        while (columns[i].kind == Column::time && columns[i].at < c.onset) ++i;
        for (const Syllable& s : c.lyrics) {
          if (s.text.empty() || c.isRest) continue;
          const double middle = c.shift + c.headWidth() / 2;
          const double right = middle + s.width / 2 + (s.hyphen ? 1.0 : 0.7);
          Last& last = verses[s.verse * 2 + (s.above ? 1 : 0)];
          if (last.column == i) {
            // Two voices sing at once, to one line of lyrics.
            last.right = std::max(last.right, right);
            continue;
          }
          f.rods.push_back(
              {last.column, i, last.right + s.width / 2 - middle});
          last = {i, right};
        }
      }
      while (columns[i].kind == Column::time) ++i;
      ++i;
    }
    for (const auto& [verse, last] : verses) {
      if (last.column == 0) continue;
      f.rods.push_back({last.column, columns.size() - 1, last.right - 0.7});
    }
  }

  /// Keeps the chord names of each staff apart.
  void holdNames(Frame& f) const {
    struct Last {
      size_t column = 0;
      double right = 0;
    };
    std::map<int, Last> staves;
    const auto& columns = f.plan.columns;
    for (size_t m = f.plan.first; m < f.plan.last; ++m) {
      size_t i = f.plan.measureColumns[m - f.plan.first];
      for (const Direction* d : names_[m]) {
        while (columns[i].kind == Column::time && columns[i].at < d->at) ++i;
        Last& last = staves[d->staff];
        if (last.column != i) {
          f.rods.push_back({last.column, i, last.right});
          last = {i, 0};
        }
        last.right += d->width + kNameGap;
      }
    }
    for (const auto& [staff, last] : staves) {
      f.rods.push_back(
          {last.column, columns.size() - 1, last.right - kNameGap});
    }
  }

  const Engraving& e_;
  std::vector<Times> times_;
  /// Where the content after each bar line may start, by the next measure.
  std::vector<double> afterBars_;
  /// By measure, in order of time.
  std::vector<std::vector<const Direction*>> names_;
};

/// Spreads a system over `room`.
void fill(Frame& f, double room, bool isLast) {
  constexpr double kLoose = 1.3;  // A last system is not spread further.
  double low = 0, high = 1;
  if (f.solve(kLoose) <= room && isLast) return;
  while (f.solve(high) < room && high < 1000) high *= 2;
  for (int i = 0; i < 40; ++i) {
    const double middle = (low + high) / 2;
    (f.solve(middle) < room ? low : high) = middle;
  }
  const double end = f.solve(high);
  if (end <= room + 0.01) return;
  // One measure that does not fit is squeezed, between its first notes and its
  // last.
  auto& columns = f.plan.columns;
  const size_t bar = columns.size() - 1;
  const double left = columns[1].x;
  const double run = columns[bar - 1].x - left;
  const double excess = std::min(end - room, run);
  if (excess <= 0) return;
  for (size_t i = 2; i < bar; ++i) {
    columns[i].x -= excess * (columns[i].x - left) / run;
  }
  columns[bar].x -= excess;
}

}  // namespace

double SystemPlan::xOf(size_t measure, const Rational& at) const {
  const size_t m = measure - first;
  const auto begin =
      columns.begin() + static_cast<std::ptrdiff_t>(measureColumns[m]);
  const auto bar =
      columns.begin() + static_cast<std::ptrdiff_t>(measureColumns[m + 1] - 1);
  const auto next = std::upper_bound(
      begin + 1, bar, at,
      [](const Rational& t, const Column& c) { return t < c.at; });
  const Column& before = *(next - 1);
  if (at <= before.at) return before.x;
  const Rational until = next == bar ? ends[m] : next->at;
  if (at >= until) return next->x;
  const double run = (until - before.at).toDouble();
  const double part = run > 0 ? (at - before.at).toDouble() / run : 1;
  return before.x + part * (next->x - before.x);
}

double SystemPlan::startOf(size_t measure) const {
  return columns[measureColumns[measure - first]].x;
}

double SystemPlan::barOf(size_t measure) const {
  return columns[measureColumns[measure - first + 1] - 1].x;
}

double SystemPlan::leftOf(size_t measure) const {
  if (measure == first) return 0;
  return barOf(measure - 1) + changes[measure - first - 1].gap;
}

std::vector<Moment> SystemPlan::momentsOf(size_t measure) const {
  const size_t m = measure - first;
  std::vector<Moment> out;
  for (size_t i = measureColumns[m]; i + 1 < measureColumns[m + 1]; ++i) {
    if (columns[i].at < ends[m] || out.empty()) {
      out.push_back({columns[i].at.toDouble(), columns[i].x});
    }
  }
  out.push_back({ends[m].toDouble(), barOf(measure)});
  return out;
}

std::vector<SystemPlan> planSystems(const Engraving& e, bool fileBreaks,
                                    double firstRoom, double room) {
  std::vector<SystemPlan> out;
  if (e.staves.empty() || e.measures.empty()) return out;
  const Spacer spacer(e);
  const size_t count = e.measures.size();
  const auto finish = [&](Frame& f) {
    f.plan.end = f.width();
    out.push_back(std::move(f.plan));
  };
  if (room <= 0) {
    Frame f = spacer.frame(0, count, true);
    f.solve(1);
    finish(f);
    return out;
  }
  std::vector<double> widths(count);
  for (size_t m = 0; m < count; m = spacer.nextOf(m)) {
    widths[m] = spacer.measureWidth(m);
  }
  // Whether a system can end before a measure: not within a repeat of several
  // measures, unless what hangs together is wider than a system.
  std::vector<char> mayBreak(count + 1, 1);
  for (size_t m = 0; m < count;) {
    const size_t from = m;
    double width = 0;
    do {
      width += widths[m];
      m = spacer.nextOf(m);
    } while (m < count && e.measures[m - 1].goesOn);
    if (spacer.prefix(from).end + width > room) continue;
    std::fill(mayBreak.begin() + static_cast<std::ptrdiff_t>(from) + 1,
              mayBreak.begin() + static_cast<std::ptrdiff_t>(m), 0);
  }
  for (size_t first = 0; first < count;) {
    const double space = first == 0 ? firstRoom : room;
    double width = spacer.prefix(first).end + widths[first];
    std::vector<size_t> ends{spacer.nextOf(first)};
    size_t last = ends[0];
    // A little tighter than natural is still fine.
    while (last < count &&
           width + widths[last] + spacer.gapWidth(last) <= space * 1.05 &&
           !(fileBreaks && e.measures[last].breaksBefore && mayBreak[last])) {
      width += widths[last] + spacer.gapWidth(last);
      last = spacer.nextOf(last);
      ends.push_back(last);
    }
    const bool hasGoodEnd = std::any_of(
        ends.begin(), ends.end(), [&](size_t end) { return mayBreak[end]; });
    const auto dropToGoodEnd = [&] {
      while (hasGoodEnd && ends.size() > 1 && !mayBreak[ends.back()]) {
        ends.pop_back();
      }
      last = ends.back();
    };
    dropToGoodEnd();
    Frame f = spacer.frame(first, last, true);
    while (ends.size() > 1 && f.solve(0.75) > space) {
      ends.pop_back();
      dropToGoodEnd();
      f = spacer.frame(first, last, true);
    }
    fill(f, space, last == count);
    finish(f);
    first = last;
  }
  return out;
}

BarlineParts barlineParts(Barline b) {
  using namespace engraving;
  BarlineParts out;
  const auto stroke = [&](double width, double dash = 0) {
    out.strokes[out.strokeCount++] = {out.width, width, dash};
    out.width += width;
  };
  const auto thin = [&] { stroke(thinBarlineThickness); };
  const auto thick = [&] { stroke(thickBarlineThickness); };
  const auto gap = [&] { out.width += thinThickBarlineSeparation; };
  const auto dots = [&](bool after) {
    if (after) out.width += 0.3;
    out.dots[out.dotCount++] = out.width;
    out.width += glyphs::repeatDot.right + (after ? 0 : 0.3);
  };
  switch (b) {
    case Barline::none: break;
    case Barline::single: thin(); break;
    case Barline::dashed:
      stroke(thinBarlineThickness, dashedBarlineDashLength);
      break;
    case Barline::doubled:
      thin();
      out.width += barlineSeparation;
      thin();
      break;
    case Barline::final:
      thin();
      gap();
      thick();
      break;
    case Barline::heavyLight:
    case Barline::repeatStart:
      thick();
      gap();
      thin();
      if (b == Barline::repeatStart) dots(true);
      break;
    case Barline::repeatEnd:
    case Barline::repeatBoth:
      dots(false);
      thin();
      gap();
      thick();
      if (b == Barline::repeatBoth) {
        gap();
        thin();
        dots(true);
      }
      break;
  }
  return out;
}

double KeySigns::pitch() const { return glyph->right + 0.05; }

double KeySigns::width() const {
  return count ? (count - 1) * pitch() + glyph->right : 0;
}

KeySigns keySigns(int from, int to) {
  if (to == 0) {
    return {&glyphs::accidentalNatural, std::abs(from), from < 0};
  }
  return {to > 0 ? &glyphs::accidentalSharp : &glyphs::accidentalFlat,
          std::abs(to), to < 0};
}

double timeWidth(const TimeSignature& t) {
  if (t.symbol == "common" || t.symbol == "cut") {
    return glyphs::timeSigCommon.advance;
  }
  double width = 0;
  for (const auto& g : t.groups) {
    if (width > 0) width += kPlusWidth;
    width += groupWidth(g);
  }
  return width;
}

double groupWidth(const TimeSignature::Group& g) {
  return static_cast<double>(
             std::max(g.beats.size(), std::to_string(g.beatType).size())) *
         glyphs::timeSig4.advance;
}

bool sameTime(const TimeSignature* a, const TimeSignature* b) {
  if (!a || !b) return a == b;
  return a->symbol == b->symbol &&
         std::equal(a->groups.begin(), a->groups.end(), b->groups.begin(),
                    b->groups.end(), [](const auto& x, const auto& y) {
                      return x.beats == y.beats && x.beatType == y.beatType;
                    });
}

}  // namespace ismel
