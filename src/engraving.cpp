#include "engraving.h"

#include "flow_words.h"
#include "spacing.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>
#include <numeric>
#include <set>
#include <stdexcept>
#include <tuple>

namespace ismel {
namespace {

using pugi::xml_node;
using Impl = Score::Impl;

// In noteValues().
constexpr int kWhole = 3;
constexpr int kHalf = 4;
constexpr int kQuarter = 5;
/// Lines of lyrics, half of them for solfège.
constexpr int kMaxVerses = 40;
/// Hairpins, slurs and the like that may be open in a part at one time.
constexpr size_t kMaxOpen = 64;

const Glyph* clefGlyph(int octave, const Glyph& plain, const Glyph& down,
                       const Glyph& up, const Glyph& down2, const Glyph& up2) {
  switch (octave) {
    case 0: return &plain;
    case -1: return &down;
    case 1: return &up;
    case -2: return &down2;
    default: return &up2;
  }
}

ClefSign clefSign(const std::string& sign, int line, int octave) {
  using namespace glyphs;
  ClefSign s;
  if (sign == "percussion" || sign == "TAB" || sign == "none") {
    // display-step goes by a treble clef.
    s.percussion = true;
    s.y = 2;
    s.isTab = sign == "TAB";
    s.glyph = sign == "percussion" ? &unpitchedPercussionClef1
              : s.isTab            ? &tabClef
                                   : nullptr;
    return s;
  }
  int named = 32;  // The step the clef names: G4, F3 or C4.
  if (sign == "F") {
    named = 24;
    if (!line) line = 4;
    s.glyph = clefGlyph(octave, fClef, fClef8vb, fClef8va, fClef15mb, fClef15ma);
  } else if (sign == "C") {
    named = 28;
    if (!line) line = 3;
    s.glyph = clefGlyph(octave, cClef, cClef8vb, cClef, cClef, cClef);
  } else {
    if (!line) line = 2;
    s.glyph = clefGlyph(octave, gClef, gClef8vb, gClef8va, gClef15mb, gClef15ma);
  }
  line = std::clamp(line, 1, 5);
  s.y = 5 - line;
  s.topStep = named + 7 * octave + 2 * (5 - line);
  return s;
}

const Glyph* headGlyph(xml_node notehead, int type) {
  using namespace glyphs;
  const auto head = trimmedText(notehead);
  const std::string_view filled = attributeOf(notehead, "filled");
  if (filled == "yes") type = kQuarter;
  if (filled == "no") type = std::min<int>(type, kHalf);
  const auto pick = [&](const Glyph& whole, const Glyph& half,
                        const Glyph& black) {
    return type <= kWhole ? &whole : type == kHalf ? &half : &black;
  };
  if (head == "x" || head == "cross") {
    return pick(noteheadXWhole, noteheadXHalf, noteheadXBlack);
  }
  if (head == "circle-x") return &noteheadCircleX;
  if (head == "square" || head == "rectangle") {
    return pick(noteheadSquareWhite, noteheadSquareWhite, noteheadSquareBlack);
  }
  if (head == "diamond") {
    return pick(noteheadDiamondWhole, noteheadDiamondHalf,
                noteheadDiamondBlack);
  }
  if (head == "triangle") {
    return pick(noteheadTriangleUpWhole, noteheadTriangleUpHalf,
                noteheadTriangleUpBlack);
  }
  if (head == "slash") {
    return pick(noteheadSlashWhiteWhole, noteheadSlashWhiteHalf,
                noteheadSlashHorizontalEnds);
  }
  if (type < kWhole) return &noteheadDoubleWhole;
  return pick(noteheadWhole, noteheadHalf, noteheadBlack);
}

const Glyph* restGlyph(int type) {
  using namespace glyphs;
  static constexpr const Glyph* kRests[] = {
      &restMaxima, &restLonga, &restDoubleWhole, &restWhole, &restHalf,
      &restQuarter, &rest8th, &rest16th, &rest32nd, &rest64th, &rest128th,
      &rest256th, &rest512th, &rest1024th};
  return kRests[type];
}

struct Value {
  int type;
  int dots;
};

/// What to draw a note as: its written value, or without one the longest that
/// fits in its length.
Value valueOf(const NoteParts& note, const Rational& duration) {
  if (const auto type = noteValueIndex(trimmedText(note.type))) {
    return {static_cast<int>(*type), std::min(countFrom(note.dot), 4)};
  }
  const auto& values = noteValues();
  const Rational ratio = tupletRatio(note.timeModification);
  const Rational length =
      duration * Rational(ratio.denominator(), ratio.numerator());
  for (size_t i = 0; i < values.size(); ++i) {
    if (values[i].length > length) continue;
    const bool dotted = values[i].length * Rational(3, 2) <= length;
    return {static_cast<int>(i), dotted ? 1 : 0};
  }
  return {kQuarter, 0};
}

/// The most sharps or flats that a key signature is drawn with. What a key has
/// beyond that is written at the notes.
constexpr int kMostInKey = 7;

/// How a key signature alters each step, from A.
std::array<double, 7> altersOf(const std::optional<KeySignature>& key,
                               int most = 14) {
  static constexpr int kSharps[] = {5, 2, 6, 3, 0, 4, 1};  // F C G D A E B
  std::array<double, 7> out{};
  const int fifths = key ? std::clamp(key->fifths, -most, most) : 0;
  for (int i = 0; i < std::abs(fifths); ++i) {
    if (fifths > 0) {
      out[kSharps[i % 7]] += 1;
    } else {
      out[kSharps[6 - i % 7]] -= 1;
    }
  }
  return out;
}

const Glyph* accidentalFor(double alter) {
  using namespace glyphs;
  switch (std::clamp(static_cast<int>(std::lround(alter * 2)), -6, 6)) {
    case -6: return &accidentalTripleFlat;
    case -5:
    case -4: return &accidentalDoubleFlat;
    case -3: return &accidentalThreeQuarterTonesFlatZimmermann;
    case -2: return &accidentalFlat;
    case -1: return &accidentalQuarterToneFlatStein;
    case 1: return &accidentalQuarterToneSharpStein;
    case 2: return &accidentalSharp;
    case 3: return &accidentalThreeQuarterTonesSharpStein;
    case 4:
    case 5: return &accidentalDoubleSharp;
    case 6: return &accidentalTripleSharp;
    default: return &accidentalNatural;
  }
}

const Glyph* markAccidental(const std::string& name) {
  using namespace glyphs;
  if (name == "sharp") return &accidentalSharp;
  if (name == "flat") return &accidentalFlat;
  if (name == "natural") return &accidentalNatural;
  if (name == "double-sharp" || name == "sharp-sharp") {
    return &accidentalDoubleSharp;
  }
  if (name == "flat-flat") return &accidentalDoubleFlat;
  return nullptr;
}

const Articulation* articulationOf(std::string_view name) {
  using namespace glyphs;
  static constexpr Articulation kAll[] = {
      {"accent", &articAccentAbove, &articAccentBelow},
      {"staccato", &articStaccatoAbove, &articStaccatoBelow, true},
      {"tenuto", &articTenutoAbove, &articTenutoBelow, true},
      {"strong-accent", &articMarcatoAbove, &articMarcatoBelow},
      {"staccatissimo", &articStaccatissimoAbove, &articStaccatissimoBelow},
      {"spiccato", &articStaccatissimoAbove, &articStaccatissimoBelow},
      {"soft-accent", &articSoftAccentAbove, &articSoftAccentBelow},
      {"detached-legato", &articTenutoStaccatoAbove, &articTenutoStaccatoBelow},
  };
  const auto found =
      std::find_if(std::begin(kAll), std::end(kAll),
                   [&](const Articulation& a) { return name == a.name; });
  return found == std::end(kAll) ? nullptr : found;
}

/// The signs that stand above any chord.
const Glyph* playingSign(std::string_view name) {
  if (name == "up-bow") return &glyphs::stringsUpBow;
  if (name == "down-bow") return &glyphs::stringsDownBow;
  if (name == "harmonic" || name == "open-string") {
    return &glyphs::stringsHarmonic;
  }
  if (name == "stopped") return &glyphs::brassMuteClosed;
  if (name == "snap-pizzicato") return &glyphs::pluckedSnapPizzicatoAbove;
  if (name == "thumb-position") return &glyphs::stringsThumbPosition;
  return nullptr;
}

const Glyph* ornamentSign(std::string_view name) {
  if (name == "trill-mark") return &glyphs::ornamentTrill;
  if (name == "turn" || name == "delayed-turn") return &glyphs::ornamentTurn;
  if (name == "inverted-turn" || name == "delayed-inverted-turn") {
    return &glyphs::ornamentTurnInverted;
  }
  if (name == "mordent") return &glyphs::ornamentMordent;
  if (name == "inverted-mordent") return &glyphs::ornamentShortTrill;
  return nullptr;
}

const Glyph* fingerGlyph(char c) {
  using namespace glyphs;
  static constexpr const Glyph* kDigits[] = {
      &fingering0, &fingering1, &fingering2, &fingering3, &fingering4,
      &fingering5, &fingering6, &fingering7, &fingering8, &fingering9};
  switch (c) {
    case 'p': return &fingeringPLower;
    case 'i': return &fingeringILower;
    case 'm': return &fingeringMLower;
    case 'a': return &fingeringALower;
    default: return c >= '0' && c <= '9' ? kDigits[c - '0'] : nullptr;
  }
}

const Glyph* stringGlyph(int string) {
  using namespace glyphs;
  static constexpr const Glyph* kStrings[] = {
      &guitarString0, &guitarString1, &guitarString2, &guitarString3,
      &guitarString4, &guitarString5, &guitarString6, &guitarString7,
      &guitarString8, &guitarString9};
  return string >= 1 && string <= 9 ? kStrings[string] : nullptr;
}

const Glyph* beatGlyph(const std::string& unit) {
  if (unit == "breve") return &glyphs::metNoteDoubleWhole;
  if (unit == "whole") return &glyphs::metNoteWhole;
  if (unit == "half") return &glyphs::metNoteHalfUp;
  if (unit == "eighth") return &glyphs::metNote8thUp;
  if (unit == "16th") return &glyphs::metNote16thUp;
  if (unit == "32nd") return &glyphs::metNote32ndUp;
  if (unit == "64th") return &glyphs::metNote64thUp;
  if (unit == "128th") return &glyphs::metNote128thUp;
  if (unit == "256th") return &glyphs::metNote256thUp;
  if (unit == "512th") return &glyphs::metNote512thUp;
  if (unit == "1024th") return &glyphs::metNote1024thUp;
  return &glyphs::metNoteQuarterUp;
}

std::string alterText(xml_node alter) {
  const int n = std::clamp(intOf(alter).value_or(0), -2, 2);
  return std::string(static_cast<size_t>(std::abs(n)), n > 0 ? '#' : 'b');
}

/// How a quality is written: as letters, or as a sign and what follows it.
struct KindName {
  const char* letters;
  const char* sign;
  const char* rest;
};

const KindName* kindName(const std::string& kind) {
  static const std::map<std::string, KindName> kKinds =
      {
          {"major", {"", "\u25b3", ""}},
          {"minor", {"m", "\u2212", ""}},
          {"augmented", {"aug", "+", ""}},
          {"diminished", {"dim", "\u00b0", ""}},
          {"dominant", {"7", "", ""}},
          {"major-seventh", {"maj7", "\u25b3", "7"}},
          {"minor-seventh", {"m7", "\u2212", "7"}},
          {"diminished-seventh", {"dim7", "\u00b0", "7"}},
          {"augmented-seventh", {"aug7", "+", "7"}},
          {"half-diminished", {"m7b5", "\u00f8", ""}},
          {"major-minor", {"m(maj7)", "\u2212", "(\u25b37)"}},
          {"major-sixth", {"6", "", ""}},
          {"minor-sixth", {"m6", "\u2212", "6"}},
          {"dominant-ninth", {"9", "", ""}},
          {"major-ninth", {"maj9", "\u25b3", "9"}},
          {"minor-ninth", {"m9", "\u2212", "9"}},
          {"dominant-11th", {"11", "", ""}},
          {"major-11th", {"maj11", "\u25b3", "11"}},
          {"minor-11th", {"m11", "\u2212", "11"}},
          {"dominant-13th", {"13", "", ""}},
          {"major-13th", {"maj13", "\u25b3", "13"}},
          {"minor-13th", {"m13", "\u2212", "13"}},
          {"suspended-second", {"sus2", "", ""}},
          {"suspended-fourth", {"sus4", "", ""}},
          {"power", {"5", "", ""}},
      };
  const auto found = kKinds.find(kind);
  return found == kKinds.end() ? nullptr : &found->second;
}

bool startsWith(const std::string& s, const char* with) {
  return s.rfind(with, 0) == 0;
}

/// Whether a chord's text begins with a sign for its quality.
bool startsWithSign(const std::string& s) {
  for (const char* sign : {"-", "+", "\u2212", "\u25b3", "\u0394", "\u00b0",
                           "\u00f8", "\u00d8"}) {
    if (startsWith(s, sign)) return true;
  }
  // As in "o7", but not "omit".
  return startsWith(s, "o") &&
         (s.size() == 1 || !std::isalpha(static_cast<unsigned char>(s[1])));
}

/// A note added to a chord, changed or left out.
struct Degree {
  explicit Degree(xml_node e)
      : value(trimmedText(e.child("degree-value"))),
        type(trimmedText(e.child("degree-type"))),
        alter(alterText(e.child("degree-alter"))) {}

  std::string text() const {
    if (type == "subtract") return "omit" + value;
    return (type == "add" && alter.empty() ? "add" : "") + alter + value;
  }

