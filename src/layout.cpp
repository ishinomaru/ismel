#include "ismel/layout.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <tuple>

#include "spacing.h"

namespace ismel {
namespace {

using namespace engraving;

/// Between the brackets of a group and one around it.
constexpr double kGroupPitch = 1.1;
constexpr double kNameSize = 2.2;
constexpr double kWordsSize = 2.2;
constexpr double kTechniqueSize = 1.7;
constexpr double kStaffGap = 4;    // At least, between two staves.
constexpr double kSystemGap = 7;   // At least, between two systems.
constexpr double kClearance = 0.6;  // Between what stands around staves,
constexpr double kSystemClearance = 2.5;  // and around systems.
constexpr double kVerseHeight = 2.4;
constexpr double kPageNumberSize = 2.6;
/// How much is put between two systems of a page to fill it.
constexpr double kMostStretch = 8;
/// Around a clef and key held at the edge of a view.
constexpr double kHeldMargin = 0.3;
/// How far a text reaches from its baseline, of its size.
constexpr double kAscent = 0.75;
constexpr double kDescent = 0.25;

/// What is drawn on a staff so far, to place the rest around.
class Skyline {
 public:
  explicit Skyline(double height) : height_(height), bottom_(height) {}

  void add(double left, double right, double top, double bottom) {
    if (!std::isfinite(left + right + top + bottom)) return;
    top_ = std::min(top_, top);
    bottom_ = std::max(bottom_, bottom);
    // The staff itself is always kept free.
    if (top >= 0 && bottom <= height_) return;
    const size_t last = bucketOf(right);
    if (last >= buckets_.size()) buckets_.resize(last + 1);
    for (size_t i = bucketOf(left); i <= last; ++i) {
      addTo(buckets_[i], {left, right, top, bottom});
    }
  }

  /// The highest and lowest points of all, no less than the staff.
  double top() const { return top_; }
  double bottom() const { return bottom_; }

  /// The highest point between two places, no lower than the staff.
  double top(double left, double right) const {
    double y = 0;
    forEach(left, right, [&](const Box& b) { y = std::min(y, b.top); });
    return y;
  }

  double bottom(double left, double right) const {
    double y = height_;
    forEach(left, right, [&](const Box& b) { y = std::max(y, b.bottom); });
    return y;
  }

  /// Where to put something that reaches from `top` to `bottom` of its own
  /// place for it to stand clear of all between `left` and `right`.
  double clear(double left, double right, double top, double bottom,
               double gap, bool below) const {
    return below ? this->bottom(left, right) + gap - top
                 : this->top(left, right) - gap - bottom;
  }

  /// Takes over what reaches over a staff, or under it, from another drawing
  /// that is `dy` lower.
  void addOutside(const Skyline& from, double dy, bool below) {
    for (size_t i = 0; i < from.buckets_.size(); ++i) {
      for (const Box& b : from.buckets_[i]) {
        if (bucketOf(b.left) != i) continue;
        const double top = b.top + dy, bottom = b.bottom + dy;
        if (below ? bottom > height_ : top < 0) {
          add(b.left, b.right, below ? std::max(top, height_) : top,
              below ? bottom : std::min(bottom, 0.0));
        }
      }
    }
  }

  /// How far below this staff's top line the one with `below` must be for
  /// nothing to touch. That one starts `indent` to the left of this one.
  double distanceTo(const Skyline& below, double indent = 0) const {
    double most = bottom_;
    for (size_t i = 0; i < below.buckets_.size(); ++i) {
      for (const Box& b : below.buckets_[i]) {
        if (b.top >= 0 || bucketOf(b.left) != i) continue;
        most = std::max(most, bottom(b.left - indent, b.right - indent) - b.top);
      }
    }
    return most;
  }

 private:
  struct Box {
    double left, right, top, bottom;
  };

  static size_t bucketOf(double x) {
    return static_cast<size_t>(std::clamp(x, 0.0, 1e7) / 8);
  }

  template <typename F>
  void forEach(double left, double right, const F& f) const {
    if (buckets_.empty()) return;
    const size_t last = std::min(bucketOf(right), buckets_.size() - 1);
    for (size_t i = bucketOf(left); i <= last; ++i) {
      for (const Box& b : buckets_[i]) {
        if (b.left < right && left < b.right) f(b);
      }
    }
  }

  std::vector<std::vector<Box>> buckets_;  // By x; a box is in all it touches.
  double height_;  // Of the staff.
  double top_ = 0, bottom_;
};

/// What belongs to one staff, with its top line at 0.
struct Canvas {
  explicit Canvas(double height) : sky(height) {}

  Layout items;
  Skyline sky;
};

void append(Layout& out, const Layout& in, double dx, double dy) {
  for (GlyphItem g : in.glyphs) {
    g.x += dx;
    g.y += dy;
    out.glyphs.push_back(g);
  }
  for (LineItem l : in.lines) {
    l.x1 += dx;
    l.x2 += dx;
    l.y1 += dy;
    l.y2 += dy;
    out.lines.push_back(l);
  }
  for (BeamItem b : in.beams) {
    b.x1 += dx;
    b.x2 += dx;
    b.y1 += dy;
    b.y2 += dy;
    out.beams.push_back(b);
  }
  for (CurveItem c : in.curves) {
    for (double* x : {&c.x1, &c.x2, &c.x3, &c.x4}) *x += dx;
    for (double* y : {&c.y1, &c.y2, &c.y3, &c.y4}) *y += dy;
    out.curves.push_back(c);
  }
  for (TextItem t : in.texts) {
    t.x += dx;
    t.y += dy;
    out.texts.push_back(std::move(t));
  }
  for (NoteBox n : in.notes) {
    n.x += dx;
    n.y += dy;
    out.notes.push_back(n);
  }
}

/// A guess at the width of a text, for a host that cannot measure.
double estimateWidth(std::string_view text, double size) {
  double em = 0;
  for (size_t i = 0; i < text.size();) {
    const auto c = static_cast<unsigned char>(text[i]);
    const size_t bytes = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (bytes >= 3) {
      em += 1;
    } else if (c == ' ' || c == 'i' || c == 'l' || c == '.' || c == ',' ||
               c == '\'') {
      em += 0.28;
    } else if (c == 'm' || c == 'w' || (c >= 'A' && c <= 'Z')) {
      em += 0.72;
    } else {
      em += 0.52;
    }
    i += bytes;
  }
  return em * size;
}

/// Takes the last character off.
void dropLast(std::string& s) {
  while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) {
    s.pop_back();
  }
  if (!s.empty()) s.pop_back();
}

const Glyph* flagGlyph(int flags, bool up) {
  using namespace glyphs;
  static constexpr const Glyph* kUp[] = {&flag8thUp,   &flag16thUp,
                                         &flag32ndUp,  &flag64thUp,
                                         &flag128thUp, &flag256thUp,
                                         &flag512thUp, &flag1024thUp};
  static constexpr const Glyph* kDown[] = {&flag8thDown,   &flag16thDown,
                                           &flag32ndDown,  &flag64thDown,
                                           &flag128thDown, &flag256thDown,
                                           &flag512thDown, &flag1024thDown};
  // Not in one expression, which GCC 13 gets wrong with its sanitizers on.
  const Glyph* const* table = up ? kUp : kDown;
  return table[std::clamp(flags, 1, 8) - 1];
}

const Glyph* digitGlyph(char c) {
  using namespace glyphs;
  static constexpr const Glyph* kDigits[] = {
      &timeSig0, &timeSig1, &timeSig2, &timeSig3, &timeSig4,
      &timeSig5, &timeSig6, &timeSig7, &timeSig8, &timeSig9};
  if (c == '+') return &timeSigPlus;
  return c >= '0' && c <= '9' ? kDigits[c - '0'] : nullptr;
}

const Glyph* tupletDigit(char c) {
  using namespace glyphs;
  static constexpr const Glyph* kDigits[] = {
      &tuplet0, &tuplet1, &tuplet2, &tuplet3, &tuplet4,
      &tuplet5, &tuplet6, &tuplet7, &tuplet8, &tuplet9};
  return c >= '0' && c <= '9' ? kDigits[c - '0'] : nullptr;
}

const Glyph* dynamicGlyph(char c) {
  switch (c) {
    case 'p': return &glyphs::dynamicPiano;
    case 'm': return &glyphs::dynamicMezzo;
    case 'f': return &glyphs::dynamicForte;
    case 'r': return &glyphs::dynamicRinforzando;
    case 's': return &glyphs::dynamicSforzando;
    case 'z': return &glyphs::dynamicZ;
    case 'n': return &glyphs::dynamicNiente;
    default: return nullptr;
  }
}

const Glyph* tremoloGlyph(int strokes) {
  using namespace glyphs;
  static constexpr const Glyph* kTremolos[] = {&tremolo1, &tremolo2, &tremolo3,
                                               &tremolo4, &tremolo5};
  return kTremolos[std::clamp(strokes, 1, 5) - 1];
}

class Drawer {
 public:
  Drawer(const Score::Impl& score, const LayoutOptions& options,
         const MeasureText& measure, Engraving engraving)
      : s_(score),
        options_(options),
        measure_(measure),
        e_(std::move(engraving)),
        page_(options.page ? std::optional(sane(*options.page)) : std::nullopt),
        left_(page_ ? page_->left : 0),
        width_(page_ ? page_->width - page_->left - page_->right
                     : options.width),
        written_(e_.staves.size()) {}

  /// The page this size of which the highest system fits on, when it does not
  /// fit on the one there is.
  std::optional<PageSize> largerPage() const {
    if (!page_) return std::nullopt;
    const double by =
        std::min(highest_ / (page_->height - page_->top - page_->bottom),
                 kMostPage / std::max(page_->width, page_->height));
    if (!(by > 1)) return std::nullopt;
    return PageSize{page_->width * by, page_->height * by, page_->left * by,
                    page_->top * by,   page_->right * by,  page_->bottom * by};
  }

  Layout draw() {
    out_.width = width_;
    if (e_.staves.empty() || e_.measures.empty()) return std::move(out_);
    for (const Staff& staff : e_.staves) {
      nearest_.push_back(nearest_.back() + staff.height + kStaffGap);
    }
    readNames();
    findSlurSides();
    findLastSyllables();
    const double full = width_;
    const auto room = [&](double indent) {
      return full > 0 ? std::max(full - indent, 10.0) : 0;
    };
    const auto plans = planSystems(e_, options_.fileBreaks,
                                   room(firstIndent_), room(indent_));
    // Where there is no room for the signs and names, a system is wider.
    for (size_t i = 0; i < plans.size(); ++i) {
      const double end = (i == 0 ? firstIndent_ : indent_) + plans[i].end;
      if (end > out_.width + 1e-6) out_.width = end;
    }
    const auto items = itemsBySystem(plans);
    const double head = options_.title ? drawTitle() : 0;
    if (page_) {
      drawPages(plans, items, head);
      return std::move(out_);
    }
    double y = head;
    System before;
    for (size_t i = 0; i < plans.size(); ++i) {
      System s = drawSystem(plans[i], items[i]);
      y += i == 0 ? -std::min(s.top, 0.0) : distance(before, s, i);
      place(s, plans[i], y);
      before = std::move(s);
    }
    out_.height = out_.systems.back().bottom + 1;
    if (full <= 0) holdSigns();
    return std::move(out_);
  }

 private:
  struct System {
    std::vector<Canvas> canvases;  // By staff.
    std::vector<double> staffY;    // From the first staff's top line.
    double top = 0;                // The highest point.
  };

  struct Name {
    std::vector<std::pair<std::string, double>> lines;  // With their widths.
    double width = 0;                                   // Of the widest.
  };

  /// What of the engraving each system has a part in, by index.
  struct Items {
    std::vector<int> ties, slurs, slides, trills, tremolos, tuplets, techniques, spread;
    std::vector<int> crossBeams, directions, spans, endings;
  };

  /// From the top line of one system to that of the next, the i-th.
  double distance(const System& before, const System& s, size_t i) const {
    return std::max(
        before.staffY.back() + e_.staves.back().height + kSystemGap,
        before.staffY.back() +
            before.canvases.back().sky.distanceTo(
                s.canvases[0].sky, i == 1 ? firstIndent_ - indent_ : 0) +
            kSystemClearance);
  }

  /// How far a system reaches below its first staff's top line.
  double depthOf(const System& s) const {
    double out = s.staffY.back() + e_.staves.back().height;
    for (size_t i = 0; i < s.canvases.size(); ++i) {
      out = std::max(out, s.staffY[i] + s.canvases[i].sky.bottom());
    }
    return out;
  }

  // ---- Pages ----------------------------------------------------------------

  static constexpr double kMostPage = 1e4;

  static PageSize sane(const PageSize& p) {
    const auto within = [](double x, double least, double most) {
      return x >= least ? std::min(x, most) : least;  // Not a number, too.
    };
    PageSize out;
    out.width = within(p.width, 20, kMostPage);
    out.height = within(p.height, 20, kMostPage);
    out.left = within(p.left, 0, out.width / 2 - 5);
    out.right = within(p.right, 0, out.width / 2 - 5);
    out.top = within(p.top, 0, out.height / 2 - 5);
    out.bottom = within(p.bottom, 0, out.height / 2 - 5);
    return out;
  }

  /// `head` is how high the title is.
  void drawPages(const std::vector<SystemPlan>& plans,
                 const std::vector<Items>& items, double head) {
    struct Placed {
      System system;
      size_t index;
      double y;
    };
    std::vector<Placed> page;
    const auto finish = [&](bool isLast) {
      const double top = page_->height * static_cast<double>(out_.pages.size());
      const double low = page_->height - page_->bottom;
      out_.pages.push_back({top, static_cast<int>(out_.systems.size())});
      // The systems of a page that is full reach down to its end.
      const double slack = low - page.back().y - depthOf(page.back().system);
      const double gap =
          isLast || page.size() < 2
              ? 0
              : std::clamp(slack / static_cast<double>(page.size() - 1), 0.0,
                           kMostStretch);
      for (size_t i = 0; i < page.size(); ++i) {
        place(page[i].system, plans[page[i].index],
              top + page[i].y + gap * static_cast<double>(i));
      }
      if (options_.pageNumbers) {
        const auto number = std::to_string(out_.pages.size());
        const double width =
            measure_(number, TextStyle::pageNumber, kPageNumberSize);
        out_.texts.push_back(
            {number, left_ + (width_ - width) / 2,
             top + page_->height -
                 std::max(page_->bottom / 2 - 0.35 * kPageNumberSize, 1.0),
             width, kPageNumberSize, TextStyle::pageNumber, kNoNote});
      }
      page.clear();
    };
    for (TextItem& t : out_.texts) t.y += page_->top;
    for (size_t i = 0; i < plans.size(); ++i) {
      System s = drawSystem(plans[i], items[i]);
      double y = page_->top + (i == 0 ? head : 0) - std::min(s.top, 0.0);
      highest_ = std::max(highest_, y + depthOf(s) - page_->top);
      if (!page.empty()) {
        const double under = page.back().y + distance(page.back().system, s, i);
        const bool turns =
            options_.fileBreaks && e_.measures[plans[i].first].turnsBefore;
        if (turns || under + depthOf(s) > page_->height - page_->bottom) {
          finish(false);
        } else {
          y = under;
        }
      }
      page.push_back({std::move(s), i, y});
    }
    finish(true);
    out_.width = page_->width;
    out_.height = page_->height * static_cast<double>(out_.pages.size());
  }

  // ---- The clefs and keys that hold -----------------------------------------

  /// A clef or key as written, or both, from the start of the staff lines.
  struct Written {
    double from, to;
    const ClefSign* clef;
    std::optional<int> key;
  };

  void holdSigns() {
    const SystemBox& system = out_.systems[0];
    for (size_t i = 0; i < written_.size(); ++i) {
      auto& list = written_[i];
      std::stable_sort(list.begin(), list.end(),
                       [](const auto& a, const auto& b) { return a.from < b.from; });
      // What does not change is that of the one before.
      const ClefSign* clef = nullptr;
      int key = 0;
      for (const Written& w : list) {
        if (w.clef) clef = w.clef;
        if (w.key) key = *w.key;
        if (!clef) continue;
        HeldSigns held{static_cast<int>(i), system.x + w.from, system.x + w.to, 0,
                       out_.heldGlyphs.size()};
        Canvas c(0);
        double x = kHeldMargin;
        if (clef->glyph) {
          glyph(c, *clef->glyph, x, clef->y);
          x += clef->glyph->advance + kSignGap;
        }
        if (key && !clef->percussion) {
          drawKey(c, *clef, 0, key, x);
          x += keySigns(0, key).width() + kHeldMargin;
        }
        held.width = x;
        for (GlyphItem g : c.items.glyphs) {
          g.y += system.staves[i].y;
          out_.heldGlyphs.push_back(g);
        }
        out_.held.push_back(held);
      }
    }
  }

  void write(int staff, double from, double to, const ClefSign* clef,
             std::optional<int> key) {
    if (width_ > 0 || e_.staves[static_cast<size_t>(staff)].isTab) return;
    written_[static_cast<size_t>(staff)].push_back({from, to, clef, key});
  }

  std::vector<Items> itemsBySystem(const std::vector<SystemPlan>& plans) const {
    std::vector<size_t> systemOf(e_.measures.size());
    for (size_t i = 0; i < plans.size(); ++i) {
      std::fill(systemOf.begin() + static_cast<std::ptrdiff_t>(plans[i].first),
                systemOf.begin() + static_cast<std::ptrdiff_t>(plans[i].last), i);
    }
    std::vector<Items> out(plans.size());
    const auto put = [&](std::vector<int> Items::*list, size_t index,
                         size_t from, size_t to) {
      for (size_t i = systemOf[from]; i <= systemOf[to]; ++i) {
        (out[i].*list).push_back(static_cast<int>(index));
      }
    };
    const auto measureOf = [&](int chord) { return e_.chords[chord].measure; };
    const auto putPairs = [&](std::vector<int> Items::*list, const auto& all) {
      for (size_t i = 0; i < all.size(); ++i) {
        put(list, i, measureOf(all[i].from), measureOf(all[i].to));
      }
    };
    putPairs(&Items::ties, e_.ties);
    putPairs(&Items::slurs, e_.slurs);
    putPairs(&Items::slides, e_.slides);
    putPairs(&Items::trills, e_.trills);
    putPairs(&Items::tremolos, e_.tremolos);
    putPairs(&Items::tuplets, e_.tuplets);
    putPairs(&Items::techniques, e_.techniques);
    for (size_t i = 0; i < e_.spread.size(); ++i) {
      const size_t m = measureOf(e_.spread[i].first);
      put(&Items::spread, i, m, m);
    }
    for (size_t i = 0; i < e_.crossBeams.size(); ++i) {
      const size_t m = measureOf(e_.crossBeams[i].chords[0]);
      put(&Items::crossBeams, i, m, m);
    }
    for (size_t i = 0; i < e_.directions.size(); ++i) {
      put(&Items::directions, i, e_.directions[i].measure,
          e_.directions[i].measure);
    }
    for (size_t i = 0; i < e_.spans.size(); ++i) {
      put(&Items::spans, i, e_.spans[i].fromMeasure, e_.spans[i].toMeasure);
    }
    for (size_t i = 0; i < e_.endings.size(); ++i) {
      put(&Items::endings, i, e_.endings[i].from, e_.endings[i].to);
    }
    return out;
  }

  // ---- Names, title ---------------------------------------------------------

  void readNames() {
    names_.assign(e_.parts.size(), {});
    shortNames_ = names_;
    const bool several = e_.parts.size() > 1;
    const bool grand = e_.staves.size() > e_.parts.size();
    double bracket = several ? 1.5 : grand ? 1.2 : 0;
    for (const Group& g : e_.groups) {
      if (g.symbol != Group::none) {
        bracket = std::max(bracket, 1.5 + kGroupPitch * levelOf(g));
      }
    }
    brackets_ = bracket;
    firstIndent_ = indent_ = bracket;
    if (!options_.partNames || !several) return;

    const double limit =
        width_ > 0 ? std::min(width_ * 0.2, 16.0) : 16;
    // All are short where one has to be, not some of them.
    const bool shorten =
        std::any_of(e_.parts.begin(), e_.parts.end(), [&](const auto& p) {
          const Part& part = s_.parts[p.part];
          return part.namePrinted && !part.abbreviation.empty() &&
                 fitted(part.name, std::numeric_limits<double>::max()).width > limit;
        });
    double widest = 0, widestShort = 0;
    for (size_t i = 0; i < e_.parts.size(); ++i) {
      const Part& part = s_.parts[e_.parts[i].part];
      const std::string& brief = part.abbreviation;
      if (part.namePrinted) {
        names_[i] = fitted(shorten && !brief.empty() ? brief : part.name, limit);
      }
      if (part.abbreviationPrinted) shortNames_[i] = fitted(brief, limit * 0.75);
      widest = std::max(widest, names_[i].width);
      widestShort = std::max(widestShort, shortNames_[i].width);
    }
    if (widest > 0) firstIndent_ += widest + 0.8;
    if (widestShort > 0) indent_ += widestShort + 0.8;
    readGroupNames(limit * 0.75);
  }

  double nameWidth(const std::string& s) const {
    return s.empty() ? 0 : measure_(s, TextStyle::partName, kNameSize);
  }

  /// As much of each line of a name as is no wider than `limit`.
  Name fitted(std::string text, double limit) const {
    if (text.size() > 200) {
      text.resize(200);
      dropLast(text);
    }
    Name name;
    for (size_t from = 0; from <= text.size();) {
      const size_t end = std::min(text.find('\n', from), text.size());
      std::string line(trim(std::string_view(text).substr(from, end - from)));
      from = end + 1;
      double width = nameWidth(line);
      for (; width > limit; width = nameWidth(line)) dropLast(line);
      if (line.empty()) continue;
      name.width = std::max(name.width, width);
      name.lines.push_back({std::move(line), width});
    }
    return name;
  }

  /// Its lines end at `right`, as many above `middle` as below.
  void drawName(const Name& name, double right, double middle) {
    const double height = 1.2 * kNameSize;
    double y = middle + 0.35 * kNameSize -
               height * (static_cast<double>(name.lines.size()) - 1) / 2;
    for (const auto& [line, width] : name.lines) {
      out_.texts.push_back({line, right - width, y, width, kNameSize,
                            TextStyle::partName, kNoNote});
      y += height;
    }
  }

  /// The names of groups stand before those of their parts.
  void readGroupNames(double limit) {
    double widest = 0, widestShort = 0;
    for (const Group& g : e_.groups) {
      Name full = fitted(g.name, limit), brief = fitted(g.abbreviation, limit);
      widest = std::max(widest, full.width);
      widestShort = std::max(widestShort, brief.width);
      groupNames_.push_back({std::move(full), std::move(brief)});
    }
    groupNamesAt_ = {firstIndent_, indent_};
    if (widest > 0) firstIndent_ += widest + 0.8;
    if (widestShort > 0) indent_ += widestShort + 0.8;
  }

  /// How far out a group's sign stands: beyond the braces of its parts.
  int levelOf(const Group& g) const {
    const bool braced = std::any_of(
        e_.parts.begin(), e_.parts.end(), [&](const PartStaves& p) {
          return p.first < p.last && p.first <= g.last && g.first <= p.last;
        });
    return g.level + (braced ? 1 : 0);
  }

  double drawTitle() {
    const std::string title = s_.title(),
                      composer = options_.composer ? s_.composer() : "";
    const double full = out_.width;
    // An endless system is seen from its start.
    const bool endless = width_ <= 0;
    double y = 0;
    if (!title.empty()) {
      double size = std::clamp(options_.titleSize, 0.5, 40.0);
      double width = measure_(title, TextStyle::title, size);
      if (width > full) {
        size *= full / width;
        width = full;
      }
      y += size;
      out_.texts.push_back({title, left_ + (endless ? 0 : (full - width) / 2), y,
                            width, size, TextStyle::title, kNoNote});
      y += 0.4 * size;
    }
    if (!composer.empty()) {
      const double size = 2.2;
      const double width = measure_(composer, TextStyle::composer, size);
      y += size;
      out_.texts.push_back(
          {composer, left_ + (endless ? 0 : std::max(0.0, full - width)), y,
           width, size, TextStyle::composer, kNoNote});
      y += 0.4 * size;
    }
    return y > 0 ? y + 1 : 0;
  }

  // ---- Small things ---------------------------------------------------------

  static void glyph(Canvas& c, const Glyph& g, double x, double y,
                    double scale = 1, NoteId note = kNoNote,
                    bool solid = true) {
    c.items.glyphs.push_back({g.code, x, y, scale, note});
    if (solid) {
      c.sky.add(x + g.left * scale, x + g.right * scale, y + g.top * scale,
                y + g.bottom * scale);
    }
  }

  static void line(Canvas& c, double x1, double y1, double x2, double y2,
                   double width, NoteId note = kNoNote, double dash = 0) {
    c.items.lines.push_back({x1, y1, x2, y2, width, dash, note});
  }

  /// `x` is the left end, `width` as measured.
  static void text(Canvas& c, std::string s, double x, double y, double width,
                   double size, TextStyle style, NoteId note = kNoNote) {
    c.sky.add(x, x + width, y - kAscent * size, y + kDescent * size);
    c.items.texts.push_back({std::move(s), x, y, width, size, style, note});
  }

  int topLine(int staff) const {
    if (e_.staves[staff].isTab) return 0;
    const int lines = e_.staves[staff].lines;
    return lines == 1 ? 4 : 8 - 2 * (lines - 1);
  }
  int bottomLine(int staff) const {
    const Staff& s = e_.staves[staff];
    if (s.isTab) return (s.lines - 1) * kStringSteps;
    return s.lines == 1 ? 4 : 8;
  }
  /// Where bar lines start and end: past the line where there is only one.
  int barTop(int staff) const {
    return e_.staves[staff].lines == 1 ? 2 : topLine(staff);
  }
  int barBottom(int staff) const {
    return e_.staves[staff].lines == 1 ? 6 : bottomLine(staff);
  }

  /// A slur is over the notes when any stem under it points down, wherever it
  /// is broken.
  void findSlurSides() {
    for (Curve& t : e_.slurs) {
      const Chord& from = e_.chords[t.from];
      const Chord& to = e_.chords[t.to];
      if (t.side != 0) continue;
      if (from.staff != to.staff) {
        t.side = from.staff < to.staff ? 1 : -1;
        continue;
      }
      if (from.crossBeam < 0 && (from.shared || from.onTab)) {
        t.side = from.direction;
        continue;
      }
      t.side = -1;
      for (size_t m = from.measure; m <= to.measure && t.side < 0; ++m) {
        for (const int i : e_.columns[from.staff][m]) {
          const Chord& c = e_.chords[i];
          if (c.direction < 0 && isUnder(c, from, to)) t.side = 1;
        }
      }
    }
  }

  static bool isUnder(const Chord& c, const Chord& from, const Chord& to) {
    return !c.isRest &&
           (c.measure != from.measure || c.onset >= from.onset) &&
           (c.measure != to.measure || c.onset <= to.onset);
  }

  void findLastSyllables() {
    for (const Chord& c : e_.chords) {
      for (const Syllable& s : c.lyrics) {
        if (s.text.empty() && !s.ends) continue;
        const std::pair place{c.measure, c.onset};
        const std::tuple verse{c.staff, s.above, s.verse};
        verses_[verse].emplace(place, s.ends);
        if (s.ends) continue;
        auto& last = lastSyllable_[verse];
        last = std::max(last, place);
      }
    }
  }

  // ---- A system -------------------------------------------------------------

  System drawSystem(const SystemPlan& plan, const Items& items) {
    end_ = plan.end;
    System s;
    for (size_t i = 0; i < e_.staves.size(); ++i) {
      s.canvases.emplace_back(e_.staves[i].height);
      drawStaff(s.canvases[i], plan, static_cast<int>(i));
    }
    for (size_t i = 0; i < e_.staves.size(); ++i) {
      for (size_t m = plan.first; m < plan.last; ++m) {
        placeChords(plan, static_cast<int>(i), m);
      }
    }
    std::vector<Edge> edges(items.crossBeams.size());
    for (size_t k = 0; k < edges.size(); ++k) {
      startCrossBeam(s, e_.crossBeams[items.crossBeams[k]], edges[k]);
    }
    for (size_t i = 0; i < e_.staves.size(); ++i) {
      for (size_t m = plan.first; m < plan.last; ++m) {
        drawWholeMeasure(s.canvases[i], plan, static_cast<int>(i), m);
      }
      if (e_.staves[i].isTab) {
        drawStrings(s.canvases[i], plan, static_cast<int>(i));
      }
      for (size_t m = plan.first; m < plan.last; ++m) {
        for (const int c : e_.chordsOn[i][m]) drawBeams(s.canvases[i], c);
        for (const int c : e_.chordsOn[i][m]) drawChord(s.canvases[i], plan, c);
      }
    }
    drawJoins(s, plan, items);
    for (const int i : items.tuplets) drawTuplet(s, plan, e_.tuplets[i]);
    drawSlurs(s, plan, items);
    for (const int i : items.techniques) {
      drawTechnique(s, plan, e_.techniques[i]);
    }
    for (size_t i = 0; i < e_.staves.size(); ++i) {
      drawOuterMarks(s.canvases[i], plan, static_cast<int>(i));
    }
    for (const int i : items.trills) drawTrill(s, plan, e_.trills[i]);
    for (size_t i = 0; i < e_.staves.size(); ++i) {
      for (const bool above : {false, true}) {
        drawLyrics(s.canvases[i], plan, static_cast<int>(i), above);
      }
    }
    // Near the staff, under what spans measures.
    if (options_.measureNumbers == MeasureNumbers::ofMeasures) {
      for (size_t m = plan.first + 1; m < plan.last; ++m) {
        // But for those within a long rest.
        if (e_.measures[m].run > 0 && !e_.measures[m].startsRun) continue;
        drawMeasureNumber(s.canvases[0], m, plan.leftOf(m));
      }
    }
    drawDirections(s, plan, items);
    if (options_.measureNumbers != MeasureNumbers::none && plan.first > 0) {
      drawMeasureNumber(s.canvases[0], plan.first, 0);
    }

    s.staffY.push_back(0);
    for (size_t i = 1; i < s.canvases.size(); ++i) {
      const double needed =
          s.canvases[i - 1].sky.distanceTo(s.canvases[i].sky) + kClearance;
      s.staffY.push_back(s.staffY.back() +
                         std::max(e_.staves[i - 1].height + kStaffGap, needed));
    }
    for (size_t k = 0; k < edges.size(); ++k) {
      endCrossBeam(s, e_.crossBeams[items.crossBeams[k]], edges[k]);
    }
    drawJoins(s, plan, items);
    drawSlurs(s, plan, items);
    for (const int i : items.spread) {
      const auto& [a, b] = e_.spread[i];
      const Chord& owner = e_.chords[a];
      const Chord& other = e_.chords[b];
      if (owner.onTab || other.onTab) continue;
      const double apart = s.staffY[other.staff] - s.staffY[owner.staff];
      const double x = stemX(owner);
      const bool up = owner.direction > 0;
      line(s.canvases[owner.staff], x,
           (up ? owner.bottom() : owner.top()) * 0.5, x,
           apart + (up ? other.bottom() : other.top()) * 0.5, stemThickness,
           owner.notes[0]);
    }
    for (size_t i = 0; i < s.canvases.size(); ++i) {
      s.top = std::min(s.top, s.staffY[i] + s.canvases[i].sky.top());
    }
    return s;
  }

  /// The ties, slides and tremolos on one staff, or once the staves are placed,
  /// those from one to another.
  void drawJoins(System& s, const SystemPlan& plan, const Items& items) {
    const auto isNow = [&](const auto& t) {
      return (e_.chords[t.from].staff != e_.chords[t.to].staff) ==
             !s.staffY.empty();
    };
    for (const int i : items.ties) {
      if (isNow(e_.ties[i])) drawTie(s, plan, e_.ties[i]);
    }
    for (const int i : items.slides) {
      if (isNow(e_.slides[i])) drawSlide(s, plan, e_.slides[i]);
    }
    for (const int i : items.tremolos) {
      if (isNow(e_.tremolos[i])) drawTremolo(s, plan, e_.tremolos[i]);
    }
  }