  std::string value, type, alter;
};

/// Whether the text of a chord speaks of one of its degrees.
bool mentions(const std::string& text, const Degree& d) {
  const auto isDigit = [&](size_t i) {
    return i < text.size() && std::isdigit(static_cast<unsigned char>(text[i]));
  };
  for (size_t at = 0; !d.value.empty(); ++at) {
    at = text.find(d.value, at);
    if (at == std::string::npos) return false;
    if ((at > 0 && isDigit(at - 1)) || isDigit(at + d.value.size())) continue;
    // A seventh may be written by its distance from the major one.
    if (d.type != "subtract" && (d.alter.empty() || d.value == "7")) return true;
    if (d.type == "subtract") {
      if (text.find("omit") != std::string::npos ||
          text.find("no") != std::string::npos) {
        return true;
      }
    } else if (at > 0 &&
               std::strchr(d.alter[0] == '#' ? "#+" : "b-", text[at - 1])) {
      return true;
    }
  }
  return false;
}

/// The quality of a chord, and what its degrees add to that.
///
/// The file's own text for it cannot always be taken: some programs write less
/// than there is, as "4" for a sus4, and leave the rest to the degrees.
std::string qualityText(xml_node e) {
  const auto kindElement = e.child("kind");
  const auto kind = trimmedText(kindElement);
  const KindName* name = kindName(kind);
  std::string text;
  for (const char* c = kindElement.attribute("text").value(); *c; ++c) {
    if (*c == '^') {
      text += "\u25b3";
    } else {
      text += *c;
    }
  }
  std::vector<Degree> degrees;
  bool hidesDegrees = false;
  for (const auto d : e.children("degree")) {
    if (isPrinted(d)) {
      degrees.emplace_back(d);
    } else {
      hidesDegrees = true;
    }
  }

  std::string out;
  bool isOwn = true;  // The text.
  if (name && name->sign[0] && attributeOf(kindElement, "use-symbols") == "yes") {
    // The triangle of a minor chord is that of its seventh.
    const bool isSeventh = kind == "major-minor" &&
                           (startsWith(text, "\u25b3") || startsWith(text, "\u0394"));
    const bool hasSign = startsWithSign(text) && !isSeventh;
    out = (hasSign ? "" : name->sign) + (text.empty() ? name->rest : text);
  } else {
    const auto isNumber = [](const std::string& s) {
      return !s.empty() && std::isdigit(static_cast<unsigned char>(s[0]));
    };
    const bool saysLess = name && name->letters[0] && isNumber(text) &&
                          !isNumber(name->letters) &&
                          text.find("sus") == std::string::npos;
    const bool saysAll =
        std::all_of(degrees.begin(), degrees.end(),
                    [&](const Degree& d) { return mentions(text, d); });
    isOwn = !text.empty() && (!name || hidesDegrees || startsWithSign(text) ||
                              (saysAll && !saysLess));
    out = isOwn ? text : name ? name->letters : "";
  }

  // Without the parentheses, C with a flat ninth is C flat with a ninth.
  std::string more;
  for (const Degree& d : degrees) {
    if (isOwn && mentions(text, d)) continue;
    if (d.type == "add" && d.value == "7" && startsWith(out, "sus")) {
      out.insert(0, "7");
      continue;
    }
    more += (more.empty() ? "(" : ",") + d.text();
  }
  return more.empty() ? out : out + more + ")";
}

std::string harmonyText(xml_node e) {
  const auto root = e.child("root");
  if (!root) return {};
  if (trimmedText(e.child("kind")) == "none") return "N.C.";
  std::string out = trimmedText(root.child("root-step")) +
                    alterText(root.child("root-alter")) + qualityText(e);
  if (const auto bass = e.child("bass")) {
    out += "/" + trimmedText(bass.child("bass-step")) +
           alterText(bass.child("bass-alter"));
  }
  return out;
}

/// Nothing but spaces, of the wider kinds too.
bool isBlank(std::string_view s) {
  for (size_t i = 0; i < s.size();) {
    if (s[i] == ' ') {
      ++i;
    } else if (s.substr(i, 2) == "\u00A0") {
      i += 2;
    } else if (s.substr(i, 3) == "\u3000") {
      i += 3;
    } else {
      return false;
    }
  }
  return true;
}

/// Sorts by measure, then time.
template <typename T>
void sortByTime(std::vector<T>& list) {
  std::stable_sort(list.begin(), list.end(), [](const T& a, const T& b) {
    return a.measure != b.measure ? a.measure < b.measure : a.at < b.at;
  });
}

class Reader {
 public:
  Reader(const Impl& score, const LayoutOptions& options,
         const MeasureText& measure)
      : s_(score), options_(options), measure_(measure) {}

  Engraving read() {
    findStaves();
    findGroups();
    if (out_.staves.empty()) return std::move(out_);
    // A small file can declare more than there is memory for.
    if (out_.staves.size() * s_.measureLengths.size() > 1'000'000) {
      throw std::length_error("too many staves and measures");
    }
    readClefs();
    findTabs();
    readMeasures();
    readOctaves();
    findVerseShifts();
    readChords();
    sortVerses();
    addSolfege();
    for (const PartStaves& part : out_.parts) {
      pairs_.push_back(pairsOf(s_, part.part));
    }
    findCrossBeams();
    for (size_t staff = 0; staff < out_.staves.size(); ++staff) {
      for (size_t m = 0; m < out_.measures.size(); ++m) finish(staff, m);
    }
    for (Chord& c : out_.chords) reach(c);
    readOthers();
    readMarks();
    joinRests();
    return std::move(out_);
  }

 private:
  bool shown(int part) const {
    const auto i = static_cast<size_t>(part);
    return i >= options_.parts.size() || options_.parts[i];
  }

  /// -1 for a staff that is not shown.
  int staffIndex(int part, int number) const {
    auto found = staffIndex_.find({part, number});
    if (found == staffIndex_.end()) found = staffIndex_.find({part, 1});
    return found == staffIndex_.end() ? -1 : found->second;
  }

  int staffOf(const Impl::Other& o) const {
    return staffIndex(o.part, ismel::staffOf(o.element));
  }

  void findStaves() {
    for (size_t p = 0; p < s_.parts.size(); ++p) {
      const int part = static_cast<int>(p);
      if (!shown(part)) continue;
      const int count = s_.parts[p].staffCount();
      out_.parts.push_back({part, out_.staves.size(),
                            out_.staves.size() + static_cast<size_t>(count) - 1});
      for (int n = 1; n <= count; ++n) {
        staffIndex_[{part, n}] = static_cast<int>(out_.staves.size());
        Staff staff;
        staff.part = part;
        staff.number = n;
        out_.staves.push_back(staff);
      }
    }
    for (const auto& o : s_.others) {
      for (const auto d : o.element.children("staff-details")) {
        const int staff =
            staffIndex(o.part, staffNumberOf(d).value_or(1));
        if (staff >= 0) readDetails(d, staff, o.measure);
      }
    }
    for (const Note& n : s_.notes) {
      const int staff = staffIndex(n.part, n.staff);
      if (staff >= 0 && !n.lyrics.empty()) out_.staves[staff].hasLyrics = true;
    }
  }

  void findGroups() {
    std::map<std::string, size_t> staves;  // Shown so far, by part's id.
    for (const PartStaves& p : out_.parts) staves[s_.parts[p.part].id] = p.last + 1;
    size_t next = 0;
    std::vector<std::pair<std::string, Group>> open;
    const auto list =
        s_.document.document_element().child("part-list").children();
    for (const auto e : list) {
      const std::string_view name = e.name();
      if (name == "score-part") {
        const auto found = staves.find(e.attribute("id").value());
        if (found != staves.end()) next = found->second;
      } else if (name == "part-group") {
        const auto number = numberOf(e);
        const std::string_view type = typeOf(e);
        const auto same = std::find_if(
            open.rbegin(), open.rend(),
            [&](const auto& g) { return g.first == number; });
        if (type == "start" && open.size() < 16) {
          open.push_back({number, groupFrom(e, next)});
        } else if (type == "stop" && same != open.rend()) {
          Group g = std::move(same->second);
          open.erase(std::next(same).base());
          if (g.symbol != Group::none || g.joinsBars) {
            out_.hasGroups = true;
          }
          if (next < g.first + 2 || out_.groups.size() > 1000) continue;
          g.last = next - 1;
          // Those that close first are the inner ones.
          if (g.symbol != Group::none) {
            for (const Group& inner : out_.groups) {
              if (inner.symbol != Group::none && inner.first <= g.last &&
                  g.first <= inner.last) {
                g.level = std::max(g.level, inner.level + 1);
              }
            }
          }
          out_.groups.push_back(std::move(g));
        }
      }
    }
  }

  static Group groupFrom(xml_node e, size_t first) {
    Group g;
    g.first = first;
    const auto symbol = trimmedText(e.child("group-symbol"));
    g.symbol = symbol == "bracket"  ? Group::bracket
               : symbol == "square" ? Group::square
               : symbol == "brace"  ? Group::brace
               : symbol == "line"   ? Group::line
                                    : Group::none;
    g.joinsBars = trimmedText(e.child("group-barline")) != "no" &&
                  static_cast<bool>(e.child("group-barline"));
    if (isPrinted(e.child("group-name"))) {
      g.name = trimmedText(e.child("group-name"));
    }
    g.abbreviation = trimmedText(e.child("group-abbreviation"));
    return g;
  }

  /// Measures that are as good as not there: a run of them becomes one rest.
  void joinRests() {
    const size_t count = out_.measures.size();
    std::vector<char> loud(count), starts(count + 1);
    const auto mark = [&](size_t m, const Rational& at) {
      (at.isZero() ? starts : loud)[m] = 1;
    };
    for (size_t s = 0; s < out_.staves.size(); ++s) {
      for (size_t m = 0; m < count; ++m) {
        const auto& all = out_.chordsOn[s][m];
        // Something is there, if only a sign for it or hidden notes.
        // A tablature under a staff shows no rests anyway.
        if ((all.empty() && !out_.blank[s][m] && !out_.staves[s].isSecond) ||
            std::any_of(all.begin(), all.end(), [&](int i) {
              const Chord& c = out_.chords[i];
              return !c.fillsMeasure || !c.graces.empty() ||
                     !c.afterGraces.empty() || !c.signs.empty() || c.breath ||
                     !c.lyrics.empty();
            })) {
          loud[m] = 1;
        }
        if (m > 0 && (out_.keys[s][m] != out_.keys[s][m - 1] ||
                      !sameTime(out_.times[s][m], out_.times[s][m - 1]))) {
          starts[m] = 1;
        }
      }
      for (const ClefChange& c : out_.clefs[s]) mark(c.measure, c.at);
    }
    for (const Direction& d : out_.directions) {
      mark(d.measure, d.at);
      if (d.kind == DirectionKind::harmony) loud[d.measure] = 1;
    }
    for (const Span& s : out_.spans) {
      mark(s.fromMeasure, s.from);
      loud[s.toMeasure] = 1;
    }
    for (const Ending& e : out_.endings) starts[e.from] = starts[e.to + 1] = 1;
    for (size_t m = 0; m < count; ++m) {
      if (out_.measures[m].end != Barline::single) starts[m + 1] = 1;
      if ((options_.fileBreaks && out_.measures[m].breaksBefore) ||
          out_.measures[m].gapBefore > 0) {
        starts[m] = 1;
      }
    }
    for (size_t m = 0; m < count;) {
      size_t end = m + 1;
      while (!loud[m] && end < count && !loud[end] && !starts[end]) ++end;
      if (end - m >= 2) {
        out_.measures[m].startsRun = true;
        for (size_t i = m; i < end; ++i) {
          out_.measures[i].run = static_cast<int>(end - m);
          if (i + 1 < end) out_.measures[i].end = Barline::none;
        }
      }
      m = end;
    }
  }

  void readDetails(xml_node d, int staff, size_t measure) {
    if (const auto lines = d.child("staff-lines")) {
      lines_[staff] = intOf(lines).value_or(5);
      out_.staves[staff].lines = std::clamp(lines_[staff], 1, 6);
    }
    for (const auto t : d.children("staff-tuning")) {
      const auto step = trimmedText(t.child("tuning-step"));
      const auto octave = intOf(t.child("tuning-octave"));
      if (step.size() != 1 || step[0] < 'A' || step[0] > 'G' || !octave) {
        continue;
      }
      Pitch p;
      p.step = step[0];
      p.octave = std::clamp(*octave, -1, 9);
      p.alter = std::clamp(intOf(t.child("tuning-alter")).value_or(0), -3, 3);
      tunings_[{staff, t.attribute("line").as_int()}][measure] = p.midi();
    }
    if (const auto capo = intOf(d.child("capo"))) {
      capos_[staff][measure] = std::clamp(*capo, 0, 24);
    }
  }

  /// Whether a staff is a tablature goes by its first clef.
  void findTabs() {
    for (size_t i = 0; i < out_.staves.size(); ++i) {
      Staff& staff = out_.staves[i];
      staff.isTab = out_.clefs[i].front().clef.isTab;
      if (!staff.isTab) continue;
      const auto given = lines_.find(static_cast<int>(i));
      staff.lines =
          given == lines_.end() ? 6 : std::clamp(given->second, 2, 12);
      staff.height = (staff.lines - 1) * kStringSteps * 0.5;
      staff.isSecond =
          std::any_of(out_.staves.begin(), out_.staves.end(), [&](const Staff& x) {
            return x.part == staff.part &&
                   !out_.clefs[&x - out_.staves.data()].front().clef.isTab;
          });
      for (ClefChange& c : out_.clefs[i]) {
        if (!c.clef.isTab) continue;
        c.clef.y = staff.height / 2;
        if (c.clef.glyph && staff.lines < 5) c.clef.glyph = &glyphs::tabClef4;
      }
    }
  }