  /// The slurs, in the same two steps. One that starts or ends at a stem waits
  /// for the stem.
  void drawSlurs(System& s, const SystemPlan& plan, const Items& items) {
    const bool placed = !s.staffY.empty();
    for (const int i : items.slurs) {
      const Curve& t = e_.slurs[i];
      const Chord& from = e_.chords[t.from];
      const Chord& to = e_.chords[t.to];
      const auto waits = [&](const Chord& c) {
        return c.stemLater && c.direction == t.side;
      };
      const bool later = from.staff != to.staff || waits(from) || waits(to);
      if (later == placed) {
        drawSlur(s.canvases[from.staff], s.staffY, plan, t);
      } else if (later && from.staff != to.staff) {
        // Room for about what it will take outside the staves.
        Canvas rough(e_.staves[from.staff].height);
        drawSlur(rough, nearest_, plan, t);
        const int outer = t.side > 0 ? std::min(from.staff, to.staff)
                                     : std::max(from.staff, to.staff);
        s.canvases[outer].sky.addOutside(
            rough.sky, -apart(nearest_, from.staff, outer), t.side < 0);
      }
    }
  }

  /// Puts a drawn system on the page, with what ties its staves together.
  void place(System& s, const SystemPlan& plan, double y) {
    const double x = left_ + (plan.first == 0 ? firstIndent_ : indent_);
    const int index = static_cast<int>(out_.systems.size());
    SystemBox box;
    box.before = {out_.glyphs.size(), out_.lines.size(), out_.beams.size(),
                  out_.curves.size(), out_.texts.size(), out_.notes.size()};
    box.x = x;
    box.y = y;
    box.width = plan.end;
    box.height = s.staffY.back() + e_.staves.back().height;
    box.top = y + s.top;
    box.bottom = y + box.height;
    for (size_t i = 0; i < s.canvases.size(); ++i) {
      const double at = y + s.staffY[i];
      for (NoteBox& n : s.canvases[i].items.notes) n.system = index;
      append(out_, s.canvases[i].items, x, at);
      box.bottom =
          std::max(box.bottom, at + s.canvases[i].sky.bottom());
      box.staves.push_back(
          {e_.staves[i].part, e_.staves[i].number, at, e_.staves[i].height});
    }
    for (size_t m = plan.first; m < plan.last; ++m) {
      const double left = plan.leftOf(m), right = plan.barOf(m);
      auto moments = plan.momentsOf(m);
      for (Moment& moment : moments) moment.x += x;
      box.measures.push_back(
          {static_cast<int>(m), x + left, right - left, std::move(moments)});
    }

    joinStaves(s, plan, x, y);
    drawGroups(s, plan, x, y);
    out_.systems.push_back(std::move(box));
  }

  /// The bar lines between staves, and the brackets, braces and names before
  /// them.
  void joinStaves(const System& s, const SystemPlan& plan, double x, double y) {
    const auto top = [&](size_t i) {
      return y + s.staffY[i] + barTop(static_cast<int>(i)) * 0.5;
    };
    const auto bottom = [&](size_t i) {
      return y + s.staffY[i] + barBottom(static_cast<int>(i)) * 0.5;
    };
    // Bar lines go on through the staves of a part, and through others as the
    // groups say. Without groups, through all but singers'.
    const auto joined = [&](size_t i) {
      return std::any_of(e_.groups.begin(), e_.groups.end(),
                         [&](const Group& g) {
                           return g.joinsBars && g.first <= i && i < g.last;
                         });
    };
    const bool sung =
        std::any_of(e_.staves.begin(), e_.staves.end(),
                    [](const Staff& staff) { return staff.hasLyrics; });
    for (size_t i = 0; i + 1 < e_.staves.size(); ++i) {
      if (e_.staves[i].part != e_.staves[i + 1].part &&
          (e_.hasGroups ? !joined(i) : sung)) {
        continue;
      }
      for (size_t m = plan.first; m < plan.last; ++m) {
        drawBarline(out_, plan.bars[m - plan.first], x + plan.barOf(m),
                    bottom(i), top(i + 1), false);
      }
      for (size_t m = plan.first; m < plan.last; ++m) {
        if (const auto& repeat = plan.openingOf(m).repeat) {
          drawBarline(out_, Barline::repeatStart, x + plan.leftOf(m) + *repeat,
                      bottom(i), top(i + 1), false);
        }
      }
    }

    const size_t last = e_.staves.size() - 1;
    if (last > 0) {
      for (size_t m = plan.first; m < plan.last; ++m) {
        if (!plan.opens(m)) continue;
        const double at = x + plan.leftOf(m) + thinBarlineThickness / 2;
        out_.lines.push_back(
            {at, top(0), at, bottom(last), thinBarlineThickness, 0, kNoNote});
      }
    }
    // Brackets are around runs of parts with a staff each.
    const auto& parts = e_.parts;
    const auto isAlone = [&](size_t i) { return parts[i].first == parts[i].last; };
    for (size_t i = 0; i < parts.size() && !e_.hasGroups;) {
      size_t end = i;
      while (end + 1 < parts.size() && isAlone(i) && isAlone(end + 1)) ++end;
      if (end > i) {
        drawBracket(x - 0.9, top(parts[i].first) - 0.25,
                    bottom(parts[end].last) + 0.25);
      }
      i = end + 1;
    }
    for (size_t i = 0; i < parts.size(); ++i) {
      const double from = top(parts[i].first), to = bottom(parts[i].last);
      if (!isAlone(i)) drawBrace(x - 0.3, from, to);
      drawName((plan.first == 0 ? names_ : shortNames_)[i], x - brackets_ - 0.8,
               (from + to) / 2);
    }
  }

  void drawGroups(const System& s, const SystemPlan& plan, double x, double y) {
    const bool isFirst = plan.first == 0;
    for (size_t i = 0; i < e_.groups.size(); ++i) {
      const Group& g = e_.groups[i];
      const double top =
          y + s.staffY[g.first] + barTop(static_cast<int>(g.first)) * 0.5;
      const double bottom =
          y + s.staffY[g.last] + barBottom(static_cast<int>(g.last)) * 0.5;
      const double at = x - 0.9 - kGroupPitch * levelOf(g);
      switch (g.symbol) {
        case Group::none: break;
        case Group::bracket: drawBracket(at, top - 0.25, bottom + 0.25); break;
        case Group::brace: drawBrace(at + 0.6, top, bottom); break;
        case Group::line:
        case Group::square:
          out_.lines.push_back(
              {at, top, at, bottom, subBracketThickness, 0, kNoNote});
          for (const double end : {top, bottom}) {
            if (g.symbol == Group::line) break;
            out_.lines.push_back({at - subBracketThickness / 2, end, at + 0.6,
                                  end, subBracketThickness, 0, kNoNote});
          }
          break;
      }
      if (groupNames_.empty()) continue;
      const Name& name = isFirst ? groupNames_[i].first : groupNames_[i].second;
      const double right = isFirst ? groupNamesAt_.first : groupNamesAt_.second;
      drawName(name, x - right - 0.8, (top + bottom) / 2);
    }
  }

  void drawBrace(double right, double top, double bottom) {
    const double scale = (bottom - top) / 4;
    out_.glyphs.push_back({glyphs::brace.code,
                           right - glyphs::brace.right * scale, bottom, scale,
                           kNoNote});
  }

  void drawBracket(double x, double top, double bottom) {
    // Into the tips a little, or a hairline shows between them.
    out_.lines.push_back(
        {x, top - 0.05, x, bottom + 0.05, bracketThickness, 0, kNoNote});
    const double edge = x - bracketThickness / 2;
    out_.glyphs.push_back({glyphs::bracketTop.code, edge, top, 1, kNoNote});
    out_.glyphs.push_back(
        {glyphs::bracketBottom.code, edge, bottom, 1, kNoNote});
  }

  /// The staff lines, the signs at its start and its bar lines.
  void drawStaff(Canvas& c, const SystemPlan& plan, int staff) {
    const int top = topLine(staff), bottom = bottomLine(staff);
    if (!e_.staves[staff].isTab) {
      const auto blanks = blanksOf(plan);
      for (int step = top; step <= bottom; step += 2) {
        staffLine(c, step * 0.5, plan.end, blanks);
      }
    }

    const auto& clefs = e_.clefs[staff];
    const auto& times = e_.times[staff];
    const double middle = e_.staves[staff].height / 2;
    const double barFrom = barTop(staff) * 0.5, barTo = barBottom(staff) * 0.5;
    for (size_t m = plan.first; m < plan.last; ++m) {
      if (!plan.opens(m)) continue;
      const SignPlan& signs = plan.openingOf(m);
      const double left = plan.leftOf(m);
      const ClefSign& clef = e_.clefAt(staff, m, Rational(0));
      if (clef.glyph) glyph(c, *clef.glyph, left + kSignMargin, clef.y);
      const int key = e_.keys[staff][m];
      drawKey(c, clef, 0, key, left + signs.key);
      write(staff, left,
            left + signs.key + (key ? keySigns(0, key).width() : 0), &clef, key);
      if (m == 0 || !sameTime(times[m - 1], times[m])) {
        drawTime(c, times[m], left + signs.time, middle);
      }
      if (signs.repeat) {
        drawBarline(c.items, Barline::repeatStart, left + *signs.repeat, barFrom,
                    barTo, true);
      }
    }

    for (const ClefChange& change : clefs) {
      if (!change.clef.glyph) continue;
      const double width = change.clef.glyph->advance * kClefChange + kClefChangeGap;
      double at;
      if (change.at.isZero()) {
        if (change.measure <= plan.first || change.measure > plan.last ||
            plan.isApart(change.measure)) {
          continue;
        }
        at = plan.barOf(change.measure - 1) - width;
      } else {
        if (change.measure < plan.first || change.measure >= plan.last) {
          continue;
        }
        at = beforeColumn(plan, staff, change) - width;
      }
      glyph(c, *change.clef.glyph, at, change.clef.y, kClefChange);
      write(staff, at, at + width, &change.clef, std::nullopt);
    }

    for (size_t m = plan.first; m < plan.last; ++m) {
      const Barline bar = plan.bars[m - plan.first];
      const double at = plan.barOf(m);
      drawBarline(c.items, bar, at, barFrom, barTo, true);
      if (m + 1 >= e_.measures.size() || plan.isApart(m + 1)) continue;
      const SignPlan& signs = plan.changes[m - plan.first];
      const int from = e_.keys[staff][m], to = e_.keys[staff][m + 1];
      if (from != to) {
        drawKey(c, e_.clefAt(staff, m + 1, Rational(0)), from, to,
                at + signs.key);
        write(staff, at + signs.key,
              at + signs.key + keySigns(from, to).width(), nullptr, to);
      }
      if (!sameTime(times[m], times[m + 1])) {
        drawTime(c, times[m + 1], at + signs.time, middle);
      }
    }
  }

  /// From where to where, in order of the first.
  using Gaps = std::vector<std::pair<double, double>>;

  /// A line of a staff, but for the gaps.
  static void staffLine(Canvas& c, double y, double end, const Gaps& gaps) {
    double x = 0;
    for (const auto& [left, right] : gaps) {
      if (left > x) line(c, x, y, left, y, staffLineThickness);
      x = std::max(x, right);
    }
    if (x < end) line(c, x, y, end, y, staffLineThickness);
  }

  /// The blank spaces between the measures of a system.
  static Gaps blanksOf(const SystemPlan& plan) {
    Gaps gaps;
    for (size_t m = plan.first + 1; m < plan.last; ++m) {
      if (!plan.isApart(m)) continue;
      const Barline bar = plan.bars[m - 1 - plan.first];
      gaps.push_back(
          {plan.barOf(m - 1) + barlineParts(bar).width, plan.leftOf(m)});
    }
    return gaps;
  }

  /// The lines of a tablature, which leave its frets free.
  void drawStrings(Canvas& c, const SystemPlan& plan, int staff) {
    std::map<int, Gaps> frets;
    for (size_t m = plan.first; m < plan.last; ++m) {
      for (const int i : e_.chordsOn[staff][m]) {
        const Chord& chord = e_.chords[i];
        if (chord.isRest) continue;
        for (const Head& h : chord.heads) {
          frets[h.step].push_back(
              {chord.x + h.x - 0.15, chord.x + chord.endOf(h) + 0.15});
        }
      }
    }
    const Gaps blanks = blanksOf(plan);
    for (int step = 0; step <= bottomLine(staff); step += kStringSteps) {
      Gaps& gaps = frets[step];
      gaps.insert(gaps.end(), blanks.begin(), blanks.end());
      std::sort(gaps.begin(), gaps.end());
      staffLine(c, step * 0.5, plan.end, gaps);
    }
  }

  /// Where the notes at the time of a clef change begin.
  double beforeColumn(const SystemPlan& plan, int staff,
                      const ClefChange& change) const {
    double left = 1e9;
    for (const int i : e_.columns[staff][change.measure]) {
      const Chord& c = e_.chords[i];
      if (c.fillsMeasure || c.onset < change.at) continue;
      left = std::min(left, plan.xOf(c.measure, c.onset) - c.before);
    }
    return std::min(left, plan.barOf(change.measure));
  }

  static void drawKey(Canvas& c, const ClefSign& clef, int from, int to, double x) {
    // On a treble staff, by step from the top line.
    static constexpr int kSharps[] = {0, 3, -1, 2, 5, 1, 4};
    static constexpr int kFlats[] = {4, 1, 5, 2, 6, 3, 7};
    const KeySigns signs = keySigns(from, to);
    if (!signs.count || clef.percussion) return;
    int shift = ((clef.topStep - 38) % 7 + 7) % 7;
    if (shift > 3) shift -= 7;
    // On a tenor staff the sharps would leave it.
    static constexpr int kTenorSharps[] = {7, 3, 6, 2, 5, 1, 4};
    const double pitch = signs.pitch();
    const int* steps = signs.flats   ? kFlats
                       : shift == -1 ? kTenorSharps
                                     : kSharps;
    for (int i = 0; i < signs.count; ++i) {
      const int step = steps[i % 7] + shift;
      glyph(c, *signs.glyph, x + i * pitch, step * 0.5);
    }
  }

  /// The digits of time signatures, around `middle`.
  static void drawDigits(Canvas& c, const std::string& s, double middle,
                         double y) {
    const double each = glyphs::timeSig4.advance;
    double at = middle - static_cast<double>(s.size()) * each / 2;
    for (const char d : s) {
      if (const Glyph* g = digitGlyph(d)) {
        glyph(c, *g, at + (each - g->advance) / 2, y);
      }
      at += each;
    }
  }

  static void drawTime(Canvas& c, const TimeSignature* t, double x,
                       double staffMiddle) {
    if (!t || t->groups.empty()) return;
    if (t->symbol == "common" || t->symbol == "cut") {
      glyph(c,
            t->symbol == "cut" ? glyphs::timeSigCutCommon
                               : glyphs::timeSigCommon,
            x, staffMiddle);
      return;
    }
    for (size_t i = 0; i < t->groups.size(); ++i) {
      if (i > 0) {
        glyph(c, glyphs::timeSigPlus, x + 0.2, staffMiddle);
        x += kPlusWidth;
      }
      const auto& g = t->groups[i];
      const double width = groupWidth(g);
      drawDigits(c, g.beats, x + width / 2, staffMiddle - 1);
      drawDigits(c, std::to_string(g.beatType), x + width / 2, staffMiddle + 1);
      x += width;
    }
  }

  static void drawBarline(Layout& out, Barline b, double x, double top,
                          double bottom, bool dots) {
    const BarlineParts parts = barlineParts(b);
    for (size_t i = 0; i < parts.strokeCount; ++i) {
      const auto& s = parts.strokes[i];
      const double middle = x + s.x + s.width / 2;
      out.lines.push_back({middle, top, middle, bottom, s.width, s.dash, kNoNote});
    }
    if (!dots) return;
    for (size_t i = 0; i < parts.dotCount; ++i) {
      for (const double y : {(top + bottom) / 2 - 0.5, (top + bottom) / 2 + 0.5}) {
        out.glyphs.push_back(
            {glyphs::repeatDot.code, x + parts.dots[i], y, 1, kNoNote});
      }
    }
  }

  // ---- Notes ----------------------------------------------------------------

  void placeChords(const SystemPlan& plan, int staff, size_t m) {
    for (const int i : e_.columns[staff][m]) {
      Chord& c = e_.chords[i];
      if (c.fillsMeasure) {
        const double left = plan.startOf(m) - kStartGap;
        c.x = (left + plan.barOf(m) - c.headWidth()) / 2;
        placeGraces(c.graces, plan.xOf(m, c.onset) - c.before);
        placeGraces(c.afterGraces,
                    plan.barOf(m) - 0.2 - gracesWidth(e_, c.afterGraces));
        continue;
      }
      const double column = plan.xOf(m, c.onset);
      c.x = column + c.shift;
      placeGraces(c.graces, column - c.before);
      placeGraces(c.afterGraces,
                  column + c.after - gracesWidth(e_, c.afterGraces) + kGraceGap);
    }
  }

  void placeGraces(const std::vector<int>& graces, double x) {
    for (const int g : graces) {
      Chord& grace = e_.chords[g];
      grace.x = x + grace.left;
      x = grace.x + grace.right + kGraceGap;
    }
  }

  /// Where a chord and its graces start and end.
  static double leftOf(const Chord& c) { return c.x - c.shift - c.before; }
  static double rightOf(const Chord& c) { return c.x - c.shift + c.after; }

  static double stemX(const Chord& c) {
    if (c.onTab) return c.x + c.headWidth() / 2;
    const Glyph& head = *c.heads.front().glyph;
    return c.x + (c.direction > 0
                      ? head.stemUpX * c.scale - stemThickness / 2
                      : head.stemDownX * c.scale + stemThickness / 2);
  }

  /// The head the stem runs to from the rest of the chord: the one its length
  /// is counted from.
  double nearHead(const Chord& c) const {
    if (c.onTab) {
      // Stems stand outside the strings.
      return c.direction > 0 ? -0.7 : e_.staves[c.staff].height + 0.7;
    }
    return (c.direction > 0 ? c.top() : c.bottom()) * 0.5;
  }

  /// Where the stem should end, `length` from its last head when it carries no
  /// more than two flags or beams.
  double stemEnd(const Chord& c, double length, int beams) const {
    if (c.onTab) length -= 1.1;
    const double y = nearHead(c) - c.direction * c.scale *
                                       (length + 0.75 * std::max(0, beams - 2));
    // Notes on ledger lines have stems to the middle line.
    if (c.isGrace || c.onTab) return y;
    return c.direction > 0 ? std::min(y, 2.0) : std::max(y, 2.0);
  }

  struct Stem {
    double x, head;
    int beams;
  };

  /// A line along the outer edge of a beam.
  struct Edge {
    double at = 0, slope = 0, x = 0;
    double operator()(double px) const { return at + slope * (px - x); }
  };

  /// Draws a group's beams, when `i` is its first chord, and sets the length
  /// of its stems.
  void drawBeams(Canvas& canvas, int i) {
    const Chord& leader = e_.chords[i];
    if (leader.beamGroup < 0 || leader.crossBeam >= 0) return;
    const auto& group = e_.beamGroups[leader.beamGroup];
    if (group.front() != i) return;
    const int up = leader.direction;  // 1 above the heads, -1 below.

    const auto stems = stemsOf(group);
    const Stem& first = stems.front();
    const Stem& last = stems.back();
    const double run = std::max(last.x - first.x, 0.1);

    // The beam leans with its outer notes, a little; it lies flat when one
    // between them stands out further.
    double rise = std::clamp((last.head - first.head) * 0.5, -1.0, 1.0);
    rise = std::clamp(rise, -run * 0.2, run * 0.2);
    for (size_t k = 1; k + 1 < stems.size(); ++k) {
      const double head = stems[k].head;
      if (up > 0 ? head <= std::min(first.head, last.head)
                 : head >= std::max(first.head, last.head)) {
        rise = 0;
      }
    }
    const double slope = rise / run;
    // As near the heads as leaves every stem long enough.
    double at = up > 0 ? 1e9 : -1e9;
    for (size_t k = 0; k < stems.size(); ++k) {
      const double y = stemEnd(e_.chords[group[k]], 3.1, stems[k].beams) -
                       slope * (stems[k].x - first.x);
      at = up > 0 ? std::min(at, y) : std::max(at, y);
    }
    const Edge edge{at, slope, first.x};
    for (size_t k = 0; k < group.size(); ++k) {
      e_.chords[group[k]].tip = edge(stems[k].x);
    }

    if (!leader.isGrace && !leader.onTab) {
      clearRests(group, up, levelsOf(stems), edge);
    }

    drawLevels(canvas, group, stems, edge, up);
    for (const Stem& s : stems) {
      const double y = edge(s.x);
      canvas.sky.add(s.x - 0.5, s.x + 0.5, std::min(y, s.head),
                     std::max(y, s.head));
    }
    const double y1 = edge(first.x), y2 = edge(last.x);
    canvas.sky.add(first.x, last.x, std::min(y1, y2), std::max(y1, y2));
  }

  /// Draws the beams of a group, from the outermost at `edge` inwards: down for
  /// 1, up for -1.
  void drawLevels(Canvas& canvas, const std::vector<int>& group,
                  const std::vector<Stem>& stems, const Edge& edge,
                  int inward) const {
    const double scale = e_.chords[group.front()].scale;
    const int most = levelsOf(stems);
    const double height = beamThickness * scale;
    const double step = (beamThickness + beamSpacing) * scale;
    const double half = stemThickness / 2;
    const auto beam = [&](int level, double x1, double x2, size_t owner) {
      const double inner = inward * (level * step + height / 2);
      canvas.items.beams.push_back({x1 - half, edge(x1) + inner, x2 + half,
                                    edge(x2) + inner, height,
                                    e_.chords[group[owner]].notes[0]});
    };
    // A beam that only one stem has.
    const auto stub = [&](int level, size_t k, bool left) {
      const double x = stems[k].x, reach = 1.1 * scale;
      beam(level, left ? x - reach : x, left ? x : x + reach, k);
    };
    for (int level = 0; level < most; ++level) {
      size_t open = stems.size();
      // Before the first stem nothing is open.
      const auto close = [&](size_t end) {
        if (open >= stems.size()) return;
        if (end > open) {
          beam(level, stems[open].x, stems[end].x, open);
        } else {
          // Towards the inside of the group.
          stub(level, open, open > 0 && open + 1 == stems.size());
        }
        open = stems.size();
      };
      for (size_t k = 0; k < stems.size(); ++k) {
        const BeamPart part =
            e_.chords[group[k]].beams[static_cast<size_t>(level)];
        if (level > 0 && stems[k].beams <= level) {
          close(k - 1);
          continue;
        }
        if (level > 0 && (part == BeamPart::hookLeft ||
                          part == BeamPart::hookRight ||
                          part == BeamPart::none)) {
          close(k - 1);
          stub(level, k, part == BeamPart::hookLeft ||
                             (part == BeamPart::none && k > 0));
          continue;
        }
        if (level > 0 && part == BeamPart::begin) close(k - 1);
        if (open >= stems.size()) open = k;
        if (level > 0 && part == BeamPart::end) close(k);
      }
      close(stems.size() - 1);
    }
  }

  // ---- Beams from staff to staff --------------------------------------------

  /// The part of a stem that is clear of the beams.
  static constexpr double kCrossStem = 2.5;

  std::vector<Stem> stemsOf(const std::vector<int>& group) const {
    std::vector<Stem> stems;
    stems.reserve(group.size());
    for (const int g : group) {
      const Chord& c = e_.chords[g];
      stems.push_back({stemX(c), nearHead(c),
                       std::min(c.flags, static_cast<int>(c.beams.size()))});
    }
    return stems;
  }

  /// How many beams the stem with the most has.
  static int levelsOf(const std::vector<Stem>& stems) {
    int most = 0;
    for (const Stem& s : stems) most = std::max(most, s.beams);
    return most;
  }

  /// How far the beams and strokes reach from the edge of the first.
  double depthOf(const CrossBeam& b, const std::vector<Stem>& stems) const {
    return ((levelsOf(stems) + b.strokes - 1) * (beamThickness + beamSpacing) +
            beamThickness) *
           e_.chords[b.chords[0]].scale;
  }

  /// Draws a beam over or under all its chords, which hangs on those of one
  /// staff. For one between the staves, makes the room.
  void startCrossBeam(System& s, const CrossBeam& b, Edge& edge) {
    const auto stems = stemsOf(b.chords);
    const Stem& first = stems.front();
    const Stem& last = stems.back();
    const int own = b.direction < 0 ? b.lower : b.upper;
    // Leans with its notes when both ends are on the staff it hangs on.
    const double run = std::max(last.x - first.x, 0.1);
    const Chord& left = e_.chords[b.chords.front()];
    const Chord& right = e_.chords[b.chords.back()];
    double rise = 0;
    if (left.staff == right.staff && (b.direction == 0 || left.staff == own)) {
      const double most = std::min(1.0, run * 0.2);
      rise = std::clamp((last.head - first.head) * 0.25, -most, most);
    }
    edge = {0, rise / run, first.x};
    const double depth = depthOf(b, stems);

    double upper = -1e9, lower = 1e9;  // Of the beams, on each staff.
    for (size_t k = 0; k < stems.size(); ++k) {
      Chord& c = e_.chords[b.chords[k]];
      const Stem& stem = stems[k];
      const double lean = edge(stem.x);
      const double length = kCrossStem * c.scale;
      c.stemLater = b.direction == 0 || c.staff != own;
      if (b.direction == 0) {
        if (c.staff == b.upper) {
          upper = std::max(upper, stem.head + length - lean);
        } else {
          lower = std::min(lower, stem.head - length - lean);
        }
      } else if (c.staff == own) {
        const double y = stem.head - b.direction * (length + depth) - lean;
        if (b.direction > 0) {
          lower = std::min(lower, y);
        } else {
          upper = std::max(upper, y);
        }
      }
    }
    const auto keep = [&](int staff, double y1, double y2) {
      s.canvases[staff].sky.add(first.x, last.x, std::min(y1, y2),
                                std::max(y1, y2));
    };
    const double lowest = std::max(edge(first.x), edge(last.x));
    const double highest = std::min(edge(first.x), edge(last.x));
    if (b.direction == 0) {
      edge.at = upper;
      keep(b.upper, upper + highest, upper + lowest + depth);
      keep(b.lower, lower + highest, lower + lowest);
    } else {
      edge.at = b.direction > 0 ? lower : upper;
    }
    for (const int g : b.chords) {
      Chord& c = e_.chords[g];
      // At its longest, for one that comes to its beam from another staff.
      c.tip = edge(stemX(c)) - (nearest_[c.staff] - nearest_[own]);
    }
    if (b.direction == 0) return;
    keep(own, edge.at + highest, edge.at + lowest);
    drawCrossLevels(s.canvases[own], b, stems, edge, b.direction);
  }

  void drawCrossLevels(Canvas& canvas, const CrossBeam& b,
                       const std::vector<Stem>& stems, const Edge& edge,
                       int inward) const {
    drawLevels(canvas, b.chords, stems, edge, inward);
    const int beams = levelsOf(stems);
    const double inset = std::min(0.5, (stems[1].x - stems[0].x) * 0.2);
    const double scale = e_.chords[b.chords[0]].scale;
    for (int k = 0; k < b.strokes; ++k) {
      const double x1 = stems.front().x + inset, x2 = stems.back().x - inset;
      const double in =
          inward * scale *
          ((beams + k) * (beamThickness + beamSpacing) + beamThickness / 2);
      canvas.items.beams.push_back({x1, edge(x1) + in, x2, edge(x2) + in,
                                    beamThickness * scale,
                                    e_.chords[b.chords[0]].notes[0]});
    }
  }

  /// Draws what of a beam waits for the staves to be placed.
  void endCrossBeam(System& s, const CrossBeam& b, Edge edge) {
    const int own = b.direction < 0 ? b.lower : b.upper;
    const auto stems = stemsOf(b.chords);
    const double depth = depthOf(b, stems);
    if (b.direction == 0) {
      double lowest = 1e9;
      for (size_t k = 0; k < stems.size(); ++k) {
        const Chord& c = e_.chords[b.chords[k]];
        if (c.staff == b.upper) continue;
        lowest = std::min(
            lowest, stems[k].head + apart(s.staffY, b.upper, c.staff) -
                        kCrossStem * c.scale - depth -
                        edge.slope * (stems[k].x - edge.x));
      }
      // Half way, unless something else is there.
      const double x1 = stems.front().x, x2 = stems.back().x;
      const double bottom = std::max(edge(x1), edge(x2)) + depth + 0.01;
      const double top = lowest + depth - edge.at +
                         std::min(edge(x1), edge(x2)) -
                         apart(s.staffY, b.upper, b.lower) - 0.01;
      const double staff = e_.staves[b.upper].height;
      if (lowest > edge.at &&
          s.canvases[b.upper].sky.bottom(x1, x2) <= std::max(bottom, staff) &&
          s.canvases[b.lower].sky.top(x1, x2) >= std::min(top, 0.0)) {
        edge.at = (edge.at + lowest) / 2;
      }
      drawCrossLevels(s.canvases[b.upper], b, stems, edge, 1);
    }
    for (const int g : b.chords) {
      Chord& c = e_.chords[g];
      if (!c.stemLater) continue;
      c.tip = edge(stemX(c)) - apart(s.staffY, own, c.staff);
      if (b.direction == 0 && c.staff == b.upper) {
        // To the last of its beams.
        const int more = std::max(c.flags - 1, 0);
        c.tip += c.flags == 0 ? depth
                           : (more * (beamThickness + beamSpacing) +
                              beamThickness) * c.scale;
      }
      drawStem(s.canvases[c.staff], c);
    }
  }

  /// How far staff `b` is below `a`: 0 until the staves are placed.
  static double apart(const std::vector<double>& staffY, int a, int b) {
    return staffY.empty() ? 0 : staffY[b] - staffY[a];
  }

  /// Moves the rests under a beam away from it, towards the heads.
  void clearRests(const std::vector<int>& group, int up, int levels,
                  const Edge& edge) {
    const Chord& first = e_.chords[group.front()];
    const Chord& last = e_.chords[group.back()];
    const double inner = levels * (beamThickness + beamSpacing);
    for (const int i : e_.columns[first.staff][first.measure]) {
      Chord& c = e_.chords[i];
      if (!c.isRest || c.layer != first.layer || c.fillsMeasure ||
          c.onset <= first.onset || c.onset >= last.onset) {
        continue;
      }
      const Glyph& g = *c.heads[0].glyph;
      const double beam = edge(c.x + c.headWidth() / 2) + up * inner;
      const auto touches = [&] {
        const double y = c.heads[0].step * 0.5;
        return up > 0 ? y + g.top < beam : y + g.bottom > beam;
      };
      while (touches()) c.heads[0].step += up * 2;
    }
  }

  void drawChord(Canvas& canvas, const SystemPlan& plan, int index) {
    Chord& c = e_.chords[index];
    if (c.isRest) {
      drawRest(canvas, c, plan);
      return;
    }
    if (c.onTab) {
      drawFrets(canvas, c);
    } else {
      drawHeads(canvas, c);
      drawRinging(canvas, c, plan);
    }
    if (c.arpeggio || c.hasBracket) drawArpeggio(canvas, c);
    drawSlides(canvas, c);
    if (c.hasStem && !c.stemLater) drawStem(canvas, c);
    drawStemlessTremolo(canvas, c);
    for (const Head& h : c.heads) drawBends(canvas, c, h);
    drawArticulations(canvas, c);
    if (c.breath) {
      glyph(canvas, *c.breath, rightOf(c) + 0.3, 0, 1, c.notes[0]);
    }
  }