  void readMeasures() {
    out_.measures.resize(s_.measureLengths.size());
    for (size_t m = 0; m < out_.measures.size(); ++m) {
      out_.measures[m].length = s_.measureLengths[m];
    }
    out_.columns.assign(out_.staves.size(), std::vector<std::vector<int>>(
                                                out_.measures.size()));
    out_.chordsOn = out_.columns;
    const size_t count = out_.measures.size();
    out_.keys.assign(out_.staves.size(), std::vector<int>(count));
    out_.times.assign(out_.staves.size(),
                      std::vector<const TimeSignature*>(count));
    for (size_t i = 0; i < out_.staves.size(); ++i) {
      const auto& measures = s_.parts[out_.staves[i].part].measures;
      for (size_t m = 0; m < count; ++m) {
        // A part may end before the others.
        if (m >= measures.size()) {
          if (m > 0) {
            out_.keys[i][m] = out_.keys[i][m - 1];
            out_.times[i][m] = out_.times[i][m - 1];
          }
          continue;
        }
        const Attributes& a = measures[m].attributes;
        const auto& key = a.keyFor(out_.staves[i].number);
        // Tablatures and percussion have none.
        if (out_.clefAt(static_cast<int>(i), m, Rational(0)).percussion) {
          out_.keys[i][m] = 0;
        } else if (!key || key->printed) {
          out_.keys[i][m] = key ? std::clamp(key->fifths, -kMostInKey, kMostInKey) : 0;
        } else if (m > 0) {
          out_.keys[i][m] = out_.keys[i][m - 1];
        }
        const bool timed =
            a.time && a.time->printed && !out_.staves[i].isSecond;
        out_.times[i][m] = timed ? &*a.time : nullptr;
        if (out_.measures[m].number.empty() && !measures[m].implicit) {
          out_.measures[m].number = measures[m].number;
        }
      }
    }
  }

  void readClefs() {
    out_.clefs.resize(out_.staves.size());
    for (size_t i = 0; i < out_.staves.size(); ++i) {
      const bool second = out_.staves[i].number == 2;
      out_.clefs[i].push_back(
          {0, Rational(0), clefSign(second ? "F" : "G", 0, 0)});
    }
    for (const auto& o : s_.others) {
      for (const auto c : o.element.children("clef")) {
        const auto at =
            staffIndex_.find({o.part, staffNumberOf(c).value_or(1)});
        const auto sign = trimmedText(c.child("sign"));
        if (at == staffIndex_.end() || sign.empty()) continue;
        ClefSign clef =
            clefSign(sign, intOf(c.child("line")).value_or(0),
                     std::clamp(intOf(c.child("clef-octave-change")).value_or(0),
                                -2, 2));
        if (!isPrinted(c)) clef.glyph = nullptr;
        out_.clefs[at->second].push_back({o.measure, o.at, clef});
      }
    }
    for (auto& list : out_.clefs) {
      sortByTime(list);
      std::vector<ClefChange> kept;
      for (const ClefChange& c : list) {
        if (!kept.empty() && kept.back().measure == c.measure &&
            kept.back().at == c.at) {
          kept.pop_back();
        }
        // One written again is no change.
        if (kept.empty() || kept.back().clef.glyph != c.clef.glyph ||
            kept.back().clef.topStep != c.clef.topStep) {
          kept.push_back(c);
        }
      }
      list = std::move(kept);
    }
  }

  // ---- Octave lines ---------------------------------------------------------

  struct Shift {
    size_t measure;
    Rational at;
    int steps;  // Down on the page.
  };

  /// Hairpins or octave lines not ended yet. The staff is that of the span.
  using OpenSpans = std::map<LineKey, Span>;

  static Span spanFrom(const Impl::Other& o, Span::Kind kind, int staff,
                       bool below) {
    Span s;
    s.kind = kind;
    s.staff = staff;
    s.fromMeasure = o.measure;
    s.from = o.at;
    s.below = below;
    return s;
  }

  /// Starts a span, unless more are open in the part than any score has: each
  /// is drawn on every system it crosses.
  static bool openSpan(OpenSpans& open, const LineKey& key, Span span) {
    const auto found = open.find(key);
    if (found != open.end()) {
      found->second = std::move(span);
      return true;
    }
    size_t count = 0;
    for (auto o = open.lower_bound({key.part, 0, ""});
         o != open.end() && o->first.part == key.part; ++o) {
      if (++count >= kMaxOpen) return false;
    }
    open.emplace(key, std::move(span));
    return true;
  }

  /// Ends a span. One that ends as a measure starts goes up to its bar line.
  void close(OpenSpans& open, const LineKey& key, const Impl::Other& o) {
    const auto found = lineEndedAt(open, key);
    if (found == open.end()) return;
    Span& s = found->second;
    s.toMeasure = o.measure;
    s.to = o.at;
    if (o.at.isZero() && o.measure > s.fromMeasure) {
      s.toMeasure = o.measure - 1;
      s.to = s_.measureLengths[s.toMeasure];
    }
    out_.spans.push_back(std::move(s));
    open.erase(found);
  }

  /// Notes under an 8va line stand an octave lower than their <pitch>.
  void readOctaves() {
    shifts_.resize(out_.staves.size());
    OpenSpans open;
    std::set<LineKey> restarted;
    for (const auto& o : s_.others) {
      const int staff = staffOf(o);
      if (staff < 0) continue;
      for (const auto t : o.element.children("direction-type")) {
        const auto e = t.child("octave-shift");
        const std::string_view type = typeOf(e);
        const LineKey key{o.part, staff, numberOf(e)};
        if (type == "stop") {
          const auto ended = lineEndedAt(open, key);
          if (ended == open.end()) continue;
          const Span& s = ended->second;
          // The end of the one before may be written after the next start.
          if (restarted.erase(ended->first) > 0 && s.fromMeasure == o.measure &&
              s.from == o.at) {
            continue;
          }
          shifts_[s.staff].push_back({o.measure, o.at, 0});
          close(open, key, o);
        } else if (type == "down" || type == "up") {
          const auto before = open.find(key);
          if (before != open.end()) {
            const Span& s = before->second;
            if (s.fromMeasure == o.measure && s.from == o.at) {
              open.erase(before);  // Written twice.
            } else {
              close(open, key, o);
              restarted.insert(key);
            }
          }
          const bool sharp = type == "down";  // The notes sound higher.
          const bool two = e.attribute("size").as_int(8) >= 15;
          Span s = spanFrom(o, Span::octave, staff, !sharp);
          s.sign = sharp ? (two ? &glyphs::quindicesimaAlta : &glyphs::ottavaAlta)
                         : (two ? &glyphs::quindicesimaBassaMb
                                : &glyphs::ottavaBassaVb);
          if (openSpan(open, key, std::move(s))) {
            shifts_[staff].push_back(
                {o.measure, o.at, (sharp ? 7 : -7) * (two ? 2 : 1)});
          }
        }
      }
    }
    // One without an end holds to the last note, and shows it.
    for (auto& [key, s] : open) {
      s.toMeasure = out_.measures.size() - 1;
      s.to = s_.measureLengths.back();
      out_.spans.push_back(std::move(s));
    }
    for (auto& list : shifts_) sortByTime(list);
  }

  int octaveShift(int staff, const Note& n) const {
    const auto m = static_cast<size_t>(n.measure);
    const auto& all = shifts_[staff];
    const auto next =
        std::partition_point(all.begin(), all.end(), [&](const Shift& s) {
          return s.measure < m || (s.measure == m && s.at <= n.onset);
        });
    return next == all.begin() ? 0 : std::prev(next)->steps;
  }

  // ---- Chords ---------------------------------------------------------------

  int stepFor(const Note& n, int staff) const {
    const auto& p = n.pitch ? n.pitch : n.displayPitch;
    if (!p) return 4;
    const ClefSign& clef =
        out_.clefAt(staff, static_cast<size_t>(n.measure), n.onset);
    const int step = clef.topStep - diatonicOf(*p) + octaveShift(staff, n);
    return std::clamp(step, -60, 70);
  }

  /// Where a sign stands for the measures before it. What is written under it
  /// is not drawn.
  void findRepeats() {
    const size_t count = out_.measures.size();
    out_.repeats.assign(out_.staves.size(), std::vector<char>(count));
    out_.blank.assign(out_.staves.size(), std::vector<char>(count, 1));
    hidden_ = out_.repeats;
    struct Open {
      size_t from;
      int length;
    };
    std::map<int, Open> open;
    const auto fill = [&](int staff, const Open& o, size_t end) {
      const auto step = static_cast<size_t>(o.length);
      for (size_t m = o.from; m + step <= end; m += step) {
        out_.repeats[staff][m] = static_cast<char>(o.length);
        if (step > 1) out_.measures[m + step / 2 - 1].goesOn = true;
        for (size_t i = m; i < m + step; ++i) {
          hidden_[staff][i] = 1;
          out_.blank[staff][i] = 0;
        }
      }
    };
    for (const auto& o : s_.others) {
      for (const auto style : o.element.children("measure-style")) {
        const auto e = style.child("measure-repeat");
        if (!e) continue;
        // For all staves of the part, or for one.
        for (size_t i = 0; i < out_.staves.size(); ++i) {
          const Staff& s = out_.staves[i];
          const int staff = static_cast<int>(i);
          if (s.part != o.part ||
              staffNumberOf(style).value_or(s.number) != s.number) {
            continue;
          }
          const auto before = open.find(staff);
          if (before != open.end()) {
            fill(staff, before->second, o.measure);
            open.erase(before);
          }
          const int length = intOf(e).value_or(1);
          if (std::string_view(typeOf(e)) == "start") {
            open[staff] = {o.measure, length == 2 || length == 4 ? length : 1};
          }
        }
      }
    }
    for (const auto& [staff, o] : open) fill(staff, o, count);
  }

  void readChords() {
    out_.chordOfNote.assign(s_.notes.size(), -1);
    out_.chords.reserve(s_.notes.size());
    // By layer, in the measure being read.
    std::map<int, std::vector<int>> graces;
    std::map<int, int> principal;
    const auto settle = [&] {
      for (const auto& [layer, list] : graces) {
        const auto before = principal.find(layer);
        if (before != principal.end()) {
          out_.chords[before->second].afterGraces = list;
          continue;
        }
        // Nothing to hang them on: they stand for themselves.
        for (const int g : list) {
          const Chord& c = out_.chords[g];
          out_.columns[c.staff][c.measure].push_back(g);
        }
      }
      graces.clear();
      principal.clear();
    };

    findRepeats();
    std::pair<int, int> measure{-1, -1};
    // The chord being read, by staff.
    std::vector<std::pair<int, int>> current;
    const auto join = [&] {
      if (current.size() > 1) spread(current);
      current.clear();
    };
    for (size_t i = 0; i < s_.notes.size(); ++i) {
      const Note& n = s_.notes[i];
      const int staff = staffIndex(n.part, n.staff);
      const bool moved = measure != std::pair<int, int>{n.part, n.measure};
      // The rest of a chord may be shown without its first note.
      if (!n.isChord || moved) join();
      if (moved) {
        settle();
        measure = {n.part, n.measure};
      }
      if (staff < 0) continue;
      const auto m = static_cast<size_t>(n.measure);
      if (hidden_[staff][m]) continue;
      out_.blank[staff][m] = 0;
      if (!n.printed) continue;
      const NoteParts e(s_.elements[i]);
      const auto before =
          std::find_if(current.begin(), current.end(),
                       [&](const auto& c) { return c.first == staff; });
      if (before != current.end()) {
        addHead(out_.chords[before->second], n, e);
        out_.chordOfNote[i] = before->second;
        continue;
      }
      const int index = static_cast<int>(out_.chords.size());
      current.emplace_back(staff, index);
      readChord(out_.chords.emplace_back(), n, e, staff);
      out_.chordOfNote[i] = index;
      addTo(out_.chordsOn[staff][m], index);
      if (n.isGrace) {
        graces[n.layer].push_back(index);
        continue;
      }
      const auto waiting = graces.find(n.layer);
      if (waiting != graces.end()) {
        out_.chords[index].graces = waiting->second;
        graces.erase(waiting);
      }
      principal[n.layer] = index;
      addTo(out_.columns[staff][m], index);
    }
    join();
    settle();
  }

  /// One stem for a chord whose notes are on several staves, with the beams of
  /// its first note. They come in the order they were read.
  void spread(std::vector<std::pair<int, int>>& byStaff) {
    const Chord& first = out_.chords[byStaff.front().second];
    if (!first.hasStem) return;
    const int direction = first.writtenDirection < 0 ? -1 : 1;
    const auto beams = first.beams;  // Which it may lose here.
    std::sort(byStaff.begin(), byStaff.end());
    const int owner =
        direction > 0 ? byStaff.front().second : byStaff.back().second;
    for (const auto& [staff, index] : byStaff) {
      Chord& c = out_.chords[index];
      c.fixedDirection = direction;
      if (index == owner) {
        c.beams = beams;
      } else {
        c.beams = {};
        c.flags = 0;
        c.hasStem = false;
        out_.spread.push_back({owner, index});
      }
    }
  }

  /// The beams that go on from one staff to another, and the tremolos.
  void findCrossBeams() {
    if (out_.staves.size() == out_.parts.size()) return;
    const auto placeOf = [&](size_t i) {
      const Chord& c = out_.chords[i];
      return std::pair{out_.staves[c.staff].part, c.measure};
    };
    for (size_t i = 0; i < out_.chords.size();) {
      std::vector<int> all;
      for (const auto place = placeOf(i);
           i < out_.chords.size() && placeOf(i) == place; ++i) {
        all.push_back(static_cast<int>(i));
      }
      followBeams(all, [&](const std::vector<int>& g) { crossBeam(g, 0); });
    }

    for (const auto& pairs : pairs_) {
      for (const MarkPair& p : pairs) {
        if (std::string_view(p.start.name()) != "tremolo") continue;
        const int from = out_.chordOfNote[p.from];
        const int to = out_.chordOfNote[p.to];
        if (from < 0 || to < 0 || from == to) continue;
        const Chord& a = out_.chords[from];
        const Chord& b = out_.chords[to];
        const int strokes = drawnStrokes(p);
        if (a.crossBeam >= 0 || b.crossBeam >= 0) {
          if (a.crossBeam == b.crossBeam &&
              out_.crossBeams[a.crossBeam].chords.size() == 2) {
            out_.crossBeams[a.crossBeam].strokes = strokes;
          }
        } else if (a.hasStem && b.hasStem && a.measure == b.measure) {
          crossBeam({from, to}, strokes);
        }
      }
    }
  }