  /// Ties to nothing, that end before the next chord or the bar line.
  void drawRinging(Canvas& canvas, const Chord& c,
                   const SystemPlan& plan) const {
    const double from = c.x + c.right - kRing + 0.1;
    std::optional<double> to;
    for (const Head& h : c.heads) {
      if (!h.letsRing) continue;
      if (!to) {
        const auto& column = e_.columns[c.staff][c.measure];
        const auto next = std::partition_point(
            column.begin(), column.end(),
            [&](int i) { return e_.chords[i].onset <= c.onset; });
        const double end = c.isGrace                ? from
                           : next == column.end() ? plan.barOf(c.measure)
                                                  : leftOf(e_.chords[*next]);
        to = std::clamp(end - 0.2, from + kRing - 0.2, from + 2);
      }
      const int side = tieSide(c, h);
      const double y = h.step * 0.5 - side * 0.55;
      curve(canvas, from, y, *to, y, side, 0.5, tieEndpointThickness,
            tieMidpointThickness, h.id);
    }
  }

  void drawHeads(Canvas& canvas, const Chord& c) const {
    drawLedgerLines(canvas, c);
    double right = 0;
    std::set<int> dots;
    for (const Head& h : c.heads) {
      const double y = h.step * 0.5;
      const double x = c.x + h.x;
      const double end = h.glyph->right * c.scale;
      if (h.shown) glyph(canvas, *h.glyph, x, y, c.scale, h.id);
      canvas.items.notes.push_back(
          {h.id, 0, x, y - 0.5 * c.scale, end, c.scale});
      right = std::max(right, h.x + end);
      if (h.around) {
        const Glyph& open = glyphs::noteheadParenthesisLeft;
        const Glyph& close = glyphs::noteheadParenthesisRight;
        glyph(canvas, open, x - open.right * c.scale, y, c.scale, h.id);
        glyph(canvas, close, x + end - close.left * c.scale, y, c.scale, h.id);
        right = std::max(right, h.x + end + open.right * c.scale);
      }
      if (!h.shown) continue;
      if (h.accidental) drawAccidental(canvas, c, h);
      if (c.dots) {
        // In the space above a line; the next one down where that is taken.
        int step = h.step % 2 == 0 ? h.step - 1 : h.step;
        if (dots.count(step)) step += 2;
        dots.insert(step);
      }
    }
    for (const int step : dots) {
      for (int d = 0; d < c.dots; ++d) {
        glyph(canvas, glyphs::augmentationDot,
              c.x + right + (0.3 + 0.65 * d) * c.scale, step * 0.5, c.scale,
              c.notes[0]);
      }
    }
  }

  /// The strokes of a chord too long to have a stem, where it would be.
  void drawStemlessTremolo(Canvas& canvas, const Chord& c) const {
    if (!c.tremolo || c.hasStem || c.fixedDirection) return;
    const Glyph& g = *tremoloGlyph(c.tremolo);
    const int up = c.direction;
    const double y = nearHead(c) - up * (c.onTab ? 0.4 : 1.0) * c.scale -
                     (up > 0 ? g.bottom : g.top) * c.scale;
    glyph(canvas, g, c.x + c.headWidth() / 2, y, c.scale, c.notes[0]);
  }

  static void drawFrets(Canvas& canvas, const Chord& c) {
    const double size = kFretSize * c.scale;
    const double half = kStringSteps * 0.25 * c.scale;
    for (const Head& h : c.heads) {
      const double x = c.x + h.x, y = h.step * 0.5;
      canvas.items.texts.push_back(
          {h.fret, x, y + 0.36 * size, h.width, size, TextStyle::fret, h.id});
      canvas.items.notes.push_back({h.id, 0, x, y - half, h.width, 2 * half});
      canvas.sky.add(x, x + h.width, y - half, y + half);
    }
  }

  /// Arrows up from a fret and back down.
  void drawBends(Canvas& canvas, const Chord& c, const Head& h) {
    if (h.bends.empty()) return;
    constexpr double kArrow = 0.6, kWidth = 0.13;
    const double y = h.step * 0.5;
    double x = c.x + c.endOf(h) + 0.2;
    const double reach = kBendWidth * static_cast<double>(h.bends.size());
    const double top = std::min(-1.4, canvas.sky.top(x, x + reach) - 0.4);
    // Let down first, it was up from the note before.
    double from = h.bends[0].kind == Bend::release ? top : y;
    for (const Bend& b : h.bends) {
      const bool up = b.kind != Bend::release;
      // One on top of another goes on from it, over its text.
      const double to = !up ? y : from < y ? from - kTechniqueSize - 0.6 : top;
      const double end = b.kind == Bend::before ? x : x + kBendWidth - 0.4;
      const Glyph& arrow =
          up ? glyphs::arrowheadBlackUp : glyphs::arrowheadBlackDown;
      // The line ends inside the arrow.
      const double tip = to + (up ? kArrow : -kArrow);
      if (b.kind == Bend::before) {
        line(canvas, x, from, x, tip, kWidth, h.id);
      } else if (std::abs(tip - from) > 0.5) {
        canvas.items.curves.push_back({x, from, x + (end - x) * 0.6, from, end,
                                       from + (tip - from) * 0.3, end, tip,
                                       kWidth, kWidth, h.id});
      }
      canvas.sky.add(x, end, std::min(from, to), std::max(from, to));
      glyph(canvas, arrow, end - (arrow.left + arrow.right) / 2 * kArrow,
            to - (up ? arrow.top : arrow.bottom) * kArrow, kArrow, h.id);
      const std::string by = up ? bendText(b.by) : "";
      if (!by.empty()) {
        const double width = measure_(by, TextStyle::fret, kTechniqueSize);
        text(canvas, by, end - width / 2, to - 0.5, width, kTechniqueSize,
             TextStyle::fret, h.id);
      }
      from = to;
      x = end;
    }
  }

  /// In whole tones, to a quarter.
  static std::string bendText(double semitones) {
    static constexpr const char* kParts[] = {"", "\u00bc", "\u00bd", "\u00be"};
    const int quarters = static_cast<int>(std::lround(semitones * 2));
    if (quarters == 4) return "Full";
    const int whole = quarters / 4;
    return (whole ? std::to_string(whole) : "") + kParts[quarters % 4];
  }

  /// A letter between two frets, above the staff.
  void drawTechnique(System& s, const SystemPlan& plan, const Technique& t) {
    if (!inSystem(plan, t.from)) return;
    const Chord& from = e_.chords[t.from];
    const Chord& to = e_.chords[t.to];
    const double x1 = from.x + from.headWidth() / 2;
    const double x2 =
        inSystem(plan, t.to) ? to.x + to.headWidth() / 2 : plan.end;
    const double width = measure_(t.text, TextStyle::fret, kTechniqueSize);
    placeText(s.canvases[from.staff], t.text, (x1 + x2 - width) / 2,
              kTechniqueSize, TextStyle::fret, false);
  }

  static void drawAccidental(Canvas& canvas, const Chord& c, const Head& h) {
    double x = c.x + h.accidentalX;
    const double y = h.step * 0.5;
    if (h.parens) {
      glyph(canvas, glyphs::accidentalParensLeft, x, y, c.scale, h.id);
      x += glyphs::accidentalParensLeft.advance * c.scale;
    }
    glyph(canvas, *h.accidental, x, y, c.scale, h.id);
    if (h.parens) {
      glyph(canvas, glyphs::accidentalParensRight,
            x + h.accidental->advance * c.scale, y, c.scale, h.id);
    }
  }

  /// What stands for the content of a measure: a rest where nothing is written,
  /// the sign for one like the last, or a long rest.
  void drawWholeMeasure(Canvas& c, const SystemPlan& plan, int staff,
                        size_t m) {
    const Staff& s = e_.staves[staff];
    const MeasureInfo& info = e_.measures[m];
    const double left = plan.startOf(m) - kStartGap;
    const double middleY = s.height / 2;
    if (info.run > 0) {
      if (info.startsRun) {
        drawLongRest(c, info.run, left + 1,
                     plan.barOf(m + static_cast<size_t>(info.run) - 1) - 1,
                     middleY);
      }
      return;
    }
    const auto centered = [&](const Glyph& g, double right, double y) {
      glyph(c, g, (left + right - g.right) / 2, y);
    };
    const auto& repeats = e_.repeats[staff];
    if (repeats[m] == 1) {
      centered(glyphs::repeat1Bar, plan.barOf(m), middleY);
    } else if (repeats[m] == 2 || (m > 0 && repeats[m - 1] == 4)) {
      const Glyph& g =
          repeats[m] == 2 ? glyphs::repeat2Bars : glyphs::repeat4Bars;
      if (m + 1 == plan.last) {
        // The other half is on the next system.
        centered(g, plan.barOf(m), middleY);
      } else {
        // On the middle bar line.
        glyph(c, g, plan.barOf(m) - g.right / 2, middleY);
      }
    } else if (e_.blank[staff][m] && !s.isSecond) {
      centered(glyphs::restWhole, plan.barOf(m), wholeRestY(staff));
    }
  }

  /// A thick line under the number of measures it stands for.
  void drawLongRest(Canvas& c, int count, double left, double right, double y) {
    line(c, left, y, right, y, 0.8);
    for (const double x : {left, right}) {
      line(c, x, y - 1, x, y + 1, thinBarlineThickness);
    }
    drawDigits(c, std::to_string(count), (left + right) / 2,
               c.sky.clear(left, right, -1, 1, 0.5, false));
  }

  /// It hangs from the line above the middle.
  double wholeRestY(int staff) const {
    if (e_.staves[staff].isTab) {
      return (e_.staves[staff].lines - 1) / 2 * kStringSteps * 0.5;
    }
    return std::max(1.0, topLine(staff) * 0.5);
  }

  void drawRest(Canvas& canvas, const Chord& c, const SystemPlan& plan) const {
    if (e_.measures[c.measure].run > 0) {
      // Part of a long one.
      const double left = plan.xOf(c.measure, Rational(0));
      canvas.items.notes.push_back(
          {c.notes[0], 0, left, e_.staves[c.staff].height / 2 - 1,
           std::max(0.01, (plan.barOf(c.measure) - left) * 0.9), 2});
      return;
    }
    const Glyph& g = *c.heads[0].glyph;
    const int step = c.heads[0].step;
    double y = step * 0.5;
    // A whole rest hangs from the line above.
    if (&g == &glyphs::restWhole) {
      if (step > 0 && !c.onTab) y = std::max(y - 1, topLine(c.staff) * 0.5);
    }
    canvas.items.notes.push_back({c.notes[0], 0, c.x + g.left,
                                  y + g.top * c.scale,
                                  (g.right - g.left) * c.scale,
                                  (g.bottom - g.top) * c.scale});
    if (e_.staves[c.staff].isSecond) return;
    glyph(canvas, g, c.x, y, c.scale, c.notes[0]);
    const double dotY = (step % 2 == 0 ? step - 1 : step) * 0.5;
    for (int d = 0; d < c.dots; ++d) {
      glyph(canvas, glyphs::augmentationDot, c.x + g.right + 0.3 + 0.65 * d,
            dotY, 1, c.notes[0]);
    }
    if (c.breath) {
      glyph(canvas, *c.breath, c.x + g.right + 0.6 + 0.65 * c.dots, 0, 1,
            c.notes[0]);
    }
  }

  void drawLedgerLines(Canvas& canvas, const Chord& c) const {
    if (e_.staves[c.staff].lines == 1) return;
    const auto draw = [&](int step, bool above) {
      double left = 1e9, right = -1e9;
      for (const Head& h : c.heads) {
        if (!h.shown || (above ? h.step > step : h.step < step)) continue;
        left = std::min(left, h.x);
        right = std::max(right, h.x + h.glyph->right * c.scale);
      }
      if (left > right) return;
      const double out = legerLineExtension * c.scale;
      line(canvas, c.x + left - out, step * 0.5, c.x + right + out, step * 0.5,
           legerLineThickness, c.notes[0]);
    };
    for (int s = topLine(c.staff) - 2; s >= c.top(); s -= 2) draw(s, true);
    for (int s = bottomLine(c.staff) + 2; s <= c.bottom(); s += 2) {
      draw(s, false);
    }
  }

  void drawStem(Canvas& canvas, Chord& c) {
    const int up = c.direction;
    const double x = stemX(c);
    const Head& root = up > 0 ? c.heads.back() : c.heads.front();
    const double joint = up > 0 ? root.glyph->stemUpY : root.glyph->stemDownY;
    const double from =
        c.onTab ? nearHead(c) : root.step * 0.5 + joint * c.scale;
    if (c.beamGroup < 0 && c.crossBeam < 0) {
      c.tip = stemEnd(c, 3.5, c.flags);
      if (c.flags > 0) {
        glyph(canvas, *flagGlyph(c.flags, up > 0), x - stemThickness / 2, c.tip,
              c.scale, c.notes[0]);
      }
    }
    line(canvas, x, from, x, c.tip, stemThickness, c.notes[0]);
    canvas.sky.add(x - 0.1, x + 0.1, std::min(from, c.tip),
                   std::max(from, c.tip));
    if (c.slash) {
      const double y = c.tip + up * 1.6 * c.scale;
      line(canvas, x - 0.7, y + 0.5, x + 0.9, y - 0.6, stemThickness,
           c.notes[0]);
      canvas.sky.add(x - 0.7, x + 0.9, y - 0.6, y + 0.5);
    }
    if (c.tremolo) {
      const Glyph& g = *tremoloGlyph(c.tremolo);
      const double middle = (nearHead(c) + c.tip) / 2;
      glyph(canvas, g, x, middle - (g.top + g.bottom) / 2, c.scale, c.notes[0]);
    }
  }

  static void drawArpeggio(Canvas& canvas, const Chord& c) {
    const double at = c.x - c.left;
    if (!c.arpeggio) {
      // Around the notes that say so, or all when only one does.
      int first = c.bottom(), last = c.top();
      for (const Head& h : c.heads) {
        if (!h.isBracketed) continue;
        first = std::min(first, h.step);
        last = std::max(last, h.step);
      }
      if (first >= last) {
        first = c.top();
        last = c.bottom();
      }
      const double x = at + 0.2, width = subBracketThickness;
      const double top = first * 0.5 - 0.5, bottom = last * 0.5 + 0.5;
      line(canvas, x, top, x, bottom, width, c.notes[0]);
      for (const double y : {top + width / 2, bottom - width / 2}) {
        line(canvas, x - width / 2, y, x + 0.5, y, width, c.notes[0]);
      }
      return;
    }
    // The wiggle is drawn lying down in the font, so it is drawn here.
    const double x = at + 0.4;
    const double top = c.top() * 0.5 - 0.5, bottom = c.bottom() * 0.5 + 0.5;
    const int waves = std::max(1, static_cast<int>(bottom - top + 0.5));
    const double height = (bottom - top) / waves;
    for (int i = 0; i < waves; ++i) {
      const double y = top + i * height;
      canvas.items.curves.push_back({x, y, x + 0.7, y + height / 3, x - 0.7,
                                     y + height * 2 / 3, x, y + height, 0.12,
                                     0.18, c.notes[0]});
    }
  }

  /// The slides into and out of a chord, level at its head.
  static void drawSlides(Canvas& canvas, const Chord& c) {
    const auto draw = [&](int side, double near, double far) {
      const double y = (side > 0 ? c.top() : c.bottom()) * 0.5;
      const double end = y - side * kSlideHeight;
      canvas.items.curves.push_back({near, y, near + (far - near) * 0.6, y, far,
                                     y + (end - y) * 0.4, far, end,
                                     0.16, 0.16, c.notes[0]});
      canvas.sky.add(std::min(near, far), std::max(near, far),
                     std::min(y, end), std::max(y, end));
    };
    if (c.slideOut) {
      const double x = c.x + c.slideOutAt;
      draw(c.slideOut, x, x + kSlideWidth);
    }
    if (c.slideIn) {
      const double x = c.x - c.slideInAt;
      draw(c.slideIn, x + kSlideWidth, x);
    }
  }

  /// Above (1) or below (-1): away from the stem, or in one of two voices, on
  /// the voice's own side.
  static int outerSide(const Chord& c) {
    return (c.shared || c.onTab) && c.crossBeam < 0 ? c.direction
                                                    : -c.direction;
  }

  static void drawArticulations(Canvas& canvas, Chord& c) {
    if (c.articulations.empty()) return;
    const int side = outerSide(c);
    const double middle = c.x + c.headWidth() / 2;
    const bool atStem = side == c.direction && c.hasStem;
    const int head = side > 0 ? c.top() : c.bottom();
    int step = head - side * 2;
    if (atStem) {
      step = static_cast<int>(std::lround(c.tip * 2)) - side;
    }
    for (const Articulation* a : c.articulations) {
      const Glyph& g = side > 0 ? *a->above : *a->below;
      const double x = middle - (g.left + g.right) / 2;
      double y;
      if (a->small && !c.onTab && step >= -1 && step <= 9) {
        // In a space of the staff.
        if (step % 2 == 0 && step >= 0 && step <= 8) step -= side;
        y = step * 0.5 - (g.top + g.bottom) / 2;
        step -= side * 2;
      } else {
        y = canvas.sky.clear(x + g.left, x + g.right, g.top, g.bottom, 0.3,
                             side < 0);
        step = static_cast<int>(std::lround(
            (side > 0 ? y + g.top : y + g.bottom) * 2)) - side;
      }
      glyph(canvas, g, x, y, 1, c.notes[0]);
      c.marksEnd = y + (side > 0 ? g.top : g.bottom);
    }
  }

  // ---- Ties, slurs and slides -----------------------------------------------

  bool inSystem(const SystemPlan& plan, int chord) const {
    return plan.has(e_.chords[chord].measure);
  }

  static const Head& headOf(const Chord& c, NoteId id) {
    return *std::find_if(c.heads.begin(), c.heads.end(),
                         [&](const Head& h) { return h.id == id; });
  }

  /// Where a line that comes from the system before starts.
  static double entry(const SystemPlan& plan) {
    return plan.startOf(plan.first) - 1.2;
  }

  /// Above (1) or below (-1). In a chord the outer ones curve away.
  static int tieSide(const Chord& c, const Head& head) {
    if (c.heads.size() > 1) {
      const auto place = (&head - c.heads.data()) * 2 + 1 -
                         static_cast<std::ptrdiff_t>(c.heads.size());
      if (place != 0) return place < 0 ? 1 : -1;
    }
    return outerSide(c);
  }

  void drawTie(System& s, const SystemPlan& plan, const Curve& t) {
    const Chord& from = e_.chords[t.from];
    const Chord& to = e_.chords[t.to];
    const Head& head = headOf(from, t.fromNote);
    const Head& end = headOf(to, t.toNote);
    int side = tieSide(from, head);
    // Over the notes too when only one of the stems is out of its way there.
    if (from.heads.size() == 1 && to.heads.size() == 1 && !from.shared &&
        !to.shared && !from.onTab && !from.isGrace && from.staff == to.staff &&
        from.direction != to.direction) {
      side = 1;
    }
    const bool starts = !t.incoming && inSystem(plan, t.from);
    const bool ends = inSystem(plan, t.to);
    const double off = side * (from.onTab ? 0.35 : 0.55);
    const double there = end.step * 0.5 + apart(s.staffY, from.staff, to.staff) - off;
    const double y1 = starts ? head.step * 0.5 - off : there;
    const double y2 = ends ? there : y1;
    // Over the heads a little, but beside a fret.
    const double over = from.onTab ? -0.2 : 0.15;
    double x1 = starts ? from.x + from.endOf(head) - over : entry(plan);
    double x2 = ends ? to.x + end.x + over : plan.end;
    if (t.incoming) {
      // Not over the bar line before.
      x1 = std::max(x2 - 1.8, plan.startOf(to.measure) - 0.7);
    }
    if (x2 - x1 < 1) {
      const double middle = (x1 + x2) / 2;
      x1 = middle - 0.5;
      x2 = middle + 0.5;
    }
    const double height = std::clamp(0.35 + 0.07 * (x2 - x1), 0.45, 1.3);
    curve(s.canvases[from.staff], x1, y1, x2, y2, side, height,
          tieEndpointThickness, tieMidpointThickness, t.fromNote);
  }

  static void curve(Canvas& c, double x1, double y1, double x2, double y2,
                    int side, double height, double endWidth,
                    double middleWidth, NoteId note) {
    const double run = x2 - x1;
    const double inset = std::min(run * 0.25, 4.0);
    // The control points stand out by a third more than the curve.
    const double out = height * 4 / 3;
    const double slope = (y2 - y1) / run;
    CurveItem item{x1,
                   y1,
                   x1 + inset,
                   y1 + slope * inset - side * out,
                   x2 - inset,
                   y2 - slope * inset - side * out,
                   x2,
                   y2,
                   endWidth,
                   middleWidth,
                   note};
    c.items.curves.push_back(item);
    // In pieces, so that things fit under its ends.
    constexpr int kPieces = 6;
    double px = x1, py = y1;
    for (int i = 1; i <= kPieces; ++i) {
      const double t = static_cast<double>(i) / kPieces, u = 1 - t;
      const auto at = [&](double a, double b, double p, double q) {
        return u * u * u * a + 3 * u * u * t * b + 3 * u * t * t * p +
               t * t * t * q;
      };
      const double x = at(item.x1, item.x2, item.x3, item.x4);
      const double y = at(item.y1, item.y2, item.y3, item.y4);
      c.sky.add(px, x, std::min(y, py) - 0.1, std::max(y, py) + 0.1);
      px = x;
      py = y;
    }
  }

  /// `staffY` is where the staves are, or about where.
  void drawSlur(Canvas& canvas, const std::vector<double>& staffY,
                const SystemPlan& plan, const Curve& t) const {
    const Chord& from = e_.chords[t.from];
    const Chord& to = e_.chords[t.to];
    const bool crosses = from.staff != to.staff;
    // The chords under it, in this system.
    std::vector<const Chord*> under;
    for (size_t m = std::max(from.measure, plan.first);
         m <= to.measure && m < plan.last; ++m) {
      for (const int i : e_.columns[from.staff][m]) {
        const Chord& c = e_.chords[i];
        if (isUnder(c, from, to)) under.push_back(&c);
      }
      if (!crosses) continue;
      for (const int i : e_.columns[to.staff][m]) {
        const Chord& c = e_.chords[i];
        if (c.layer == to.layer && isUnder(c, from, to)) under.push_back(&c);
      }
    }
    const int side = t.side;
    const bool starts = inSystem(plan, t.from), ends = inSystem(plan, t.to);
    const auto edge = [&](const Chord& c) {
      const double left = c.x, right = c.x + c.headWidth();
      double y = side > 0 ? c.top() * 0.5 - 0.5 : c.bottom() * 0.5 + 0.5;
      if (c.onTab) return y - side * 0.3;  // Its stem starts further out.
      if (c.hasStem && c.direction == side) y = c.tip;
      // Dots and accents stay inside.
      if (crosses) {
        if (c.marksEnd) {
          y = side > 0 ? std::min(y, *c.marksEnd) : std::max(y, *c.marksEnd);
        }
      } else if (!c.articulations.empty()) {
        y = side > 0 ? std::min(y, canvas.sky.top(left, right))
                     : std::max(y, canvas.sky.bottom(left, right));
      }
      return y - side * 0.4 + apart(staffY, from.staff, c.staff);
    };
    const auto middle = [](const Chord& c) { return c.x + c.headWidth() / 2; };
    double x1 = starts ? middle(from) : entry(plan);
    double x2 = ends ? middle(to) : plan.end;
    double y1 = starts ? edge(from) : 0, y2 = ends ? edge(to) : 0;
    const double free =
        side > 0 ? -1.0 : e_.staves[from.staff].height + 1;
    if (!starts) y1 = ends ? y2 : free;
    if (!ends) y2 = starts ? y1 : free;
    if (starts && ends && to.staff < from.staff && side > 0 && to.hasStem &&
        to.direction > 0) {
      // Up to the head, not around the stem.
      x2 = to.x - 0.2;
      y2 = to.top() * 0.5 - 0.3 + apart(staffY, from.staff, to.staff);
    }
    if (x2 - x1 < 1) x2 = x1 + 1;

    double height = std::clamp(0.6 + 0.06 * (x2 - x1), 0.8, 2.5);
    for (const Chord* c : under) {
      const double x = middle(*c);
      const double part = (x - x1) / (x2 - x1);
      if (part < 0.05 || part > 0.95) continue;
      const double chordLine = y1 + part * (y2 - y1);
      const double needed = side * (chordLine - edge(*c));
      // The curve is about this much of its height there.
      const double here = std::min(1.0, 4 * part * (1 - part) * 1.15);
      height = std::max(height, needed / here);
    }
    curve(canvas, x1, y1, x2, y2, side, std::min(height, 7.0),
          slurEndpointThickness, slurMidpointThickness, t.fromNote);
  }

  int keyOf(NoteId id) const {
    return s_.notes[static_cast<size_t>(id)].soundingKey.value_or(0);
  }

  void drawSlide(System& s, const SystemPlan& plan, const Curve& t) {
    const bool starts = inSystem(plan, t.from), ends = inSystem(plan, t.to);
    const Chord& from = e_.chords[t.from];
    const Chord& to = e_.chords[t.to];
    const Head& start = headOf(from, t.fromNote);
    const Head& end = headOf(to, t.toNote);
    const double y1 = start.step * 0.5;
    const double y2 = end.step * 0.5 + apart(s.staffY, from.staff, to.staff);
    if (!starts || !ends) {
      // Half of it at the end of one system, half at the start of another.
      const double rise = std::clamp((y2 - y1) / 2, -1.5, 1.5);
      const double x1 =
          starts ? (from.onTab ? from.x + from.endOf(start) : rightOf(from)) + 0.2
                 : entry(plan);
      const double x2 =
          ends ? (to.onTab ? to.x + end.x : leftOf(to)) - 0.3 : plan.end;
      if ((!starts && !ends) || x2 - x1 < 0.3) return;
      const double steep = 0.6 * (x2 - x1);
      const double by = std::clamp(rise, -steep, steep);
      line(s.canvases[from.staff], x1, starts ? y1 : y2 - by, x2,
           ends ? y2 : y1 + by, from.onTab ? 0.13 : 0.16, t.fromNote);
      return;
    }
    if (from.onTab) {
      const double left = from.x + from.endOf(start) + 0.2;
      const double right = to.x + end.x - 0.2;
      if (right - left < 0.3) return;
      // Up or down with the pitch, also along one string.
      const double lean =
          keyOf(t.fromNote) <= keyOf(t.toNote) ? 0.4 : -0.4;
      line(s.canvases[from.staff], left, y1 + lean, right, y2 - lean, 0.13,
           t.fromNote);
      return;
    }
    // The graces of a chord are not in the way of a slide between it and them.
    const auto has = [](const std::vector<int>& graces, int chord) {
      return std::find(graces.begin(), graces.end(), chord) != graces.end();
    };
    const double x1 =
        (has(from.afterGraces, t.to) ? from.x + from.right : rightOf(from)) + 0.2;
    const double x2 =
        (has(to.graces, t.from) ? to.x - to.left : leftOf(to)) - 0.3;
    if (x2 - x1 < 0.3) return;
    // Away from the heads' own height, where it would run into them.
    const double lean = y1 < y2 ? 0.2 : y1 > y2 ? -0.2 : 0;
    line(s.canvases[from.staff], x1, y1 + lean, x2, y2 - lean, 0.16,
         t.fromNote);
  }

  /// Beams between two notes, off their stems.
  void drawTremolo(System& s, const SystemPlan& plan, const Tremolo& t) {
    if (!inSystem(plan, t.from) || !inSystem(plan, t.to)) return;
    const Chord& from = e_.chords[t.from];
    const Chord& to = e_.chords[t.to];
    Canvas& canvas = s.canvases[from.staff];
    const double pitch = beamThickness + beamSpacing;
    const bool atStems = from.hasStem && to.hasStem &&
                         from.direction == to.direction &&
                         from.staff == to.staff;
    // Inside the stems' ends and the beams there, or level with the heads.
    const auto start = [&](const Chord& c) {
      if (!atStems) {
        const double y = (c.top() + c.bottom()) * 0.25;
        const double off = (t.strokes - 1) * pitch / 2;
        if (from.staff == to.staff) return y - off;
        // Between the staves, leaning a little.
        const double middle = ((from.top() + from.bottom() + to.top() +
                                to.bottom()) * 0.25 +
                               apart(s.staffY, from.staff, to.staff)) / 2;
        const double here = y + apart(s.staffY, from.staff, c.staff);
        return middle + std::clamp(here - middle, -0.5, 0.5) - off;
      }
      const int beams = c.beamGroup < 0 ? 0 : c.flags;
      return c.tip + c.direction * (beams * pitch + beamThickness);
    };
    const int down = atStems ? from.direction : 1;
    double x1 = atStems ? stemX(from) : rightOf(from);
    double x2 = atStems ? stemX(to) : leftOf(to);
    const double inset = std::min(0.5, (x2 - x1) * 0.2);
    if (inset <= 0) return;
    x1 += inset;
    x2 -= inset;
    for (int k = 0; k < t.strokes; ++k) {
      const double y1 = start(from) + down * k * pitch;
      const double y2 = start(to) + down * k * pitch;
      canvas.items.beams.push_back(
          {x1, y1, x2, y2, beamThickness, from.notes[0]});
      canvas.sky.add(x1, x2, std::min(y1, y2) - beamThickness / 2,
                     std::max(y1, y2) + beamThickness / 2);
    }
  }

  void drawTuplet(System& s, const SystemPlan& plan, const Tuplet& t) {
    if (!inSystem(plan, t.from) || !inSystem(plan, t.to)) return;
    const Chord& from = e_.chords[t.from];
    const Chord& to = e_.chords[t.to];
    Canvas& c = s.canvases[t.staff];
    // On the beam's side; above when the syllables are below.
    int side = t.side ? t.side : from.direction;
    if (!t.side && from.isRest) side = 1;
    if (e_.staves[from.staff].hasLyrics && !from.shared) side = 1;
    const double x1 = from.x;
    const double x2 = std::max(to.x + to.headWidth(), x1 + 1);

    double width = 0;
    for (const char d : t.number) {
      if (const Glyph* g = tupletDigit(d)) width += g->advance;
    }
    const double middle = (x1 + x2) / 2;
    const double left = t.bracket ? x1 : middle - width / 2;
    const double right = t.bracket ? x2 : middle + width / 2;
    const double height = -glyphs::tuplet3.top;
    // The line is through the middle of the digits.
    const double y =
        c.sky.clear(left, right, -height / 2, height / 2, 0.4, side < 0);
    double x = middle - width / 2;
    for (const char d : t.number) {
      if (const Glyph* g = tupletDigit(d)) {
        glyph(c, *g, x, y + height / 2, 1, from.notes[0]);
        x += g->advance;
      }
    }
    if (!t.bracket) return;
    const double hook = side * 0.7;
    const NoteId note = from.notes[0];
    const double w = tupletBracketThickness;
    line(c, x1, y + hook, x1, y, w, note);
    line(c, x2, y, x2, y + hook, w, note);
    if (width == 0) {
      line(c, x1, y, x2, y, w, note);
    } else if (middle - width / 2 - 0.3 > x1) {
      line(c, x1, y, middle - width / 2 - 0.3, y, w, note);
      line(c, middle + width / 2 + 0.3, y, x2, y, w, note);
    }
    c.sky.add(x1, x2, y - 0.1, y + 0.1);
  }

  // ---- Around the staff -----------------------------------------------------

  void drawOuterMarks(Canvas& canvas, const SystemPlan& plan, int staff) {
    for (size_t m = plan.first; m < plan.last; ++m) {
      for (const int i : e_.chordsOn[staff][m]) {
        Chord& c = e_.chords[i];
        for (const Sign& s : c.signs) drawSign(canvas, c, s);
      }
    }
  }