  /// Finds the groups that are beamed among chords of a measure, graces apart
  /// from the others. Those of a cross beam are passed over.
  template <typename F>
  void followBeams(const std::vector<int>& all, const F& onGroup) {
    std::map<std::pair<int, bool>, std::vector<int>> open;  // By layer.
    const auto close = [&](std::vector<int>& group) {
      if (group.size() >= 2) onGroup(group);
      group.clear();
    };
    for (const int i : all) {
      const Chord& c = out_.chords[i];
      const BeamPart part = c.beams[0];
      if (!c.hasStem || c.flags == 0 || part == BeamPart::none ||
          c.crossBeam >= 0) {
        continue;
      }
      auto& group = open[{c.layer, c.isGrace}];
      if (part == BeamPart::begin) close(group);
      group.push_back(i);
      if (part == BeamPart::end) close(group);
    }
    for (auto& [line, group] : open) close(group);
  }

  /// As many as there is a sign for.
  static int drawnStrokes(const MarkPair& tremolo) {
    return std::clamp(strokesOf(tremolo), 1, 5);
  }

  void crossBeam(std::vector<int> group, int strokes) {
    CrossBeam b;
    b.upper = b.lower = out_.chords[group[0]].staff;
    b.strokes = strokes;
    // The stems as written, 2 once they differ.
    int written = 0, fixed = 0;
    for (size_t k = 0; k < group.size(); ++k) {
      const Chord& c = out_.chords[group[k]];
      if (c.onTab) return;
      b.upper = std::min(b.upper, c.staff);
      b.lower = std::max(b.lower, c.staff);
      if (c.fixedDirection) fixed = c.fixedDirection;
      const int here = c.writtenDirection;
      written = k == 0 || written == here ? here : 2;
    }
    if (b.upper == b.lower) return;
    b.direction = fixed ? fixed : written == 2 ? 0 : written;
    std::stable_sort(group.begin(), group.end(), [&](int i, int j) {
      return out_.chords[i].onset < out_.chords[j].onset;
    });
    for (const int i : group) {
      Chord& c = out_.chords[i];
      c.crossBeam = static_cast<int>(out_.crossBeams.size());
      c.fixedDirection = b.direction          ? b.direction
                         : c.staff == b.upper ? -1
                                              : 1;
      if (!strokes) c.beamGroup = static_cast<int>(out_.beamGroups.size());
    }
    if (!strokes) out_.beamGroups.push_back(group);
    b.chords = std::move(group);
    out_.crossBeams.push_back(std::move(b));
  }

  void readChord(Chord& c, const Note& n, const NoteParts& e, int staff) {
    c.measure = static_cast<size_t>(n.measure);
    c.staff = staff;
    c.layer = n.layer;
    c.onset = n.onset;
    c.duration = n.duration;
    c.isRest = n.isRest;
    c.isGrace = n.isGrace;
    c.onTab = out_.staves[staff].isTab;
    c.slash = attributeOf(e.grace, "slash") == "yes";
    c.scale = n.isGrace || n.isCue ? kSmall : 1;
    const Value value = valueOf(e, n.duration);
    c.type = value.type;
    // The rhythm of a tablature is in its beams and flags.
    c.dots = c.onTab && !n.isRest ? 0 : value.dots;
    if (n.isRest && fillsMeasure(n, e)) {
      c.fillsMeasure = true;
      c.type = kWhole;
      c.dots = 0;
    }
    c.flags = std::max(0, c.type - kQuarter);
    const auto stem = trimmedText(e.stem);
    c.hasStem = !c.isRest && c.type >= (c.onTab ? kQuarter + 1 : kHalf) &&
                stem != "none";
    c.writtenDirection = stem == "up" ? 1 : stem == "down" ? -1 : 0;
    for (auto b = e.beam; b; b = b.next_sibling("beam")) {
      const int number = b.attribute("number").as_int(1);
      if (number < 1 || number > static_cast<int>(c.beams.size())) continue;
      const auto text = trimmedText(b);
      c.beams[number - 1] = text == "begin"           ? BeamPart::begin
                            : text == "continue"      ? BeamPart::middle
                            : text == "end"           ? BeamPart::end
                            : text == "forward hook"  ? BeamPart::hookRight
                            : text == "backward hook" ? BeamPart::hookLeft
                                                      : BeamPart::none;
    }
    addHead(c, n, e);
  }

  /// A rest that is as long as its measure may still be one of its own value, as
  /// in a pickup.
  bool fillsMeasure(const Note& n, const NoteParts& e) const {
    if (attributeOf(e.rest, "measure") == "yes") return true;
    const auto m = static_cast<size_t>(n.measure);
    if (!n.onset.isZero() || n.duration != s_.measureLengths[m]) return false;
    const auto type = trimmedText(e.type);
    if (type.empty() || type == "whole") return true;
    const auto& time =
        s_.parts[static_cast<size_t>(n.part)].measures[m].attributes.time;
    return time && time->length() == n.duration;
  }

  void addHead(Chord& c, const Note& n, const NoteParts& e) {
    const auto marks = marksFrom(e.notations);
    c.notes.push_back(n.id);
    Head h;
    h.id = n.id;
    h.glyph = n.isRest ? restGlyph(c.type) : headGlyph(e.notehead, c.type);
    h.step = n.isRest ? restStep(c.staff) : stepFor(n, c.staff);
    if (c.onTab && !n.isRest) {
      readFret(c, h, e.notehead, marks);
    } else if (e.notehead) {
      h.shown = trimmedText(e.notehead) != "none";
      if (h.shown && attributeOf(e.notehead, "parentheses") == "yes") {
        h.around = '(';
      }
    }
    if (e.accidental && isPrinted(e.accidental)) {
      h.asksSign = true;
      h.asksParens = attributeOf(e.accidental, "parentheses") == "yes" ||
                     attributeOf(e.accidental, "cautionary") == "yes";
    }
    for (const auto m : marks) {
      const std::string_view name = m.name();
      if (name == "tied" && typeOf(m) == std::string_view("let-ring")) {
        h.letsRing = true;
      }
      if (name == "non-arpeggiate") h.isBracketed = c.hasBracket = true;
    }
    const auto at = std::upper_bound(
        c.heads.begin(), c.heads.end(), h,
        [](const Head& a, const Head& b) { return a.step < b.step; });
    const int step = h.step;
    c.heads.insert(at, std::move(h));
    for (const auto m : marks) {
      if (std::strcmp(m.name(), "dynamics") == 0) {
        readDynamics(c, m);
      } else {
        readMark(c, m, step);
      }
    }
    for (size_t i = 0; i < n.lyrics.size(); ++i) {
      readLyric(c, n, static_cast<int>(i));
    }
  }

  /// Whether the part of a staff also has a tablature.
  bool hasTab(int staff) const {
    return std::any_of(out_.staves.begin(), out_.staves.end(),
                       [&](const Staff& s) {
                         return s.part == out_.staves[staff].part && s.isTab;
                       });
  }

  int restStep(int staff) const {
    const Staff& s = out_.staves[staff];
    // On a string, near the middle.
    return s.isTab ? (s.lines - 1) / 2 * kStringSteps : 4;
  }

  /// The place and text of a note on a tablature. Without a fret its text
  /// stays empty for findFrets(), and without a string its step below 0.
  void readFret(const Chord& c, Head& h, xml_node head,
                const std::vector<xml_node>& marks) const {
    h.glyph = &glyphs::noteheadBlack;
    h.step = -1;
    const auto shape = trimmedText(head);
    bool harmonic = false;
    for (const auto m : marks) {
      const std::string_view name = m.name();
      if (name == "string") {
        const int string = intOf(m).value_or(0);
        if (string >= 1 && string <= out_.staves[c.staff].lines) {
          h.step = (string - 1) * kStringSteps;
        }
      } else if (name == "fret") {
        const int fret = intOf(m).value_or(-1);
        if (fret >= 0 && fret < 100) h.fret = std::to_string(fret);
      } else if (name == "harmonic") {
        harmonic = true;
      } else if (name == "bend" && h.bends.size() < 8) {
        const auto alter = parseDecimal(trimmedText(m.child("bend-alter")));
        const double by = alter ? alter->toDouble() : 0;
        h.bends.push_back({m.child("release")    ? Bend::release
                           : m.child("pre-bend") ? Bend::before
                                                 : Bend::up,
                           std::min(std::abs(by), 24.0)});
      }
    }
    if (h.step < 0) h.fret.clear();
    if (shape == "x" || shape == "cross") {
      h.fret = "X";
    } else if (harmonic) {
      h.around = '<';
    } else if (attributeOf(head, "parentheses") == "yes") {
      h.around = '(';
    }
  }

  /// Values that hold from a measure on.
  using ByMeasure = std::map<size_t, int>;

  /// The value given last, or before there is one, the first.
  static int inForce(const ByMeasure& values, size_t measure) {
    const auto next = values.upper_bound(measure);
    return next == values.begin() ? next->second : std::prev(next)->second;
  }

  /// The sounding key of an open string, counted from the top.
  int openString(int staff, int string, size_t measure) const {
    const int lines = out_.staves[staff].lines;
    // Lines are counted from the bottom.
    const auto tuning = tunings_.find({staff, lines + 1 - string});
    if (tuning != tunings_.end()) return inForce(tuning->second, measure);
    static constexpr int kGuitar[] = {64, 59, 55, 50, 45, 40};
    static constexpr int kBass[] = {43, 38, 33, 28};
    if (lines < 5) return kBass[string - 1];
    return string <= 6 ? kGuitar[string - 1] : 40 - 5 * (string - 6);
  }

  void findFrets(const std::vector<int>& all) {
    for (size_t i = 0, end = 0; i < all.size(); i = end) {
      std::map<int, std::string> frets;
      for (end = i; end < all.size() && out_.chords[all[end]].onset ==
                                            out_.chords[all[i]].onset;
           ++end) {
        const Chord& c = out_.chords[all[end]];
        if (c.isRest || c.isGrace) continue;
        for (const Head& h : c.heads) {
          if (h.step >= 0) frets.emplace(h.step, h.fret);
        }
      }
      for (size_t k = i; k < end; ++k) {
        Chord& c = out_.chords[all[k]];
        if (c.isRest) continue;
        static const std::map<int, std::string> kNone;
        findFrets(c, c.isGrace ? kNone : frets);
        if (c.isGrace) continue;
        for (const Head& h : c.heads) frets.emplace(h.step, h.fret);
      }
    }
  }

  /// Finds a string and fret for the notes written without, as after a change
  /// of their pitch: the lowest fret on a string not taken. `others` has the
  /// frets of other voices at the time, by string.
  void findFrets(Chord& c, const std::map<int, std::string>& others) {
    std::set<int> taken;
    for (const Head& h : c.heads) {
      if (h.step >= 0) taken.insert(h.step);
    }
    const auto capo = capos_.find(c.staff);
    // One put on later does not count before.
    const int first = capo == capos_.end() || c.measure < capo->second.begin()->first
                          ? 0
                          : inForce(capo->second, c.measure);
    for (Head& h : c.heads) {
      const auto& key = s_.notes[static_cast<size_t>(h.id)].soundingKey;
      const int given = h.step;
      int lowest = 100;
      if (key && (h.fret.empty() || given < 0)) {
        // On a string of another voice only where there is no other.
        for (const bool any : {false, true}) {
          for (int string = 1; string <= out_.staves[c.staff].lines; ++string) {
            const int step = (string - 1) * kStringSteps;
            if (given >= 0 ? step != given : taken.count(step) > 0) continue;
            const int fret =
                *key - openString(c.staff, string, c.measure) - first;
            const auto other = others.find(step);
            if (!any && given < 0 && other != others.end() &&
                other->second != std::to_string(fret)) {
              continue;
            }
            if (fret >= 0 && fret < lowest) {
              lowest = fret;
              h.step = step;
            }
          }
          if (lowest < 100) break;
        }
      }
      if (h.step < 0) h.step = 0;
      taken.insert(h.step);
      if (h.fret.empty()) h.fret = lowest < 100 ? std::to_string(lowest) : "?";
      if (h.around == '<') h.fret = "<" + h.fret + ">";
      if (h.around == '(') h.fret = "(" + h.fret + ")";
      h.width = std::max(
          measure_(h.fret, TextStyle::fret, kFretSize * c.scale), 0.1);
    }
    std::stable_sort(c.heads.begin(), c.heads.end(),
                     [](const Head& a, const Head& b) { return a.step < b.step; });
  }

  static std::string dynamicsText(xml_node e) {
    std::string text;
    for (const auto d : e.children()) {
      if (d.type() != pugi::node_element) continue;
      text += std::strcmp(d.name(), "other-dynamics") == 0 ? trimmedText(d)
                                                           : d.name();
    }
    return text;
  }

  /// Dynamics written to a note.
  void readDynamics(const Chord& c, xml_node m) {
    if (out_.staves[c.staff].isSecond || !isPrinted(m)) return;
    Direction d;
    d.kind = DirectionKind::dynamics;
    d.staff = c.staff;
    d.measure = c.measure;
    d.at = c.onset;
    d.text = dynamicsText(m);
    d.below = attributeOf(m, "placement") != "above" &&
              !out_.staves[c.staff].hasLyrics;
    if (!d.text.empty()) addDirection(std::move(d));
  }

  void readMark(Chord& c, xml_node m, int step) const {
    const std::string_view name = m.name();
    const auto sign = [&](Sign::Kind kind, std::vector<const Glyph*> glyphs,
                          double scale = 1) {
      if (glyphs.empty() || c.signs.size() > 20) return false;
      const std::string_view placement = attributeOf(m, "placement");
      Sign s;
      s.kind = kind;
      s.glyphs = std::move(glyphs);
      s.side = placement == "above" ? 1 : placement == "below" ? -1 : 0;
      s.step = step;
      s.scale = scale;
      // Written to each note of a chord, but one of it.
      if (kind != Sign::finger && kind != Sign::string &&
          std::any_of(c.signs.begin(), c.signs.end(), [&](const Sign& x) {
            return x.glyphs == s.glyphs;
          })) {
        return false;
      }
      c.signs.push_back(std::move(s));
      return true;
    };
    if (name != "arpeggiate" && out_.staves[c.staff].isSecond) return;
    if (const Articulation* g = articulationOf(name)) {
      if (std::find(c.articulations.begin(), c.articulations.end(), g) ==
          c.articulations.end()) {
        c.articulations.push_back(g);
      }
    } else if (name == "fermata") {
      const bool below =
          typeOf(m) == std::string_view("inverted");
      sign(Sign::fermata,
           {below ? &glyphs::fermataBelow : &glyphs::fermataAbove});
    } else if (name == "breath-mark") {
      c.breath = &glyphs::breathMarkComma;
    } else if (name == "caesura") {
      c.breath = &glyphs::caesura;
    } else if (name == "arpeggiate") {
      c.arpeggio = true;
    } else if (name == "plop" || name == "scoop") {
      if (!c.isGrace) c.slideIn = name == "plop" ? 1 : -1;
    } else if (name == "doit" || name == "falloff") {
      c.slideOut = name == "doit" ? 1 : -1;
    } else if (const Glyph* o = ornamentSign(name)) {
      if (sign(Sign::ornament, {o})) {
        c.signs.back().late = name.substr(0, 7) == "delayed";
      }
    } else if (name == "accidental-mark") {
      for (auto s = c.signs.rbegin(); s != c.signs.rend(); ++s) {
        if (s->kind != Sign::ornament) continue;
        s->accidental = markAccidental(trimmedText(m));
        break;
      }
    } else if (name == "fingering" || name == "pluck") {
      std::vector<const Glyph*> letters;
      for (const char l : trimmedText(m)) {
        const Glyph* letter = fingerGlyph(l);
        if (letter && letters.size() < 4) letters.push_back(letter);
      }
      sign(Sign::finger, std::move(letters));
    } else if (name == "string") {
      // With its fret it is for the tablature beside.
      const Glyph* number = stringGlyph(intOf(m).value_or(0));
      if (number && !c.onTab && !(m.parent().child("fret") && hasTab(c.staff))) {
        sign(Sign::string, {number}, 0.75);
      }
    } else if (const Glyph* p = playingSign(name)) {
      if (!c.onTab || name != "harmonic") sign(Sign::playing, {p});
    } else if (name == "tremolo") {
      const std::string_view type = typeOf(m);
      if (type.empty() || type == "single") {
        c.tremolo = std::clamp(intOf(m).value_or(3), 0, 5);
      }
    }
  }

  /// The text to draw for a lyric. The host is asked once for each.
  const std::string& shownText(const Note& n, int index) {
    const std::string& written = n.lyrics[static_cast<size_t>(index)].text;
    if (!options_.lyricText || written.empty()) return written;
    const auto [at, isNew] = shownTexts_.try_emplace({n.id, index});
    if (isNew) {
      auto other = options_.lyricText(n.id, index, written);
      at->second = other ? std::move(*other) : written;
    }
    return at->second;
  }

  /// Two voices of a staff may have their words under one verse label. Where
  /// these differ at some time, those of the lower voice go a line down.
  void findVerseShifts() {
    using Voices = std::map<std::string, std::string, VoiceBefore>;
    std::map<std::tuple<int, int, Rational, std::string, bool>, Voices> sung;
    for (const Note& n : s_.notes) {
      if (n.lyrics.empty() || n.isGrace) continue;
      const int staff = staffIndex(n.part, n.staff);
      if (staff < 0) continue;
      for (size_t i = 0; i < n.lyrics.size(); ++i) {
        const Lyric& l = n.lyrics[i];
        if (!l.printed) continue;
        const std::string& text = shownText(n, static_cast<int>(i));
        if (text.empty()) continue;
        sung[{staff, n.measure, n.onset, l.number, l.above}].emplace(n.voice,
                                                                     text);
      }
    }
    // By staff and lower voice, in order: the voices it meets.
    std::map<int, std::map<std::string, std::set<std::string>, VoiceBefore>>
        meeting;
    for (const auto& [place, voices] : sung) {
      // Of as many as there may be lines for one label.
      auto last = voices.begin();
      for (int i = 0; i < 4 && last != voices.end(); ++i) ++last;
      for (auto a = voices.begin(); a != last; ++a) {
        for (auto b = std::next(a); b != last; ++b) {
          if (a->second != b->second) {
            meeting[std::get<0>(place)][b->first].insert(a->first);
          }
        }
      }
    }
    for (const auto& [staff, voices] : meeting) {
      for (const auto& [lower, uppers] : voices) {
        int shift = 1;
        for (const auto& upper : uppers) {
          const auto found = verseShifts_.find({staff, upper});
          if (found != verseShifts_.end()) {
            shift = std::max(shift, found->second + 1);
          }
        }
        verseShifts_[{staff, lower}] = std::min(shift, 3);
      }
    }
  }

  /// Verses are lines in the order their labels come, or by number where all
  /// have one.
  void sortVerses() {
    const auto isSpare = [](const std::string& s) {
      return !s.empty() && s.back() == '+';
    };
    std::map<int, std::vector<int>> places;  // By staff, then as they came.
    for (const auto& verses : verses_) {
      const int staff = verses.first;
      const std::vector<std::string>& labels = verses.second;
      const bool numbered =
          std::all_of(labels.begin(), labels.end(), [](const std::string& s) {
            return !s.empty() && s[0] >= '0' && s[0] <= '9' &&
                   s.find_first_not_of("0123456789+") == std::string::npos;
          });
      auto& spare = out_.staves[static_cast<size_t>(staff)].spareVerses;
      for (size_t i = 0; !numbered && i < labels.size(); ++i) {
        if (isSpare(labels[i])) spare.insert(static_cast<int>(i));
      }
      if (!numbered) continue;
      std::vector<size_t> order(labels.size());
      std::iota(order.begin(), order.end(), size_t{0});
      std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        return verseBefore(labels[a], labels[b]);
      });
      auto& place = places[staff];
      place.resize(order.size());
      for (size_t i = 0; i < order.size(); ++i) {
        place[order[i]] = static_cast<int>(i);
        if (isSpare(labels[order[i]])) spare.insert(static_cast<int>(i));
      }
    }
    for (Chord& c : out_.chords) {
      if (c.lyrics.empty()) continue;
      const auto found = places.find(c.staff);
      if (found == places.end()) continue;
      for (Syllable& s : c.lyrics) {
        s.verse = found->second[static_cast<size_t>(s.verse)];
      }
    }
  }

  void readLyric(Chord& c, const Note& n, int index) {
    const Lyric& lyric = n.lyrics[static_cast<size_t>(index)];
    if (!lyric.printed) return;
    Syllable s;
    s.above = lyric.above;
    s.text = shownText(n, index);
    if (s.text.empty() && !lyric.extend && !lyric.extendEnd) return;
    // Two of one label are still two lines.
    auto& verses = verses_[c.staff];
    auto number = lyric.number;
    const auto shift = verseShifts_.find({c.staff, n.voice});
    if (shift != verseShifts_.end()) {
      number.append(static_cast<size_t>(shift->second), '+');
    }
    for (;; number += '+') {
      const auto at = std::find(verses.begin(), verses.end(), number);
      if (at == verses.end() && verses.size() >= kMaxVerses / 2) return;
      s.verse = static_cast<int>(at - verses.begin());
      if (at == verses.end()) verses.push_back(number);
      if (std::none_of(c.lyrics.begin(), c.lyrics.end(), [&](const auto& x) {
            return x.verse == s.verse && x.above == s.above;
          })) {
        break;
      }
    }
    s.note = n.id;
    s.lyric = index;
    s.hyphen = lyric.syllabic == "begin" || lyric.syllabic == "middle";
    s.ends = s.text.empty() && lyric.extendEnd;
    s.extend = lyric.extend && !s.ends;
    if (!s.text.empty()) {
      s.width = widthOf(s);
    }
    c.lyrics.push_back(std::move(s));
  }

  double widthOf(const Syllable& s) const {
    return measure_(s.text, s.style, kLyricSize * lyricScaleOf(options_));
  }

  // ---- Solfège --------------------------------------------------------------

  /// Names the highest note that each chord strikes.
  void addSolfege() {
    if (options_.solfege.size() != kSolfegeCount) return;
    const auto unnamed = unnamedStaves();
    struct Sung {
      Chord* chord;
      NoteId note;
      std::string text;
    };
    // By staff, then by voice.
    std::vector<std::map<std::string, std::vector<Sung>, VoiceBefore>> lines(
        out_.staves.size());
    std::vector<int> below(out_.staves.size());  // Lines of lyrics.
    for (Chord& c : out_.chords) {
      for (const Syllable& s : c.lyrics) {
        if (!s.above) below[c.staff] = std::max(below[c.staff], s.verse + 1);
      }
      if (c.isRest || c.isGrace || unnamed.count(c.staff)) continue;
      const Note* top = nullptr;
      for (const NoteId id : c.notes) {
        const Note& n = s_.notes[id];
        if (!n.pitch || n.isCue || !n.printed || n.tieStop) continue;
        if (!top || n.pitch->midi() > top->pitch->midi()) top = &n;
      }
      if (!top) continue;
      auto text = syllableOf(*top->pitch, out_.staves[c.staff], c.measure);
      if (text.empty()) continue;
      lines[c.staff][top->voice].push_back({&c, top->id, std::move(text)});
    }
    for (size_t staff = 0; staff < lines.size(); ++staff) {
      int verse = below[staff];
      for (auto& [voice, line] : lines[staff]) {
        if (verse >= kMaxVerses) break;
        for (Sung& x : line) {
          Syllable s;
          s.text = std::move(x.text);
          s.verse = verse;
          s.style = TextStyle::solfege;
          s.note = x.note;
          s.width = widthOf(s);
          x.chord->lyrics.push_back(std::move(s));
        }
        ++verse;
      }
      if (!lines[staff].empty()) out_.staves[staff].hasSolfege = true;
    }
  }

  struct VoiceBefore {
    bool operator()(const std::string& a, const std::string& b) const {
      return verseBefore(a, b);
    }
  };

  /// Those without pitches to name, or whose keys have no tonic to read.
  std::set<int> unnamedStaves() const {
    std::set<int> out;
    for (size_t staff = 0; staff < out_.staves.size(); ++staff) {
      const auto& clefs = out_.clefs[staff];
      if (out_.staves[staff].isTab ||
          std::any_of(clefs.begin(), clefs.end(),
                      [](const ClefChange& c) { return c.clef.percussion; })) {
        out.insert(static_cast<int>(staff));
      }
    }
    std::set<int> keyless;
    for (const auto& o : s_.others) {
      for (const auto key : o.element.children("key")) {
        if (!key.child("fifths")) keyless.insert(o.part);
      }
    }
    for (size_t staff = 0; staff < out_.staves.size(); ++staff) {
      const int part = out_.staves[staff].part;
      if (keyless.count(part) || s_.parts[part].percussion) {
        out.insert(static_cast<int>(staff));
      }
    }
    return out;
  }

  std::string syllableOf(const Pitch& p, const Staff& staff, size_t m) const {
    const auto& key =
        s_.parts[staff.part].measures[m].attributes.keyFor(staff.number);
    const double alter = p.alter - altersOf(key)[p.step - 'A'];
    if (alter != std::round(alter) || std::abs(alter) > 2) return {};
    // Each fifth is four steps up. C is two steps above A.
    const int fifths = key ? key->fifths % 7 : 0;
    const int degree = floorMod(p.step - 'A' - 2 - 4 * fifths, 7);
    return options_.solfege[static_cast<size_t>(5 * degree) +
                            static_cast<size_t>(alter + 2)];
  }

  // ---- A measure of a staff -------------------------------------------------

  /// Works out all of a measure that does not depend on the spacing.
  void finish(size_t staff, size_t m) {
    auto& column = out_.columns[staff][m];
    auto& all = out_.chordsOn[staff][m];
    for (auto* list : {&column, &all}) {
      std::stable_sort(list->begin(), list->end(), [&](int a, int b) {
        return out_.chords[a].onset < out_.chords[b].onset;
      });
    }
    std::vector<int> layers;
    layers.reserve(column.size());
    for (const int i : column) layers.push_back(out_.chords[i].layer);
    std::sort(layers.begin(), layers.end());
    layers.erase(std::unique(layers.begin(), layers.end()), layers.end());
    const bool shared = layers.size() > 1;
    for (const int i : all) {
      Chord& c = out_.chords[i];
      c.shared = shared;
      if (shared) {
        const auto rank = std::lower_bound(layers.begin(), layers.end(), c.layer) -
                          layers.begin();
        c.direction = rank % 2 == 0 ? 1 : -1;
        if (c.isRest && c.onTab) {
          c.heads[0].step = c.direction > 0 ? 0 : (out_.staves[staff].lines - 1) * kStringSteps;
        } else if (c.isRest) {
          const Note& n = s_.notes[c.notes[0]];
          // On a line, or the rest would sit between two.
          c.heads[0].step = n.displayPitch ? stepFor(n, c.staff) & ~1
                            : c.direction > 0 ? 0
                                              : 8;
        }
      } else {
        const int written = drumStem(c);
        c.direction = c.isGrace || c.onTab ? 1
                      : written            ? written
                                           : directionFor(c.top(), c.bottom());
      }
      if (c.fixedDirection) c.direction = c.fixedDirection;
    }
    if (out_.staves[staff].isTab) findFrets(all);
    for (const int i : all) sideSigns(out_.chords[i]);
    groupBeams(all);
    writeAccidentals(all, staff, m);
    for (const int i : all) arrange(out_.chords[i]);
    if (shared) keepApart(column);
    placeSigns(column);
    // The graces before or after a chord, which are not in the column.
    std::vector<int> placed = column;
    std::sort(placed.begin(), placed.end());
    for (const int i : all) {
      if (!std::binary_search(placed.begin(), placed.end(), i)) placeSigns({i});
    }
  }