  static void drawSign(Canvas& canvas, Chord& c, const Sign& s) {
    const double scale = s.scale * c.scale;
    double left = 0, right = 0, top = 0, bottom = 0;
    for (const Glyph* g : s.glyphs) {
      left = right == 0 ? g->left : left;
      top = std::min(top, g->top);
      bottom = std::max(bottom, g->bottom);
      right += g->advance;
    }
    if (s.glyphs.size() == 1) right = s.glyphs[0]->right;
    double x = c.x + c.headWidth() / 2 - (left + right) / 2 * scale;
    if (s.late) x += c.right + 0.8;
    const bool below = s.side < 0;
    const double gap = s.kind == Sign::finger ? 0.25 : 0.4;
    const double y =
        canvas.sky.clear(x + left * scale, x + right * scale, top * scale,
                         bottom * scale, gap, below);
    double at = x;
    for (const Glyph* g : s.glyphs) {
      glyph(canvas, *g, at, y, scale, c.notes[0]);
      at += g->advance * scale;
    }
    if (s.glyphs[0] == &glyphs::ornamentTrill) {
      c.trillX = x + right * scale;
      c.trillY = y;
    }
    if (!s.accidental) return;
    const Glyph& a = *s.accidental;
    const double small = 0.6;
    const double ax = x + ((left + right) * scale - (a.left + a.right) * small) / 2;
    glyph(canvas, a, ax,
          canvas.sky.clear(ax, ax + a.right * small, a.top * small,
                           a.bottom * small, 0.2, below),
          small, c.notes[0]);
  }

  /// The wavy line after a trill.
  void drawTrill(System& s, const SystemPlan& plan, const Curve& t) {
    const Chord& from = e_.chords[t.from];
    const Chord& to = e_.chords[t.to];
    Canvas& c = s.canvases[from.staff];
    const Glyph& wave = glyphs::wiggleTrill;
    const bool starts = inSystem(plan, t.from), ends = inSystem(plan, t.to);
    const bool signedTrill = starts && from.trillX > from.x;
    const double x1 = signedTrill ? from.trillX + 0.2
                      : starts    ? from.x
                                  : entry(plan) + 0.5;
    const double x2 =
        !ends            ? plan.end
        : t.from != t.to ? to.x + to.headWidth()
                         : plan.xOf(to.measure, to.onset + to.duration) - 0.6;
    const int waves =
        std::max(1, static_cast<int>((x2 - x1) / wave.advance));
    const double right = x1 + waves * wave.advance;
    double y = c.sky.clear(x1, right, wave.top, wave.bottom, 0.3, false);
    if (signedTrill) y = std::min(y, from.trillY);
    for (int i = 0; i < waves; ++i) {
      glyph(c, wave, x1 + i * wave.advance, y, 1, t.fromNote);
    }
  }

  /// The verses on one side of a staff.
  void drawLyrics(Canvas& canvas, const SystemPlan& plan, int staff,
                  bool above) {
    if (!e_.staves[staff].isSung()) return;
    struct Placed {
      const Chord* chord;
      const Syllable* syllable;
      double left, right;
    };
    std::map<int, std::vector<Placed>> verses;
    double edge = above ? 0 : e_.staves[staff].height;
    for (size_t m = plan.first; m < plan.last; ++m) {
      for (const int i : e_.columns[staff][m]) {
        const Chord& c = e_.chords[i];
        for (const Syllable& s : c.lyrics) {
          if (s.above != above) continue;
          const double left = c.x + c.headWidth() / 2 - s.width / 2;
          const double right = left + s.width;
          verses[s.verse].push_back({&c, &s, left, right});
          edge = above ? std::min(edge, canvas.sky.top(left, right))
                       : std::max(edge, canvas.sky.bottom(left, right));
        }
      }
    }
    // What a verse was in the middle of when the last system ended.
    auto& carried = carried_[{staff, above}];
    for (const auto& entry : carried) verses[entry.first];
    if (verses.empty()) return;
    std::vector<int> lines;  // By verse.
    int count = 0;
    for (int v = 0; v <= verses.rbegin()->first; ++v) {
      lines.push_back(count);
      const auto isSpare = [&](int x) {
        return e_.staves[staff].spareVerses.count(x) > 0;
      };
      // Nor do the lines before them, where only they are.
      bool isLent = false;
      for (int x = v + 1; isSpare(x); ++x) isLent = isLent || verses.count(x);
      if (verses.count(v) || (!isSpare(v) && !isLent)) ++count;
    }

    const double scale = lyricScaleOf(options_);
    const double size = kLyricSize * scale;
    const double height = kVerseHeight * scale;
    for (const auto& numbered : verses) {
      const int verse = numbered.first;
      const auto& list = numbered.second;
      const int row = lines[static_cast<size_t>(verse)];
      const double y = above
                           ? edge - 0.8 - (count - 1 - row) * height
                           : edge + 0.6 + kAscent * size + row * height;
      std::optional<Carried> open;
      double right = 0;
      const auto found = carried.find(verse);
      if (found != carried.end()) {
        open = found->second;
        right = entry(plan);
      }
      const auto join = [&](double left, size_t measure, const Rational& until,
                            bool through = false) {
        if (!open) return;
        if (open->hyphen) {
          drawHyphens(canvas, right, left, y - 0.6 * scale,
                      open->chord->notes[0]);
        } else if (!drawExtender(canvas, plan, *open->chord, verse, above, right,
                                 left - 0.4, measure, until, through, y)) {
          open.reset();
        }
      };
      for (const Placed& p : list) {
        const Syllable& s = *p.syllable;
        if (s.ends) {
          if (open && !open->hyphen) {
            join(p.chord->x + p.chord->headWidth() + 0.4, p.chord->measure,
                 p.chord->onset, true);
            open.reset();
          }
          continue;
        }
        // It only says that the line goes on.
        if (s.text.empty() && open && !open->hyphen) continue;
        join(p.left, p.chord->measure, p.chord->onset);
        open.reset();
        right = p.right;
        if (!s.text.empty()) {
          canvas.sky.add(p.left, p.right, y - kAscent * size,
                         y + kDescent * size);
          canvas.items.texts.push_back({s.text, p.left, y, s.width, size,
                                        s.style, s.note, s.lyric});
        }
        // A word that is never finished gets no hyphens.
        const bool hyphen =
            s.hyphen && std::pair{p.chord->measure, p.chord->onset} <
                            lastSyllable_[{staff, above, verse}];
        if (hyphen || s.extend) open = Carried{hyphen, p.chord};
      }
      join(plan.end, plan.last, Rational(0));
      if (open) {
        carried[verse] = *open;
      } else {
        carried.erase(verse);
      }
    }
  }

  static void drawHyphens(Canvas& canvas, double from, double to, double y,
                          NoteId note) {
    const double gap = to - from;
    if (gap < 0.5) return;
    const double width = std::min(0.8, gap * 0.7);
    const int count = std::max(1, static_cast<int>(gap / 8));
    for (int i = 0; i < count; ++i) {
      const double middle = from + gap * (i + 0.5) / count;
      line(canvas, middle - width / 2, y, middle + width / 2, y,
           lyricLineThickness, note);
      canvas.sky.add(middle - width / 2, middle + width / 2, y - 0.1, y + 0.1);
    }
  }

  /// A syllable that goes on: to the next one, or through the notes after it.
  struct Carried {
    bool hyphen;
    const Chord* chord;
  };

  /// Whether the line of music of `sung` has syllables in a measure, and none
  /// of them in `verse`: a verse that is not sung in it is not held in it.
  bool isOfOthers(const Note& sung, int staff, size_t m, int verse,
                  bool above) const {
    bool others = false;
    for (const int i : e_.columns[staff][m]) {
      const Chord& x = e_.chords[i];
      if (x.lyrics.empty() || !sameLine(s_.notes[x.notes[0]], sung)) continue;
      for (const Syllable& s : x.lyrics) {
        if (s.verse == verse && s.above == above) return false;
        others = others || isSung(s);
      }
    }
    return others;
  }

  /// Not what the note is called.
  static bool isSung(const Syllable& s) {
    return s.style != TextStyle::solfege && !s.text.empty();
  }

  /// A line under the notes a syllable is held through, to the last one before
  /// (`measure`, `until`), or `through` that. The last of a verse is not held
  /// past where the others go on. Returns whether nothing ended it by then.
  bool drawExtender(Canvas& canvas, const SystemPlan& plan, const Chord& c,
                    int verse, bool above, double from, double limit,
                    size_t measure, const Rational& until, bool through,
                    double y) const {
    const Note& sung = s_.notes[c.notes[0]];
    bool goesOn = false, endIsStated = false;
    if (const auto found = verses_.find({c.staff, above, verse});
        found != verses_.end()) {
      const auto next = found->second.upper_bound({c.measure, c.onset});
      goesOn = next != found->second.end();
      endIsStated = goesOn && next->second;
    }
    double to = from;
    bool held = true;
    for (size_t m = std::max(plan.first, c.measure);
         held && m < plan.last && m <= measure; ++m) {
      if (m != c.measure && !endIsStated &&
          isOfOthers(sung, c.staff, m, verse, above)) {
        held = false;
        break;
      }
      for (const int i : e_.columns[c.staff][m]) {
        const Chord& x = e_.chords[i];
        if (m == c.measure && x.onset <= c.onset) continue;
        if (m == measure && (through ? x.onset > until : x.onset >= until)) {
          break;
        }
        if (!sameLine(s_.notes[x.notes[0]], sung)) continue;
        if (x.isRest ||
            (!goesOn &&
             std::any_of(x.lyrics.begin(), x.lyrics.end(), isSung))) {
          held = false;
          break;
        }
        to = std::max(to, x.x + x.headWidth());
      }
    }
    to = std::min(to, limit);
    if (to - from > 0.8) {
      line(canvas, from + 0.2, y, to, y, lyricLineThickness, c.notes[0]);
      canvas.sky.add(from + 0.2, to, y - 0.1, y + 0.1);
    }
    return held;
  }

  // ---- Directions -----------------------------------------------------------

  void drawDirections(System& s, const SystemPlan& plan, const Items& items) {
    std::map<int, std::vector<ChordName>> chords;
    std::vector<const Direction*> words, tempos, rehearsals, segnos, codas;
    for (const int i : items.directions) {
      const Direction& d = e_.directions[i];
      switch (d.kind) {
        case DirectionKind::dynamics: {
          // The bar line before them may go on below the staff.
          const double from =
              plan.opens(d.measure)
                  ? plan.leftOf(d.measure)
                  : plan.barOf(d.measure - 1) + 0.3 +
                        barlineParts(plan.bars[d.measure - 1 - plan.first])
                            .width;
          drawDynamics(s.canvases[d.staff], d, plan.xOf(d.measure, d.at), from,
                       plan.barOf(d.measure) - 0.3);
          break;
        }
        case DirectionKind::fermata: {
          Canvas& c = s.canvases[d.staff];
          const Glyph& g =
              d.below ? glyphs::fermataBelow : glyphs::fermataAbove;
          const double left =
              within(plan.barOf(d.measure) - (g.left + g.right) / 2, g.right);
          glyph(c, g, left,
                c.sky.clear(left, left + g.right, g.top, g.bottom, 0.4,
                            d.below));
          break;
        }
        case DirectionKind::harmony:
          chords[d.staff].push_back(
              {&d, plan.xOf(d.measure, d.at),
               plan.leftOf(d.measure)});
          break;
        case DirectionKind::words: words.push_back(&d); break;
        case DirectionKind::tempo: tempos.push_back(&d); break;
        case DirectionKind::rehearsal: rehearsals.push_back(&d); break;
        case DirectionKind::segno: segnos.push_back(&d); break;
        case DirectionKind::coda: codas.push_back(&d); break;
      }
    }
    const auto drawSpans = [&](bool nearest) {
      for (const int i : items.spans) {
        const Span& span = e_.spans[i];
        if (isNearest(span.kind) == nearest) drawSpan(s, plan, span);
      }
    };
    drawSpans(true);
    for (const auto& [staff, list] : chords) {
      drawHarmony(s.canvases[staff], list);
    }
    for (const Direction* d : words) drawWords(s, plan, *d);
    drawSpans(false);
    for (const int i : items.endings) {
      drawEnding(s.canvases[0], plan, e_.endings[i]);
    }
    // The signs at one time stand side by side, over the tempo.
    std::map<std::pair<size_t, double>, double> ends;
    const auto endAt = [&](const Direction& d) -> double& {
      const double at = plan.xOf(d.measure, d.at);
      return ends.emplace(std::pair{d.measure, at}, at).first->second;
    };
    Canvas& top = s.canvases[0];
    for (const Direction* d : tempos) {
      drawTempo(top, *d, plan.xOf(d->measure, d->at));
    }
    for (const Direction* d : rehearsals) drawRehearsal(top, *d, endAt(*d));
    for (const Direction* d : segnos) drawSign(top, glyphs::segno, endAt(*d));
    for (const Direction* d : codas) drawSign(top, glyphs::coda, endAt(*d));
  }

  /// Whether a line is nearer to the staff than chord names and words are.
  static bool isNearest(Span::Kind kind) {
    switch (kind) {
      case Span::crescendo:
      case Span::diminuendo:
      case Span::octave: return true;
      case Span::dashes:
      case Span::pedal: return false;
    }
    return false;
  }

  void drawWords(System& s, const SystemPlan& plan, const Direction& d) {
    Canvas& c = s.canvases[d.staff];
    std::vector<std::pair<std::string, double>> lines;
    double width = 0;
    for (size_t from = 0; from <= d.text.size();) {
      const size_t end = std::min(d.text.find('\n', from), d.text.size());
      auto text = d.text.substr(from, end - from);
      const double w = measure_(text, TextStyle::words, kWordsSize);
      lines.push_back({std::move(text), w});
      width = std::max(width, w);
      from = end + 1;
    }
    const double height = 1.2 * kWordsSize;
    const double above = height * static_cast<double>(lines.size() - 1);
    double x = plan.xOf(d.measure, d.at);
    if (d.isJump) x = std::max(0.0, std::min(x, plan.barOf(d.measure) - width));
    x = within(x, width + 0.4);
    // The dashes that go on from them are level with them.
    const double from = x + width + 0.5;
    const double to =
        d.dashes < 0 ? x + width : dashesEnd(plan, e_.spans[d.dashes]);
    const double y =
        c.sky.clear(x, std::max(x + width, to), -kAscent * kWordsSize - above,
                    kDescent * kWordsSize, d.below ? 0.5 : 0.4, d.below);
    double at = y - above;
    for (auto& [words, w] : lines) {
      text(c, std::move(words), x, at, w, kWordsSize, TextStyle::words);
      at += height;
    }
    if (to > from) drawDashes(c, from, to, y - 0.25 * kWordsSize);
  }

  static double dashesEnd(const SystemPlan& plan, const Span& span) {
    return span.toMeasure < plan.last ? plan.xOf(span.toMeasure, span.to) - 0.4
                                      : plan.end;
  }

  static void drawDashes(Canvas& c, double from, double to, double y) {
    line(c, from, y, to, y, octaveLineThickness, kNoNote, 0.7);
    c.sky.add(from, to, y - 0.1, y + 0.1);
  }

  /// "Ped." and a star, or a line from one to the other.
  void drawPedal(Canvas& c, const SystemPlan& plan, const Span& span, double x1,
                 double x2) {
    constexpr double kScale = 0.75;
    const bool starts = span.fromMeasure >= plan.first;
    const bool ends = span.toMeasure < plan.last;
    const bool isPress = span.fromMeasure == span.toMeasure && span.from == span.to;
    const Glyph& star = glyphs::keyboardPedalUp;
    const double sign = starts && span.sign ? span.sign->right * kScale : 0;
    const double starWidth =
        ends && !span.line && !isPress ? star.right * kScale : 0;
    if (!span.line && !starts && !ends) return;
    const double starX = std::max(x2 - starWidth - 0.1, x1 + sign + 0.2);
    const double right =
        starWidth > 0 ? starX + starWidth : std::max(x1 + sign, x2);
    const double height = 1.6;
    const double y = c.sky.clear(starts || span.line ? x1 : starX, right, -height,
                                 0.1, 0.6, span.below);
    if (sign > 0) glyph(c, *span.sign, x1, y, kScale);
    if (starWidth > 0) glyph(c, star, starX, y, kScale);
    if (!span.line) return;
    const double w = pedalLineThickness;
    double from = x1 + (sign > 0 ? sign + 0.3 : 0);
    if (starts && sign == 0) line(c, x1, y - 1, x1, y, w);
    for (const auto& [measure, at] : span.changes) {
      if (measure < plan.first || measure >= plan.last) continue;
      const double x = plan.xOf(measure, at) + 0.6;
      if (x - 0.5 < from || x + 0.5 > x2) continue;
      line(c, from, y, x - 0.5, y, w);
      line(c, x - 0.5, y, x, y - 1, w);
      line(c, x, y - 1, x + 0.5, y, w);
      from = x + 0.5;
    }
    if (x2 > from) line(c, from, y, x2, y, w);
    if (ends) line(c, std::max(x2, from), y, std::max(x2, from), y - 1, w);
    c.sky.add(x1, right, y - 1, y + 0.1);
  }