  /// The way a drum's stem is written to point, or 0.
  int drumStem(const Chord& c) const {
    return s_.notes[c.notes[0]].pitch ? 0 : c.writtenDirection;
  }

  static int directionFor(int top, int bottom) {
    return bottom - 4 > 4 - top ? 1 : -1;
  }

  /// Which side the signs of a chord are on, in order from it outwards.
  void sideSigns(Chord& c) const {
    const Staff& staff = out_.staves[c.staff];
    const bool lower = c.shared && c.direction < 0;
    for (Sign& s : c.signs) {
      if (s.side) continue;
      if (s.kind == Sign::finger) {
        // The left hand's are below.
        s.side = lower || (staff.number == 2 && !staff.isTab) ? -1 : 1;
      } else if (s.kind == Sign::fermata) {
        s.side = lower || s.glyphs[0] == &glyphs::fermataBelow ? -1 : 1;
      } else {
        s.side = 1;
      }
    }
    for (Sign& s : c.signs) {
      if (s.kind != Sign::fermata) continue;
      s.glyphs[0] = s.side < 0 ? &glyphs::fermataBelow : &glyphs::fermataAbove;
    }
    std::stable_sort(c.signs.begin(), c.signs.end(),
                     [](const Sign& a, const Sign& b) {
                       if (a.kind != b.kind) return a.kind < b.kind;
                       if (a.side != b.side) return a.side > b.side;
                       // In the order of the notes, seen from the top.
                       return a.side > 0 ? a.step > b.step : a.step < b.step;
                     });
  }

  void groupBeams(const std::vector<int>& all) {
    followBeams(all, [&](const std::vector<int>& group) {
      int top = 1000, bottom = -1000, fixed = 0;
      // Drums can be written with a stem each way under one beam.
      const int written = drumStem(out_.chords[group[0]]);
      for (const int i : group) {
        if (out_.chords[i].fixedDirection) {
          fixed = out_.chords[i].fixedDirection;
        }
        top = std::min(top, out_.chords[i].top());
        bottom = std::max(bottom, out_.chords[i].bottom());
      }
      for (const int i : group) {
        Chord& c = out_.chords[i];
        c.beamGroup = static_cast<int>(out_.beamGroups.size());
        if (fixed) {
          c.direction = fixed;
        } else if (!c.shared && !c.isGrace && !c.onTab) {
          c.direction = written ? written : directionFor(top, bottom);
        }
      }
      out_.beamGroups.push_back(group);
    });
  }

  void writeAccidentals(const std::vector<int>& all, size_t staff, size_t m) {
    if (out_.staves[staff].isTab) return;
    const auto& measures = s_.parts[out_.staves[staff].part].measures;
    if (m >= measures.size()) return;
    const auto key =
        altersOf(measures[m].attributes.keyFor(out_.staves[staff].number),
                 kMostInKey);
    // By step: how a note there reads without a sign.
    std::map<int, double> now;
    for (const int i : all) {
      for (Head& h : out_.chords[i].heads) {
        const Note& n = s_.notes[h.id];
        if (!n.pitch) continue;
        const auto place =
            now.emplace(diatonicOf(*n.pitch), key[n.pitch->step - 'A']).first;
        const bool differs = std::abs(place->second - n.pitch->alter) > 0.01;
        // A tie over the bar line carries the accidental to its end, and no
        // further.
        const bool carried = n.tiedFrom != kNoNote &&
                             s_.notes[n.tiedFrom].measure != n.measure;
        if (carried && !h.asksSign) continue;
        if (differs || h.asksSign) {
          h.accidental = accidentalFor(n.pitch->alter);
          h.parens = !differs && h.asksParens;
        }
        place->second = n.pitch->alter;
      }
    }
  }

  /// Places the heads and dots around the stem.
  static void arrange(Chord& c) {
    if (c.isRest) {
      c.right = c.heads[0].glyph->right + dotsWidth(c);
      return;
    }
    if (c.onTab) {
      arrangeFrets(c);
      return;
    }
    // Of two notes a step apart, one goes to the other side of the stem.
    const double width = c.headWidth() - engraving::stemThickness;
    const int count = static_cast<int>(c.heads.size());
    bool aside = false;
    for (int k = 1; k < count; ++k) {
      const int i = c.direction > 0 ? count - 1 - k : k;
      const int before = c.direction > 0 ? i + 1 : i - 1;
      aside = !aside && std::abs(c.heads[i].step - c.heads[before].step) <= 1;
      if (aside) c.heads[i].x = c.direction > 0 ? width : -width;
    }
    double left = 0, right = 0;
    for (const Head& h : c.heads) {
      left = std::min(left, h.x);
      right = std::max(right, c.endOf(h));
      if (h.around) {
        left = std::min(left, h.x - headParens(c));
        right = std::max(right, c.endOf(h) + headParens(c));
      }
    }
    c.right = right + dotsWidth(c);
    // Drawn from after a flag, too.
    const bool letsRing = std::any_of(c.heads.begin(), c.heads.end(),
                                      [](const Head& h) { return h.letsRing; });
    if (c.hasStem && c.flags > 0 && c.beamGroup < 0 && c.direction > 0) {
      c.right = std::max(
          c.right, c.headWidth() + glyphs::flag8thUp.right * c.scale);
    }
    placeSlideOut(c, right + dotsWidth(c));
    if (letsRing) c.right += kRing;
    c.left = -left;
  }

  /// The width of one, beside a head.
  static double headParens(const Chord& c) {
    return glyphs::noteheadParenthesisLeft.right * c.scale;
  }

  /// Centers the frets where the heads would be.
  static void arrangeFrets(Chord& c) {
    const double middle = c.headWidth() / 2;
    double left = 0, right = c.headWidth();
    const Head* before = nullptr;
    for (Head& h : c.heads) {
      // Two on one string are a mistake, but both are shown.
      h.x = before && before->step == h.step ? c.endOf(*before) + 0.2
                                             : middle - h.width / 2;
      before = &h;
      left = std::min(left, h.x);
      right = std::max(
          right, c.endOf(h) + kBendWidth * static_cast<double>(h.bends.size()));
    }
    c.left = -left;
    c.right = right;
    if (c.hasStem && c.beamGroup < 0) {
      c.right = std::max(c.right, middle + glyphs::flag8thUp.right * c.scale);
    }
    placeSlideOut(c, right);
  }

  /// `right` is where the heads end, with their dots.
  static void placeSlideOut(Chord& c, double right) {
    if (!c.slideOut) return;
    // A doit goes up beside the flag.
    c.slideOutAt = (c.slideOut > 0 ? c.right : right) + kSlideGap;
    c.right = std::max(c.right, c.slideOutAt + kSlideWidth);
  }

  static double dotsWidth(const Chord& c) {
    return c.dots ? (0.15 + 0.65 * c.dots) * c.scale : 0;
  }

  /// Puts what stands before the chords at each time: their accidentals, then
  /// the slides into them and the arpeggios, each in one line. Leaves in
  /// `before` where graces may start.
  void placeSigns(const std::vector<int>& column) {
    std::vector<std::pair<Chord*, Head*>> heads;
    for (size_t i = 0, end = 0; i < column.size(); i = end) {
      const Rational& onset = out_.chords[column[i]].onset;
      heads.clear();
      for (; end < column.size() && out_.chords[column[end]].onset == onset;
           ++end) {
        Chord& c = out_.chords[column[end]];
        if (c.isRest) continue;
        for (Head& h : c.heads) heads.push_back({&c, &h});
      }
      placeAccidentals(heads);
      double edge = 0;
      bool arpeggio = false, slide = false;
      for (size_t k = i; k < end; ++k) {
        const Chord& c = out_.chords[column[k]];
        edge = std::max(edge, c.left - c.shift);
        arpeggio = arpeggio || c.arpeggio || c.hasBracket;
        slide = slide || c.slideIn;
      }
      if (slide) edge += kSlideWidth + kSlideGap;
      const double slideAt = edge;
      if (arpeggio) edge += 1.1;
      for (size_t k = i; k < end; ++k) {
        Chord& c = out_.chords[column[k]];
        c.slideInAt = slideAt + c.shift;
        if (c.slideIn) c.left = c.slideInAt;
        if (c.arpeggio || c.hasBracket) c.left = edge + c.shift;
        c.before = edge;
      }
    }
  }

  /// In columns to the left of the heads, the outer ones nearest.
  static void placeAccidentals(std::vector<std::pair<Chord*, Head*>>& heads) {
    if (std::none_of(heads.begin(), heads.end(),
                     [](const auto& head) { return head.second->accidental; })) {
      return;
    }
    const auto xOf = [](const auto& head) {
      return head.first->shift + head.second->x;
    };
    // Of two at one height, the sign of the one on the right is nearest, so
    // that the signs stand in the order of the heads.
    std::stable_sort(heads.begin(), heads.end(), [&](const auto& a, const auto& b) {
      return a.second->step != b.second->step ? a.second->step < b.second->step
                                              : xOf(a) > xOf(b);
    });
    // How far left it is taken, from the column, by top and bottom. Many notes
    // have few heights.
    std::map<std::pair<double, double>, double> taken;
    const auto take = [&](double top, double bottom, double left) {
      const auto place = taken.emplace(std::pair(top, bottom), left).first;
      place->second = std::min(place->second, left);
    };
    std::map<const Chord*, double> edges;
    for (const auto& head : heads) {
      const auto& [c, h] = head;
      const double y = h->step * 0.5, half = 0.5 * c->scale;
      take(y - half, y + half, xOf(head));
      edges.emplace(c, c->shift - c->left);
    }
    const auto place = [&](Chord& c, Head& h) {
      if (!h.accidental) return;
      const double top = h.step * 0.5 + h.accidental->top * c.scale;
      const double bottom = h.step * 0.5 + h.accidental->bottom * c.scale;
      double width = h.accidental->right;
      if (h.parens) {
        width += glyphs::accidentalParensLeft.advance +
                 glyphs::accidentalParensRight.advance;
      }
      width *= c.scale;
      double right = edges[&c] - 0.2;
      for (const auto& [rows, left] : taken) {
        if (top < rows.second && rows.first < bottom) {
          right = std::min(right, left - 0.12);
        }
      }
      take(top, bottom, right - width);
      h.accidentalX = right - width - c.shift;
      c.left = std::max(c.left, -h.accidentalX);
    };
    // From the top and the bottom in turn, all of one height together.
    for (size_t a = 0, b = heads.size(), turn = 0; a < b; ++turn) {
      size_t from = a, to = b;
      if (turn % 2 == 0) {
        while (a < b && heads[a].second->step == heads[from].second->step) ++a;
        to = a;
      } else {
        while (b > a && heads[b - 1].second->step == heads[to - 1].second->step) --b;
        from = b;
      }
      for (size_t i = from; i < to; ++i) place(*heads[i].first, *heads[i].second);
    }
  }

  /// Moves rests off the notes of the other voices at their time, or anywhere
  /// in the measure where a rest fills it.
  void clearRests(const std::vector<int>& column) {
    for (size_t i = 0; i < column.size(); ++i) {
      Chord& rest = out_.chords[column[i]];
      if (!rest.isRest) continue;
      const auto meets = [&](const Chord& c) {
        return rest.fillsMeasure || c.onset == rest.onset;
      };
      const auto clear = [&](const Chord& c) {
        if (!c.isRest && c.direction != rest.direction) clearRest(rest, c);
      };
      for (size_t j = i; j-- > 0 && meets(out_.chords[column[j]]);) {
        clear(out_.chords[column[j]]);
      }
      for (size_t j = i + 1;
           j < column.size() && meets(out_.chords[column[j]]); ++j) {
        clear(out_.chords[column[j]]);
      }
    }
  }

  /// Up or down, by whole spaces, so that they do not touch.
  static void clearRest(Chord& rest, const Chord& other) {
    Head& h = rest.heads[0];
    const double by =
        0.3 +
        (rest.direction > 0
            ? h.step + h.glyph->bottom * 2 - (other.top() - 1)
            : other.bottom() + 1 - (h.step + h.glyph->top * 2));
    if (by > 0) h.step -= rest.direction * 2 * static_cast<int>(std::ceil(by / 2));
  }

  /// Moves the lower of two voices aside where their heads would meet.
  void keepApart(const std::vector<int>& column) {
    clearRests(column);
    for (size_t i = 0; i < column.size(); ++i) {
      for (size_t j = i + 1; j < column.size(); ++j) {
        Chord& a = out_.chords[column[i]];
        Chord& b = out_.chords[column[j]];
        // Nobody writes this many voices, but a broken file may.
        if (a.onset != b.onset || j - i > 16) break;
        if (a.direction == b.direction || a.isRest || b.isRest) continue;
        Chord& up = a.direction > 0 ? a : b;
        Chord& down = a.direction > 0 ? b : a;
        if (up.onTab) {
          if (shareString(up, down)) {
            down.shift = std::max(down.shift, up.right + 0.2 + down.left);
          }
          continue;
        }
        const int gap = down.top() - up.bottom();
        if (gap > 1 || (gap == 0 && shareHead(up, down))) continue;
        if (gap == 0) signBoth(up.heads.back(), down.heads.front());
        down.shift =
            std::max(down.shift, up.headWidth() + (gap == 1 ? 0 : 0.2));
      }
    }
    for (size_t i = 0; i < column.size(); ++i) {
      Chord& c = out_.chords[column[i]];
      // On a tablature the other one is past the slide already.
      if (!c.slideOut || c.onTab) continue;
      for (size_t j = i > 16 ? i - 16 : 0; j < column.size() && j <= i + 16; ++j) {
        const Chord& other = out_.chords[column[j]];
        if (other.onset == c.onset && other.shift > c.shift) slidePast(c, other);
      }
    }
  }

  /// Moves the slide out of a chord past the heads of one put to its right.
  static void slidePast(Chord& c, const Chord& shifted) {
    const int from = c.slideOut > 0 ? c.top() : c.bottom();
    const int to = from - c.slideOut * static_cast<int>(kSlideHeight * 2);
    const auto [top, bottom] = std::minmax(from, to);
    for (const Head& h : shifted.heads) {
      if (h.step < top - 1 || h.step > bottom + 1) continue;
      const double at = shifted.shift - c.shift + shifted.headWidth() +
                        dotsWidth(shifted) + kSlideGap;
      const double more = std::max(at - c.slideOutAt, 0.0);
      c.slideOutAt += more;
      c.right += more;
      return;
    }
  }

  /// Whether two chords have different frets on one string.
  static bool shareString(const Chord& a, const Chord& b) {
    for (const Head& x : a.heads) {
      for (const Head& y : b.heads) {
        if (x.step == y.step && x.fret != y.fret) return true;
      }
    }
    return false;
  }

  /// Makes one head with two stems of two notes that are the same.
  bool shareHead(Chord& up, Chord& down) const {
    if (up.heads.size() > 1 || down.heads.size() > 1 || up.dots != down.dots ||
        up.heads[0].glyph != down.heads[0].glyph ||
        alterOf(up.heads[0]) != alterOf(down.heads[0])) {
      return false;
    }
    // It has the accidental of either, and one without parentheses first.
    Head& kept = up.heads[0];
    Head& other = down.heads[0];
    if (other.accidental && (!kept.accidental || kept.parens)) {
      kept.accidental = other.accidental;
      kept.parens = other.parens;
    }
    other.accidental = nullptr;
    return true;
  }

  /// Where two voices have the same note sharp and natural, both are marked, or
  /// a sign would seem to be the other's.
  void signBoth(Head& a, Head& b) const {
    if (alterOf(a) == alterOf(b)) return;
    for (Head* h : {&a, &b}) {
      if (!h->accidental) h->accidental = accidentalFor(alterOf(*h));
    }
  }

  double alterOf(const Head& h) const {
    const auto& pitch = s_.notes[static_cast<size_t>(h.id)].pitch;
    return pitch ? pitch->alter : 0;
  }

  void reach(Chord& c) const {
    // Graces go before the other voices' signs too.
    c.before = c.graces.empty()
                   ? c.left - c.shift
                   : c.before + gracesWidth(out_, c.graces) + 0.2;
    c.after = c.shift + c.right + gracesWidth(out_, c.afterGraces);
  }

  // ---- Directions, bar lines and pairs --------------------------------------

  void readOthers() {
    OpenSpans wedges, dashes, pedals;
    std::map<int, std::pair<size_t, Rational>> lastName;  // By staff.
    std::optional<Ending> ending;
    int endingPart = -1;
    for (const auto& o : s_.others) {
      const std::string_view name = o.element.name();
      if (name == "barline") {
        // Alike in every part; often written with the endings in the first
        // only.
        readBarline(o);
        readBarlineSigns(o);
        const auto e = o.element.child("ending");
        if (!e || (endingPart >= 0 && endingPart != o.part)) continue;
        endingPart = o.part;
        const std::string_view type = typeOf(e);
        if (type == "start") {
          if (ending) out_.endings.push_back(*ending);
          auto text = trimmedText(e);
          if (text.empty()) text = numberOf(e) + ".";
          ending = Ending{o.measure, o.measure, text, false};
        } else if (ending) {
          ending->to = o.measure;
          ending->closed = type == "stop";
          out_.endings.push_back(*ending);
          ending.reset();
        }
      } else if (name == "print") {
        MeasureInfo& m = out_.measures[o.measure];
        const auto tenths = parseDecimal(trimmedText(
            o.element.child("measure-layout").child("measure-distance")));
        if (tenths) {
          m.gapBefore = std::max(
              m.gapBefore, std::clamp(tenths->toDouble() / 10, 0.0, 100.0));
        }
        if (attributeOf(o.element, "new-page") == "yes") m.turnsBefore = true;
        if (attributeOf(o.element, "new-system") == "yes" || m.turnsBefore) {
          m.breaksBefore = true;
        }
      } else if (name == "harmony") {
        const int staff = staffOf(o);
        const auto text = harmonyText(o.element);
        if (staff < 0 || text.empty() || !isPrinted(o.element)) continue;
        Direction d;
        d.kind = DirectionKind::harmony;
        d.width = measure_(text, TextStyle::harmony, kHarmonySize);
        d.staff = staff;
        d.measure = o.measure;
        d.at = o.at;
        if (d.at >= s_.measureLengths[o.measure]) {
          // An offset past the end, which would make the measure longer.
          const auto& column = out_.columns[staff][o.measure];
          d.at = column.empty() ? Rational(0) : out_.chords[column.back()].onset;
        }
        // Names stay in their order.
        auto& before = lastName[staff];
        if (before.first == o.measure) d.at = std::max(d.at, before.second);
        before = {o.measure, d.at};
        d.text = text;
        out_.directions.push_back(std::move(d));
      } else if (name == "direction") {
        readDirection(o, wedges);
        readLines(o, dashes, pedals);
      }
    }
    if (ending) out_.endings.push_back(*ending);
    for (auto& [key, pedal] : pedals) pressOnly(pedal);
    // Hidden, the first part lends the words that are for all to the first one
    // shown.
    std::set<std::pair<size_t, std::string>> jumps;
    if (!hiddenJumps_.empty()) {
      for (const Direction& d : out_.directions) {
        if (d.isJump) jumps.insert({d.measure, d.text});
      }
    }
    for (Direction& d : hiddenJumps_) {
      if (jumps.insert({d.measure, d.text}).second) addDirection(std::move(d));
    }
    joinDashes();
    joinBarlines();
  }

  void readBarlineSigns(const Impl::Other& o) {
    const bool left = attributeOf(o.element, "location") == "left";
    const bool isLast = o.measure + 1 >= out_.measures.size();
    for (const auto e : o.element.children()) {
      const std::string_view name = e.name();
      Direction d;
      if (name == "fermata") {
        d.kind = DirectionKind::fermata;
        d.staff = staffOf(o);
        if (d.staff < 0 || !isPrinted(e) || (left && o.measure == 0)) continue;
        // At the end of the measure before the line.
        d.measure = left ? o.measure - 1 : o.measure;
        d.at = s_.measureLengths[d.measure];
        d.below = typeOf(e) == std::string_view("inverted");
        if (d.below) {
          d.staff = lastStaffOf(d.staff);
          d.text = "below";  // Not the same as one above.
        }
      } else if (name == "segno" || name == "coda") {
        d.kind = name == "segno" ? DirectionKind::segno : DirectionKind::coda;
        // It is for the measure after the line.
        d.measure = left || isLast ? o.measure : o.measure + 1;
        if (!left && isLast) d.at = s_.measureLengths[d.measure];
        if (!isForAll(d.kind, o.part, d.measure, d.at)) continue;
        topSigns_.emplace(std::tuple{d.kind, d.measure, d.at}, o.part);
      } else {
        continue;
      }
      addDirection(std::move(d));
    }
  }

  /// The lowest staff of the part that a staff is of, tablatures aside.
  int lastStaffOf(int staff) const {
    const int part = out_.staves[staff].part;
    for (size_t i = static_cast<size_t>(staff) + 1; i < out_.staves.size(); ++i) {
      if (out_.staves[i].part != part || out_.staves[i].isTab) break;
      staff = static_cast<int>(i);
    }
    return staff;
  }

  /// What is for the whole score stands above the first staff shown. It is
  /// written in the first part, or in the first that has it.
  bool isForAll(DirectionKind kind, int part, size_t measure,
                const Rational& at) const {
    if (part == 0 || part == out_.staves[0].part) return true;
    const auto by = topSigns_.find({kind, measure, at});
    return by == topSigns_.end() || by->second == part;
  }

  /// Dashes go on from the words written at their start.
  void joinDashes() {
    std::map<std::tuple<int, size_t, Rational, bool>, int> words;
    for (size_t i = 0; i < out_.directions.size(); ++i) {
      const Direction& d = out_.directions[i];
      if (d.kind != DirectionKind::words) continue;
      words[{d.staff, d.measure, d.at, d.below}] = static_cast<int>(i);
    }
    // Words go to the dashes on their side first.
    for (const bool sameSide : {true, false}) {
      for (size_t i = 0; i < out_.spans.size(); ++i) {
        Span& s = out_.spans[i];
        if (s.kind != Span::dashes || s.afterWords) continue;
        const auto found = words.find(
            {s.staff, s.fromMeasure, s.from, s.below == sameSide});
        if (found == words.end()) continue;
        out_.directions[found->second].dashes = static_cast<int>(i);
        s.afterWords = true;
        words.erase(found);
      }
    }
  }

  void readBarline(const Impl::Other& o) {
    const auto style = trimmedText(o.element.child("bar-style"));
    const std::string_view repeat =
        attributeOf(o.element.child("repeat"), "direction");
    const std::string_view location = attributeOf(o.element, "location");
    if ((style.empty() && repeat.empty()) || location == "middle") return;
    const Barline b = repeat == "forward"      ? Barline::repeatStart
                      : repeat == "backward"   ? Barline::repeatEnd
                      : style == "light-light" ? Barline::doubled
                      : style == "light-heavy" ? Barline::final
                      : style == "heavy-light" ? Barline::heavyLight
                      : style == "dashed" || style == "dotted"
                          ? Barline::dashed
                      : style == "none" ? Barline::none
                                        : Barline::single;
    MeasureInfo& info = out_.measures[o.measure];
    // Another part may have the line without the repeat.
    const auto isLess = [&](Barline there) {
      return repeat.empty() &&
             (there == Barline::repeatStart || there == Barline::repeatEnd);
    };
    if (location != "left") {
      // One part may tell only that a line is there.
      const bool isPlain = b == Barline::single && info.end != Barline::none;
      if (!isLess(info.end) && !isPlain) info.end = b;
    } else if (b != Barline::single && !isLess(info.start)) {
      info.start = b;
    }
  }

  /// Between two measures there is one line, whichever side it is written on.
  void joinBarlines() {
    for (MeasureInfo& info : out_.measures) info.endAlone = info.end;
    for (size_t m = 1; m < out_.measures.size(); ++m) {
      Barline& end = out_.measures[m - 1].end;
      const Barline start = out_.measures[m].start;
      if (start == Barline::none) continue;
      if (end != Barline::repeatEnd) {
        // The start of a repeat is left to the next system.
        if (start != Barline::repeatStart) out_.measures[m - 1].endAlone = start;
        end = start;
      } else if (start == Barline::repeatStart) {
        end = Barline::repeatBoth;
      }
    }
  }

  void addDirection(Direction d) {
    // Written for every part, or for the first and a hidden one.
    const bool isNew =
        seen_.insert({d.kind, d.staff, d.measure, d.at, d.text}).second;
    if (isNew) out_.directions.push_back(std::move(d));
  }

  void readDirection(const Impl::Other& o, OpenSpans& wedges) {
    const int own = staffOf(o);
    const std::string_view placement = attributeOf(o.element, "placement");
    const bool lyrics = own >= 0 && out_.staves[own].hasLyrics;
    // Below the staff is the lyrics' place.
    const bool below = placement == "below" && !lyrics;
    const bool dynamicsBelow = placement != "above" && !lyrics;

    const auto sound = o.element.child("sound");
    bool isJump = sound.attribute("dacapo") || sound.attribute("dalsegno") ||
                  sound.attribute("tocoda") || sound.attribute("fine");
    if (!flowSignsOf(o.element).empty()) isJump = true;
    const auto add = [&](DirectionKind kind, std::string text,
                         std::vector<TempoPiece> pieces = {}) {
      const bool top = kind == DirectionKind::tempo ||
                       kind == DirectionKind::rehearsal ||
                       kind == DirectionKind::segno ||
                       kind == DirectionKind::coda;
      if (top && !isForAll(kind, o.part, o.measure, o.at)) return;
      if (top) topSigns_.emplace(std::tuple{kind, o.measure, o.at}, o.part);
      Direction d;
      d.kind = kind;
      d.staff = top ? 0 : std::max(own, 0);
      d.measure = o.measure;
      d.at = o.at;
      d.text = std::move(text);
      d.pieces = std::move(pieces);
      d.isJump = isJump && kind == DirectionKind::words;
      if (!top && own < 0) {
        if (d.isJump) hiddenJumps_.push_back(std::move(d));
        return;
      }
      d.below = !top && (kind == DirectionKind::dynamics ? dynamicsBelow : below);
      addDirection(std::move(d));
    };

    bool tempo = static_cast<bool>(o.element.child("sound").attribute("tempo"));
    for (const auto t : o.element.children("direction-type")) {
      if (t.child("metronome")) tempo = true;
    }
    tempo = tempo && isForAll(DirectionKind::tempo, o.part, o.measure, o.at);
    // One text, whatever pieces it is written in.
    std::string words;
    std::vector<TempoPiece> pieces;
    const auto endPiece = [&] {
      if (!isBlank(words)) pieces.push_back({onOneLine(words)});
      words.clear();
    };
    for (const auto t : o.element.children("direction-type")) {
      if (!words.empty()) words += ' ';
      for (const auto e : t.children()) {
        if (!isPrinted(e)) continue;
        const std::string_view name = e.name();
        if (name == "words") {
          const auto text = rawText(e);
          // A space may be left out between two words, but one letter or digit
          // alone is a part of a word: "D" and "olce", "1" and "st".
          const auto isLetter = [](char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
          };
          const size_t n = words.size();
          if (n > 1 && text.size() > 1 && isLetter(words[n - 1]) &&
              isLetter(words[n - 2]) && isLetter(text[0]) && isLetter(text[1])) {
            words += ' ';
          }
          words += text;
        } else if (name == "rehearsal") {
          add(DirectionKind::rehearsal, onOneLine(trimmedText(e)));
        } else if (name == "segno") {
          add(DirectionKind::segno, "");
        } else if (name == "coda") {
          add(DirectionKind::coda, "");
        } else if (name == "metronome") {
          const auto mark = metronomeOf(e);
          if (!tempo || mark.empty()) continue;
          endPiece();
          pieces.insert(pieces.end(), mark.begin(), mark.end());
        } else if (name == "dynamics") {
          const auto text = dynamicsText(e);
          if (!text.empty()) add(DirectionKind::dynamics, text);
        } else if (name == "wedge" && own >= 0) {
          readWedge(e, o, own, dynamicsBelow, wedges);
        }
      }
    }
    if (!tempo) {
      if (!isBlank(words)) add(DirectionKind::words, inLines(words));
      return;
    }
    endPiece();
    if (pieces.empty()) return;
    std::string text;  // To tell two apart by.
    for (const TempoPiece& p : pieces) {
      text += p.note ? std::to_string(p.note->code) + (p.dotted ? "." : "")
                     : p.text;
    }
    add(DirectionKind::tempo, std::move(text), std::move(pieces));
  }