  /// Moves what would run past the end of the system back into it.
  double within(double x, double width) const {
    return std::min(x, std::max(0.0, end_ - width));
  }

  void placeText(Canvas& c, const std::string& s, double x, double size,
                 TextStyle style, bool below) {
    const double width = measure_(s, style, size);
    x = within(x, width + 0.4);
    const double y = c.sky.clear(x, x + width, -kAscent * size, kDescent * size,
                                 below ? 0.5 : 0.4, below);
    text(c, s, x, y, width, size, style);
  }

  void drawDynamics(Canvas& c, const Direction& d, double x, double from,
                    double to) {
    double width = 0;
    bool known = true;
    for (const char l : d.text) {
      const Glyph* g = dynamicGlyph(l);
      known = known && g;
      if (g) width += g->advance;
    }
    if (!known) {
      placeText(c, d.text, x, kWordsSize, TextStyle::words, d.below);
      return;
    }
    from -= dynamicGlyph(d.text[0])->left;
    x = std::min(x + (glyphs::noteheadBlack.right - width) / 2, to - width);
    x = within(std::max(x, from), width);
    const Glyph& f = glyphs::dynamicForte;
    const double y = c.sky.clear(x, x + width, f.top, f.bottom,
                                 d.below ? 0.5 : 0.4, d.below);
    for (const char l : d.text) {
      const Glyph& g = *dynamicGlyph(l);
      glyph(c, g, x, y);
      x += g.advance;
    }
  }

  /// A chord name, its time's place and where its measure starts.
  struct ChordName {
    const Direction* chord;
    double x, from;
  };

  void drawHarmony(Canvas& c, const std::vector<ChordName>& all) {
    // Each after the one before, and all before the end of the system.
    std::vector<double> at;
    double right = 0;
    for (const ChordName& n : all) {
      at.push_back(std::max(n.x, right));
      right = at.back() + n.chord->width + kNameGap;
    }
    double end = end_;
    for (size_t i = all.size(); i-- > 0;) {
      const double back = std::min(at[i], end - all[i].chord->width);
      at[i] = std::max(back, std::min(all[i].from, at[i]));
      end = at[i] - kNameGap;
    }
    double y = 0;
    for (size_t i = 0; i < all.size(); ++i) {
      // Without room for all, they run over the end and not into each other.
      if (i > 0) {
        at[i] = std::max(at[i], at[i - 1] + all[i - 1].chord->width + kNameGap);
      }
      y = std::min(y, c.sky.top(at[i], at[i] + all[i].chord->width));
    }
    for (size_t i = 0; i < all.size(); ++i) {
      text(c, all[i].chord->text, at[i], y - 0.4 - kDescent * kHarmonySize,
           all[i].chord->width, kHarmonySize, TextStyle::harmony);
    }
  }

  void drawSpan(System& s, const SystemPlan& plan, const Span& span) {
    const bool starts = span.fromMeasure >= plan.first;
    const bool ends = span.toMeasure < plan.last;
    const double x1 =
        starts ? plan.xOf(span.fromMeasure, span.from) : entry(plan);
    const double x2 = ends ? plan.xOf(span.toMeasure, span.to) : plan.end;
    Canvas& c = s.canvases[span.staff];
    switch (span.kind) {
      case Span::crescendo:
      case Span::diminuendo:
        drawHairpin(c, span, x1, std::max(x2, x1 + 1), starts, ends);
        break;
      case Span::octave: drawOctave(c, span, x1, x2, ends); break;
      case Span::dashes: {
        // Beside its words it is drawn with them.
        const double to = dashesEnd(plan, span);
        if ((starts && span.afterWords) || to - x1 < 1) break;
        drawDashes(c, x1, to, c.sky.clear(x1, to, -0.1, 0.1, 0.8, span.below));
        break;
      }
      case Span::pedal:
        drawPedal(c, plan, span, x1, std::max(x1, x2));
        break;
    }
  }

  static void drawOctave(Canvas& c, const Span& span, double x1, double x2,
                         bool ends) {
    const Glyph& g = *span.sign;
    // Room for the sign and some of the line.
    x2 = std::max(x2, x1 + g.right + 0.8);
    const double y = c.sky.clear(x1, x2, g.top, g.bottom, 0.5, span.below);
    glyph(c, g, x1, y);
    const double at = span.below ? y : y + g.top;
    line(c, x1 + g.right + 0.3, at, x2, at, octaveLineThickness, kNoNote, 0.5);
    if (ends) {
      line(c, x2, at, x2, at + (span.below ? -0.8 : 0.8), octaveLineThickness);
    }
    c.sky.add(x1, x2, at - 0.1, at + 0.1);
  }

  static void drawHairpin(Canvas& c, const Span& span, double x1, double x2,
                          bool starts, bool ends) {
    const double half = 0.75;
    const double y = c.sky.clear(x1, x2, -half, half, span.below ? 0.6 : 0.5,
                                 span.below);
    // A half-open end shows it goes on.
    double left = starts ? 0 : half / 3, right = half;
    if (span.kind == Span::diminuendo) {
      left = half;
      right = ends ? 0 : half / 3;
    }
    line(c, x1, y - left, x2, y - right, hairpinThickness);
    line(c, x1, y + left, x2, y + right, hairpinThickness);
    c.sky.add(x1, x2, y - half, y + half);
  }

  void drawMeasureNumber(Canvas& c, size_t measure, double x) {
    const std::string& number = e_.measures[measure].number;
    if (number.empty()) return;
    const double size = 1.7;
    const double width = measure_(number, TextStyle::measureNumber, size);
    text(c, number, x, c.sky.top(x, x + width) - 0.5, width, size,
         TextStyle::measureNumber);
  }

  void drawEnding(Canvas& c, const SystemPlan& plan, const Ending& e) {
    const bool starts = e.from >= plan.first;
    const bool ends = e.to < plan.last;
    const double x1 = !starts              ? entry(plan)
                      : plan.opens(e.from) ? plan.startOf(e.from) - kStartGap
                                           : plan.barOf(e.from - 1) + 0.2;
    const double x2 = (ends ? plan.barOf(e.to) : plan.end) - 0.1;
    const double size = 2;
    const double y = c.sky.top(x1, x2) - 2.2;
    const double w = repeatEndingLineThickness;
    line(c, x1, y, x2, y, w);
    c.sky.add(x1, x2, y, y + 1.8);
    if (starts) {
      line(c, x1, y, x1, y + 1.8, w);
      text(c, e.text, x1 + 0.5, y + 1.7,
           measure_(e.text, TextStyle::ending, size), size, TextStyle::ending);
    }
    if (ends && e.closed) line(c, x2, y, x2, y + 1.8, w);
  }

  /// Moves `x` past it, as drawSign does.
  void drawRehearsal(Canvas& c, const Direction& d, double& x) {
    const double size = 2.8;
    const double width = measure_(d.text, TextStyle::rehearsal, size);
    x = within(x, width + 1);
    const double y = c.sky.top(x, x + width + 1) - 1.2;
    text(c, d.text, x + 0.5, y, width, size, TextStyle::rehearsal);
    const double top = y - kAscent * size - 0.3, bottom = y + 0.5;
    const double w = textEnclosureThickness;
    line(c, x, top, x + width + 1, top, w);
    line(c, x, bottom, x + width + 1, bottom, w);
    line(c, x, top, x, bottom, w);
    line(c, x + width + 1, top, x + width + 1, bottom, w);
    c.sky.add(x, x + width + 1, top, bottom);
    x += width + 2;
  }

  void drawSign(Canvas& c, const Glyph& g, double& x) {
    x = within(x, g.right);
    glyph(c, g, x, c.sky.clear(x, x + g.right, g.top, g.bottom, 0.5, false));
    x += g.right + 0.8;
  }

  void drawTempo(Canvas& c, const Direction& d, double x) {
    const double size = 2.4;
    const double scale = 0.7;
    constexpr double kGap = 0.5;
    const Glyph& dot = glyphs::metAugmentationDot;
    std::vector<double> widths;
    size_t mark = 0;  // Where a metronome mark follows words.
    double width = 0;
    for (const TempoPiece& p : d.pieces) {
      if (mark == 0 && (p.note || p.text == "(")) mark = widths.size();
      widths.push_back(
          p.note ? (p.note->advance + (p.dotted ? dot.advance + 0.2 : 0)) * scale
                 : measure_(p.text, TextStyle::tempo, size));
      width += widths.back() + (widths.size() > 1 ? kGap : 0);
    }
    // A last system may be short of where the others end.
    const double room =
        std::max(end_, width_ - std::max(firstIndent_, indent_));
    const TempoPiece& first = d.pieces[0];
    const bool startsInWords = !first.note && first.text != "(";
    if (mark > 0 && startsInWords && width > room) {
      // Without room for both, the words go over the mark.
      Direction part = d;
      part.pieces.erase(part.pieces.begin(),
                        part.pieces.begin() + static_cast<std::ptrdiff_t>(mark));
      drawTempo(c, part, x);
      part.pieces.assign(d.pieces.begin(),
                         d.pieces.begin() + static_cast<std::ptrdiff_t>(mark));
      drawTempo(c, part, x);
      return;
    }
    x = within(x, width);
    const double y = c.sky.clear(x, x + width, -kAscent * size,
                                 kDescent * size, 0.5, false);
    for (size_t i = 0; i < widths.size(); ++i) {
      const TempoPiece& p = d.pieces[i];
      if (!p.note) {
        text(c, p.text, x, y, widths[i], size, TextStyle::tempo);
      } else {
        glyph(c, *p.note, x, y, scale);
        if (p.dotted) glyph(c, dot, x + (p.note->advance + 0.2) * scale, y, scale);
      }
      x += widths[i] + kGap;
    }
  }

  const Score::Impl& s_;
  const LayoutOptions& options_;
  const MeasureText& measure_;
  Engraving e_;
  const std::optional<PageSize> page_;
  const double left_;   // The margin of a page.
  const double width_;  // Of what is on a page, or of all.
  double highest_ = 0;  // Of the systems on pages, with the title.
  std::vector<std::vector<Written>> written_;  // By staff.
  /// Where the staves of a system are when they are as near as they may be.
  std::vector<double> nearest_{0};
  Layout out_;
  std::vector<Name> names_, shortNames_;  // By part shown.
  double firstIndent_ = 0, indent_ = 0;
  double brackets_ = 0;  // The room for them, in the indents.
  /// By group: its name, and that for the systems after the first.
  std::vector<std::pair<Name, Name>> groupNames_;
  /// How far before the staves they end, in the same two.
  std::pair<double, double> groupNamesAt_;
  /// The time of a verse's last syllable, by staff, side and verse.
  std::map<std::tuple<int, bool, int>, std::pair<size_t, Rational>>
      lastSyllable_;
  /// The times of all of them, and of where the line under one is said to end,
  /// which are true.
  std::map<std::tuple<int, bool, int>,
           std::map<std::pair<size_t, Rational>, bool>>
      verses_;
  double end_ = 0;  // Of the staff lines of the system being drawn.
  /// Syllables still held or to be continued where the last system ended, by
  /// staff and side, then verse.
  std::map<std::pair<int, bool>, std::map<int, Carried>> carried_;
};

}  // namespace

NoteId Layout::noteAt(double x, double y, double reach) const {
  NoteId best = kNoNote;
  double nearest = reach;
  for (const NoteBox& n : notes) {
    const double dx = std::max({n.x - x, x - n.x - n.width, 0.0});
    const double dy = std::max({n.y - y, y - n.y - n.height, 0.0});
    const double distance = std::hypot(dx, dy);
    if (distance <= nearest && (best == kNoNote || distance < nearest)) {
      nearest = distance;
      best = n.note;
    }
  }
  return best;
}

Place Layout::placeOf(int measure, double at) const {
  const auto system = std::partition_point(
      systems.begin(), systems.end(), [&](const SystemBox& s) {
        return s.measures.back().measure < measure;
      });
  if (measure < 0 || system == systems.end()) return {};
  const auto& moments =
      system->measures[static_cast<size_t>(
                           measure - system->measures.front().measure)]
          .moments;
  Place place{static_cast<int>(system - systems.begin()), moments.back().x};
  const auto next = std::partition_point(
      moments.begin(), moments.end(),
      [&](const Moment& m) { return m.at <= at; });
  if (next == moments.end()) return place;
  if (next == moments.begin()) {
    place.x = next->x;
    return place;
  }
  const Moment& before = *(next - 1);
  place.x = before.x + (at - before.at) / (next->at - before.at) *
                           (next->x - before.x);
  return place;
}

ScoreTime Layout::timeAt(double x, double y) const {
  const SystemBox* nearest = nullptr;
  double least = 0;
  for (const SystemBox& s : systems) {
    const double distance = std::max({s.top - y, y - s.bottom, 0.0});
    if (!nearest || distance < least) {
      nearest = &s;
      least = distance;
    }
  }
  if (!nearest) return {};
  const auto& measures = nearest->measures;
  auto measure = std::partition_point(
      measures.begin(), measures.end(),
      [&](const MeasureBox& m) { return m.x + m.width <= x; });
  if (measure == measures.end()) --measure;
  const auto& moments = measure->moments;
  const auto next =
      std::partition_point(moments.begin(), moments.end(),
                           [&](const Moment& m) { return m.x <= x; });
  if (next == moments.begin()) return {measure->measure, next->at};
  const Moment& before = *(next - 1);
  if (next == moments.end()) return {measure->measure, before.at};
  return {measure->measure, before.at + (x - before.x) / (next->x - before.x) *
                                            (next->at - before.at)};
}

std::optional<PageSize> pageSizeOf(const Score& score) {
  const auto page = score.impl()
                        .document.document_element()
                        .child("defaults")
                        .child("page-layout");
  // In tenths of a staff space.
  const auto read = [](pugi::xml_node e, const char* name) {
    const auto tenths = parseDecimal(trimmedText(e.child(name)));
    return tenths ? std::clamp(tenths->toDouble() / 10, 0.0, 1e6) : 0;
  };
  const auto margins = page.child("page-margins");
  const PageSize out{read(page, "page-width"),      read(page, "page-height"),
                     read(margins, "left-margin"),  read(margins, "top-margin"),
                     read(margins, "right-margin"), read(margins, "bottom-margin")};
  if (out.width <= 0 || out.height <= 0) return std::nullopt;
  return out;
}

Layout layOut(const Score& score, const LayoutOptions& options) {
  const MeasureText measure =
      [&](std::string_view text, TextStyle style, double size) {
        const double width = options.measureText
                                 ? options.measureText(text, style, size)
                                 : estimateWidth(text, size);
        return width > 0 ? std::min(width, 1e6) : 0;
      };
  Engraving engraving = engrave(score.impl(), options, measure);
  if (!options.page) {
    return Drawer(score.impl(), options, measure, std::move(engraving)).draw();
  }
  LayoutOptions with = options;
  // On wider paper the systems are others, and one may be higher still.
  for (int i = 0;; ++i) {
    Drawer drawer(score.impl(), with, measure, engraving);
    Layout out = drawer.draw();
    const auto larger = drawer.largerPage();
    if (!larger || i == 4) return out;
    with.page = larger;
  }
}

}  // namespace ismel