  /// A note value and what it is equal to: a number, or another value.
  static std::vector<TempoPiece> metronomeOf(xml_node e) {
    std::vector<TempoPiece> out;
    for (const auto c : e.children()) {
      const std::string_view name = c.name();
      const auto text = trimmedText(c);
      if (name == "beat-unit" && !text.empty()) {
        if (!out.empty()) out.push_back({"="});
        out.push_back({"", beatGlyph(text)});
      } else if (name == "beat-unit-dot" && !out.empty()) {
        out.back().dotted = true;
      } else if (name == "per-minute" && !out.empty() && !text.empty()) {
        out.push_back({"= " + text});
      }
    }
    if (out.size() < 2) return {};
    if (attributeOf(e, "parentheses") == "yes") {
      out.insert(out.begin(), {"("});
      if (out.back().note) {
        out.push_back({")"});
      } else {
        out.back().text += ")";
      }
    }
    return out;
  }

  static std::string onOneLine(std::string s) {
    std::replace(s.begin(), s.end(), '\n', ' ');
    return inLines(s);
  }

  /// Without spaces around the lines, two together, or empty lines.
  static std::string inLines(const std::string& s) {
    std::string out;
    char between = 0;
    for (const char c : s) {
      if (c == '\n') {
        between = c;
      } else if (c == ' ' || c == '\t' || c == '\r') {
        if (!between) between = ' ';
      } else {
        if (between && !out.empty()) out += between;
        between = 0;
        out += c;
      }
    }
    return out;
  }

  void readLines(const Impl::Other& o, OpenSpans& dashes, OpenSpans& pedals) {
    const int staff = staffOf(o);
    if (staff < 0) return;
    const bool below = attributeOf(o.element, "placement") == "below" &&
                       !out_.staves[staff].hasLyrics;
    for (const auto t : o.element.children("direction-type")) {
      if (const auto e = t.child("dashes")) {
        const std::string_view type = typeOf(e);
        const LineKey key{o.part, staff, numberOf(e)};
        if (type == "start") {
          openSpan(dashes, key, spanFrom(o, Span::dashes, staff, below));
        } else if (type == "stop") {
          close(dashes, key, o);
        }
      }
      for (const auto e : t.children("pedal")) readPedal(e, o, staff, pedals);
    }
  }

  /// A pedal may be written without the end.
  void pressOnly(Span& pedal) {
    pedal.toMeasure = pedal.fromMeasure;
    pedal.to = pedal.from;
    pedal.line = false;
    pedal.sign = &glyphs::keyboardPedalPed;
    pedal.changes.clear();
    out_.spans.push_back(std::move(pedal));
  }

  void readPedal(xml_node e, const Impl::Other& o, int staff,
                 OpenSpans& pedals) {
    const std::string_view type = typeOf(e);
    const LineKey key{o.part, staff, numberOf(e)};
    const auto open = pedals.find(key);
    const bool isLine = open != pedals.end() && open->second.line;
    if (type == "change" && isLine) {
      open->second.changes.push_back({o.measure, o.at});
      return;
    }
    const bool startsHere = open != pedals.end() &&
                            open->second.fromMeasure == o.measure &&
                            open->second.from == o.at;
    if (type == "start" || type == "resume") {
      if (startsHere) return;
      if (isLine) {
        close(pedals, key, o);
        pressedAgain_.insert(key);
      } else if (open != pedals.end()) {
        pressOnly(open->second);
      }
    } else if (type == "stop" || type == "discontinue" || type == "change") {
      // The end of the one before may be written after the next start.
      const bool isLate = pressedAgain_.erase(key) > 0 && startsHere;
      if (isLate) return;
      close(pedals, key, o);
      if (type != "change") return;
    } else {
      return;  // "continue" says that it goes on.
    }
    Span s = spanFrom(o, Span::pedal, staff,
                      attributeOf(o.element, "placement") != "above");
    s.line = attributeOf(e, "line") == "yes" || type == "resume";
    if (attributeOf(e, "sign") == "yes" || !s.line) {
      s.sign = &glyphs::keyboardPedalPed;
    }
    openSpan(pedals, key, std::move(s));
  }

  void readWedge(xml_node e, const Impl::Other& o, int staff, bool below,
                 OpenSpans& wedges) {
    const std::string_view type = typeOf(e);
    const LineKey key{o.part, staff, numberOf(e)};
    if (type == "crescendo" || type == "diminuendo") {
      openSpan(wedges, key,
               spanFrom(o,
                        type == "crescendo" ? Span::crescendo : Span::diminuendo,
                        staff, below));
    } else if (type == "stop") {
      close(wedges, key, o);
    }
  }

  void readMarks() {
    for (const Note& n : s_.notes) {
      if (n.tiedFrom == kNoNote) continue;
      const int from = out_.chordOfNote[n.tiedFrom];
      const int to = out_.chordOfNote[n.id];
      if (s_.notes[n.tiedFrom].tiedTo != n.id) {
        if (to >= 0) out_.ties.push_back({to, to, n.id, n.id, 0, true});
      } else if (areJoined(from, to)) {
        out_.ties.push_back({from, to, n.tiedFrom, n.id, 0});
      }
    }
    for (const auto& pairs : pairs_) {
      const auto crowded = crowdedAmong(pairs);
      for (size_t i = 0; i < pairs.size(); ++i) {
        if (crowded[i]) continue;
        const MarkPair& p = pairs[i];
        const int from = out_.chordOfNote[p.from];
        const int to = out_.chordOfNote[p.to];
        if (!areJoined(from, to)) continue;
        const bool onOneStaff = out_.chords[from].staff == out_.chords[to].staff;
        const std::string_view name = p.start.name();
        const std::string_view placement = attributeOf(p.start, "placement");
        const int side = placement == "above"   ? 1
                         : placement == "below" ? -1
                                                : 0;
        if (name == "slur" && from != to) {
          out_.slurs.push_back({from, to, p.from, p.to, side});
        } else if ((name == "slide" || name == "glissando") && from != to) {
          out_.slides.push_back({from, to, p.from, p.to, 0});
          if (out_.chords[from].onTab) addTechnique(from, to, "sl.");
        } else if ((name == "hammer-on" || name == "pull-off") && from != to &&
                   out_.chords[from].onTab) {
          auto text = trimmedText(p.start);
          if (text.empty()) text = name == "hammer-on" ? "H" : "P";
          addTechnique(from, to, std::move(text));
        } else if (name == "wavy-line" && onOneStaff) {
          out_.trills.push_back({from, to, p.from, p.to, 0});
        } else if (name == "tremolo" && from != to) {
          const int beam = out_.chords[from].crossBeam;
          if (beam >= 0 && out_.crossBeams[beam].strokes) continue;
          out_.tremolos.push_back({from, to, drawnStrokes(p)});
        } else if (name == "tuplet") {
          addTuplet(p, from, to, side);
        }
      }
    }
  }

  /// Tells which pairs to leave out where more are open at a time than any score
  /// has: each is drawn on every system it crosses.
  std::vector<char> crowdedAmong(const std::vector<MarkPair>& pairs) const {
    std::vector<char> out(pairs.size());
    if (pairs.size() <= kMaxOpen) return out;
    const auto measureOf = [&](NoteId id) {
      return s_.notes[static_cast<size_t>(id)].measure;
    };
    std::vector<size_t> order(pairs.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
      return measureOf(pairs[a].from) < measureOf(pairs[b].from);
    });
    std::multiset<int> open;  // The measures that long ones end in.
    for (const size_t i : order) {
      const int from = measureOf(pairs[i].from), to = measureOf(pairs[i].to);
      if (to <= from + 1) continue;
      open.erase(open.begin(), open.lower_bound(from));
      if (open.size() >= kMaxOpen) {
        out[i] = 1;
      } else {
        open.insert(to);
      }
    }
    return out;
  }

  /// Whether both chords are shown, and what joins them can be drawn: not from
  /// a head to a fret.
  bool areJoined(int a, int b) const {
    if (a < 0 || b < 0) return false;
    const Chord& from = out_.chords[a];
    const Chord& to = out_.chords[b];
    return from.staff == to.staff ||
           (out_.staves[from.staff].part == out_.staves[to.staff].part &&
            !from.onTab && !to.onTab);
  }

  /// Written to each note of a chord, but one between two.
  void addTechnique(int from, int to, std::string text) {
    auto& texts = techniquesOf_[{from, to}];
    if (texts.insert(text).second) {
      out_.techniques.push_back({from, to, std::move(text)});
    }
  }

  void addTuplet(const MarkPair& p, int from, int to, int side) {
    Tuplet t;
    t.from = from;
    t.to = to;
    t.side = side;
    const Chord& first = out_.chords[from];
    const Chord& last = out_.chords[to];
    t.staff = first.staff;
    if (first.crossBeam >= 0) {
      const CrossBeam& b = out_.crossBeams[first.crossBeam];
      if (b.direction) {
        t.side = b.direction;
        t.staff = b.direction > 0 ? b.upper : b.lower;
      } else {
        // Away from the beam between the staves.
        t.side = -first.direction;
      }
    } else if (first.staff != last.staff) {
      if (!t.side) t.side = 1;
      t.staff = t.side > 0 ? std::min(first.staff, last.staff)
                           : std::max(first.staff, last.staff);
    }
    const std::string_view bracket = attributeOf(p.start, "bracket");
    if (attributeOf(p.start, "show-number") != "none") {
      // One within another has its own; the notes have that of both together.
      t.number =
          trimmedText(p.start.child("tuplet-actual").child("tuplet-number"));
      if (t.number.empty()) {
        t.number = trimmedText(s_.elements[p.from]
                                   .child("time-modification")
                                   .child("actual-notes"));
      }
    }
    if (t.number.empty() && bracket != "yes") return;
    // A beam over just these notes groups them already.
    const int group = out_.chords[from].beamGroup;
    t.bracket = bracket != "no" &&
                (t.number.empty() || group < 0 ||
                 out_.beamGroups[group].front() != from ||
                 out_.beamGroups[group].back() != to);
    out_.tuplets.push_back(std::move(t));
  }

  const Impl& s_;
  const LayoutOptions& options_;
  const MeasureText& measure_;
  Engraving out_;
  std::map<std::pair<int, int>, std::set<std::string>> techniquesOf_;
  std::vector<std::vector<MarkPair>> pairs_;  // By part.
  std::map<std::pair<int, int>, int> staffIndex_;  // By part and number.
  std::map<int, std::vector<std::string>> verses_;  // By staff.
  /// How many lines down the words of a voice are, by staff and voice.
  std::map<std::pair<int, std::string>, int> verseShifts_;
  std::map<std::pair<NoteId, int>, std::string> shownTexts_;
  std::vector<Direction> hiddenJumps_;
  // Of the staves that give them. A tuning is by line, from the bottom.
  std::map<int, int> lines_;
  /// The capo by staff, and the open strings by staff and line.
  std::map<int, ByMeasure> capos_;
  std::map<std::pair<int, int>, ByMeasure> tunings_;
  std::vector<std::vector<Shift>> shifts_;          // By staff.
  /// By staff, then measure: under the sign of a repeated measure.
  std::vector<std::vector<char>> hidden_;
  /// Pedal lines that ended where they were pressed again, without an end.
  std::set<LineKey> pressedAgain_;
  /// The part that wrote a sign for the whole score first.
  std::map<std::tuple<DirectionKind, size_t, Rational>, int> topSigns_;
  /// The directions there are.
  std::set<std::tuple<DirectionKind, int, size_t, Rational, std::string>>
      seen_;
};

}  // namespace

double lyricScaleOf(const LayoutOptions& options) {
  return std::clamp(options.lyricScale, 0.25, 4.0);
}

int diatonicOf(const Pitch& p) {
  // An octave starts at C.
  return p.octave * 7 + (p.step - 'A' + 5) % 7;
}

const ClefSign& Engraving::clefAt(int staff, size_t measure,
                                  const Rational& at) const {
  const auto& list = clefs[staff];
  const auto next = std::upper_bound(
      list.begin(), list.end(), measure, [&](size_t m, const ClefChange& c) {
        return m != c.measure ? m < c.measure : at < c.at;
      });
  return next == list.begin() ? list.front().clef : std::prev(next)->clef;
}

double gracesWidth(const Engraving& e, const std::vector<int>& graces) {
  double width = 0;
  for (const int g : graces) {
    width += e.chords[g].left + e.chords[g].right + kGraceGap;
  }
  return width;
}

Engraving engrave(const Score::Impl& score, const LayoutOptions& options,
                  const MeasureText& measure) {
  return Reader(score, options, measure).read();
}

}  // namespace ismel
