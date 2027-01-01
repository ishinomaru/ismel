#include "ismel/score.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <new>
#include <numeric>
#include <stdexcept>
#include <unordered_map>

#include "score_impl.h"

namespace ismel {
namespace {

/// Deeper than any MusicXML nests. pugixml frees a removed subtree
/// recursively, so an absurdly nested file could run the stack out later.
constexpr int kMaxDepth = 256;

/// A measure's content this close to the signature's length is that length:
/// a duration such as 0.3333 would otherwise shift every later measure.
const Rational& hair() {
  static const Rational value(1, 10000);
  return value;
}

/// Names of signatures longer than this are read past, as staves past kMaxStaff
/// are: every measure holds a copy of what is in force, which a hostile file
/// would make huge.
constexpr size_t kMaxLabel = 40;

std::string labelOf(pugi::xml_node e) {
  auto s = trimmedText(e);
  if (s.size() > kMaxLabel) s.clear();
  return s;
}

/// Rounds a half away from zero. Empty past a million, which nothing read as
/// an integer reaches and sums of which stay in an int.
std::optional<int> toInt(std::string_view s) {
  const auto d = parseDecimal(s);
  if (!d) return std::nullopt;
  const double v = std::round(d->toDouble());
  if (std::abs(v) > 1e6) return std::nullopt;
  return static_cast<int>(v);
}

/// The first continued-fraction convergent of `x` (>= 0) within `tolerance`.
Rational simplest(const Rational& x, const Rational& tolerance) {
  int64_t p0 = 0, q0 = 1, p1 = 1, q1 = 0;
  int64_t num = x.numerator(), den = x.denominator();
  while (true) {
    // A convergent's terms never pass those of `x`, so nothing overflows.
    const int64_t a = num / den;
    const int64_t p2 = a * p1 + p0;
    const int64_t q2 = a * q1 + q0;
    const Rational c(p2, q2);
    const int64_t rest = num % den;
    if (rest == 0 || (c - x).abs() <= tolerance) return c;
    p0 = p1;
    q0 = q1;
    p1 = p2;
    q1 = q2;
    num = den;
    den = rest;
  }
}

std::optional<TimeSignature> timeOf(pugi::xml_node e) {
  TimeSignature t;
  t.symbol = std::string(e.attribute("symbol").value()).substr(0, kMaxLabel);
  t.printed = isPrinted(e);
  if (e.child("senza-misura")) return t;
  std::string beats;
  for (const auto c : e.children()) {
    const std::string_view name = c.name();
    if (name == "beats") {
      beats = labelOf(c);
    } else if (name == "beat-type" && !beats.empty()) {
      const auto type = intOf(c);
      if (type && *type > 0 && t.groups.size() < 100) t.groups.push_back({beats, *type});
      beats.clear();
    }
  }
  if (t.groups.empty()) return std::nullopt;
  return t;
}

void merge(Attributes& a, pugi::xml_node e) {
  for (const auto c : e.children()) {
    const std::string_view name = c.name();
    if (name == "divisions") {
      const auto d = parseDecimal(trimmedText(c));
      if (d && *d > Rational(0)) a.divisions = *d;
    } else if (name == "staves") {
      a.staves = intOf(c).value_or(a.staves);
    } else if (name == "key") {
      const auto fifths = intOf(c.child("fifths"));
      std::optional<KeySignature> key;
      if (fifths) {
        key = KeySignature{*fifths, labelOf(c.child("mode")), isPrinted(c)};
      }
      const auto staff = staffNumberOf(c);
      if (staff && (*staff < 1 || *staff > kMaxStaff)) continue;
      if (staff) {
        a.staffKeys[*staff] = std::move(key);
      } else {
        a.staffKeys.clear();
        a.key = std::move(key);
      }
    } else if (name == "time") {
      if (auto t = timeOf(c)) a.time = std::move(t);
    } else if (name == "clef") {
      const auto sign = labelOf(c.child("sign"));
      const int staff = staffNumberOf(c).value_or(1);
      if (sign.empty() || staff < 1 || staff > kMaxStaff) continue;
      a.clefs[staff] =
          Clef{sign, intOf(c.child("line")),
               intOf(c.child("clef-octave-change")).value_or(0)};
    } else if (name == "transpose") {
      int semitones = intOf(c.child("chromatic")).value_or(0) +
                      12 * intOf(c.child("octave-change")).value_or(0);
      a.doubled = static_cast<bool>(c.child("double"));
      if (const auto twice = c.child("double")) {
        const std::string_view above = twice.attribute("above").value();
        semitones += above == "yes" ? 12 : -12;
      }
      const auto staff = staffNumberOf(c);
      if (staff && (*staff < 1 || *staff > kMaxStaff)) continue;
      if (!staff) a.transpose.clear();
      a.transpose[staff.value_or(0)] = semitones;
    }
  }
}

/// Whether Sibelius wrote the file, and not Dolet for it.
bool isFromSibelius(pugi::xml_node root) {
  const auto encoding = root.child("identification").child("encoding");
  for (const auto s : encoding.children("software")) {
    if (trimmedText(s).rfind("Sibelius", 0) == 0) return true;
  }
  return false;
}

/// Sibelius writes the octave of a clef such as the tenor's both into the
/// pitches and as a <transpose>. Whether that is so, which every staff of the
/// part then shows.
bool clefsTransposeAlready(const Attributes& a) {
  if (a.transpose.empty() || a.doubled) return false;
  for (int staff = 1; staff <= std::clamp(a.staves, 1, kMaxStaff); ++staff) {
    const auto clef = a.clefs.find(staff);
    const int octaves = clef == a.clefs.end() ? 0 : clef->second.octaveChange;
    if (octaves == 0 || a.transposeFor(staff) != 12 * octaves) return false;
  }
  return true;
}

/// A number of divisions, in whole notes.
Rational inWholeNotes(const Rational& d, const Rational& divisions) {
  return d * Rational(divisions.denominator(), divisions.numerator()) *
         Rational(1, 4);
}

/// Where a direction or chord symbol written at `pos` belongs.
Rational offsetFrom(const Rational& pos, pugi::xml_node e, const Attributes& a) {
  const auto offset = parseDecimal(trimmedText(e.child("offset")));
  if (!offset) return pos;
  const Rational at = pos + inWholeNotes(*offset, a.divisions);
  return at.isNegative() ? Rational(0) : at;
}

}  // namespace

std::optional<Pitch> pitchOf(pugi::xml_node e, const char* stepName,
                             const char* octaveName) {
  if (!e) return std::nullopt;
  const auto step = trimmedText(e.child(stepName));
  const auto octave = intOf(e.child(octaveName));
  if (step.size() != 1 || !octave) return std::nullopt;
  const char upper = step[0] >= 'a' ? static_cast<char>(step[0] - 32) : step[0];
  if (upper < 'A' || upper > 'G') return std::nullopt;
  const auto alter = parseDecimal(trimmedText(e.child("alter")));
  const double semitones = alter ? alter->toDouble() : 0;
  if (std::abs(semitones) > 1e6) return std::nullopt;
  return Pitch{upper, semitones, *octave};
}

namespace {

Lyric lyricOf(pugi::xml_node e) {
  Lyric l;
  const auto number = e.attribute("number");
  l.number = number ? number.value() : "1";
  for (const auto c : e.children()) {
    const std::string_view name = c.name();
    if (name == "text") {
      l.text += rawText(c);
    } else if (name == "elision") {
      const auto s = rawText(c);
      l.text += s.empty() ? "\xE2\x80\xBF" : s;
    }
  }
  // Of several syllables on a note, where the word stands at either end.
  const auto isIn = [](const std::string& s, const char* a, const char* b) {
    return s == a || s == b;
  };
  std::string last;
  for (const auto s : e.children("syllabic")) {
    last = trimmedText(s);
    if (l.syllabic.empty()) l.syllabic = last;
  }
  if (last != l.syllabic) {
    const bool goesOn = isIn(last, "begin", "middle");
    l.syllabic = isIn(l.syllabic, "middle", "end") ? (goesOn ? "middle" : "end")
                                                   : (goesOn ? "begin" : "single");
  }
  for (const auto x : e.children("extend")) {
    const bool ends = std::string_view(x.attribute("type").value()) == "stop";
    (ends ? l.extendEnd : l.extend) = true;
  }
  l.above = std::string_view(e.attribute("placement").value()) == "above";
  l.printed = isPrinted(e);
  return l;
}

/// The length a <type>, its <dot>s and <time-modification> show.
std::optional<Rational> notatedLength(const NoteParts& note) {
  const auto type = noteValueIndex(trimmedText(note.type));
  if (!type) return std::nullopt;
  return dotted(noteValues()[*type].length, countFrom(note.dot)) *
         tupletRatio(note.timeModification);
}

/// Gives each note of a measure its layer, and moves the grace notes that end
/// a layer onto the principal note before them.
///
/// `run` is the voice a note names, or the stretch between <backup>s when it
/// names none. `segment` counts the <backup>s before it.
class Layers {
 public:
  explicit Layers(std::vector<Note>& notes) : notes_(notes) {}

  void add(Note& n, const std::string& run, int segment) {
    const auto [found, isNew] = current_.try_emplace(run);
    State& s = found->second;
    // Backed up over, and on another staff: some exports number voices per
    // staff. A voice crossing staves goes on from where it is.
    if (isNew || (segment != s.segment && n.staff != s.staff &&
                  n.onset < s.end)) {
      s = {static_cast<int>(layers_.size()), segment, n.staff, {}};
      layers_.emplace_back();
    }
    s.segment = segment;
    s.staff = n.staff;
    s.end = std::max(s.end, n.onset + n.duration);
    n.layer = s.layer;
    Layer& layer = layers_[s.layer];
    if (n.isGrace) {
      layer.trailing.push_back(n.id);
    } else {
      layer.principal = n.id;
      layer.trailing.clear();
    }
  }

  /// At the end of the measure.
  void settle() {
    for (const Layer& layer : layers_) {
      if (layer.principal == kNoNote) continue;
      for (const NoteId g : layer.trailing) {
        notes_[g].onset = notes_[layer.principal].onset;
        notes_[g].isAfterGrace = true;
      }
    }
    current_.clear();
    layers_.clear();
  }

 private:
  struct State {
    int layer;
    int segment;
    int staff;
    Rational end;
  };
  struct Layer {
    NoteId principal = kNoNote;
    std::vector<NoteId> trailing;
  };
  std::vector<Note>& notes_;
  std::unordered_map<std::string, State> current_;
  std::vector<Layer> layers_;
};

/// Two times this close are the same: durations written as rounded decimals
/// do not always add up. Half the shortest note value.
const Rational& sameTime() {
  static const Rational value(1, 2048);
  return value;
}

bool isUtf8(std::string_view s) {
  for (size_t i = 0; i < s.size();) {
    // Most of a file is ASCII: eight at a time.
    uint64_t eight;
    if (i + sizeof eight <= s.size()) {
      std::memcpy(&eight, s.data() + i, sizeof eight);
      if ((eight & 0x8080808080808080) == 0) {
        i += sizeof eight;
        continue;
      }
    }
    const auto c = static_cast<unsigned char>(s[i]);
    const int more = c < 0x80             ? 0
                     : c >= 0xC2 && c < 0xE0 ? 1
                     : c >= 0xE0 && c < 0xF0 ? 2
                     : c >= 0xF0 && c < 0xF5 ? 3
                                             : -1;
    if (more < 0) return false;
    if (c == 0xED && i + 1 < s.size() &&
        static_cast<unsigned char>(s[i + 1]) >= 0xA0) {
      return false;  // A surrogate.
    }
    ++i;
    for (int k = 0; k < more; ++k, ++i) {
      if (i >= s.size() || (static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
        return false;
      }
    }
  }
  return true;
}

/// With U+FFFD for each byte that is not UTF-8.
std::string withoutBroken(std::string_view s) {
  std::string out;
  while (!s.empty()) {
    size_t n = 1;
    while (n <= 4 && n <= s.size() && !isUtf8(s.substr(0, n))) ++n;
    const bool isWhole = n <= 4 && n <= s.size();
    out += isWhole ? s.substr(0, n) : "\xEF\xBF\xBD";
    s.remove_prefix(isWhole ? n : 1);
  }
  return out;
}

/// Whether the document is not nested too deeply. Mends what character
/// references can make of a text, half of a surrogate pair such as &#xD800;,
/// where there may be any.
struct Check : pugi::xml_tree_walker {
  explicit Check(bool mends) : mends_(mends) {}

  bool for_each(pugi::xml_node& e) override {
    if (mends_) mend(e);
    return depth() < kMaxDepth;
  }

 private:
  static void mend(pugi::xml_node e) {
    if (!isUtf8(e.value())) e.set_value(withoutBroken(e.value()).c_str());
    for (auto a : e.attributes()) {
      if (!isUtf8(a.value())) a.set_value(withoutBroken(a.value()).c_str());
    }
  }

  const bool mends_;
};

struct StringWriter : pugi::xml_writer {
  std::string out;
  void write(const void* data, size_t size) override {
    out.append(static_cast<const char*>(data), size);
  }
};

}  // namespace

std::string_view trim(std::string_view s) {
  const auto isSpace = [](char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
  };
  while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
  while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
  return s;
}

std::string rawText(pugi::xml_node e) {
  std::string out;
  for (const auto c : e.children()) {
    if (c.type() == pugi::node_pcdata || c.type() == pugi::node_cdata) {
      out += c.value();
    }
  }
  return out;
}

std::string trimmedText(pugi::xml_node e) {
  return std::string(trim(rawText(e)));
}

std::optional<Rational> parseDecimal(std::string_view s) {
  s = trim(s);
  bool negative = false;
  if (!s.empty() && (s[0] == '-' || s[0] == '+')) {
    negative = s[0] == '-';
    s.remove_prefix(1);
  }
  const auto dot = s.find('.');
  const auto whole = s.substr(0, dot);
  auto frac = dot == std::string_view::npos ? std::string_view{}
                                            : s.substr(dot + 1);
  if (whole.empty() && frac.empty()) return std::nullopt;
  if (whole.size() > 15) return std::nullopt;
  const auto digits = [](std::string_view d) -> std::optional<int64_t> {
    int64_t v = 0;
    for (const char c : d) {
      if (c < '0' || c > '9') return std::nullopt;
      v = v * 10 + (c - '0');
    }
    return v;
  };
  // Past 9 places the rest is cut off, so the value lies in the unit of the
  // 9th place above what is kept: search around the middle of that unit. A
  // rounded value is off by at most half a unit either way.
  for (const char c : frac) {
    if (c < '0' || c > '9') return std::nullopt;
  }
  const bool cut = frac.size() > 9;
  if (cut) frac = frac.substr(0, 9);
  const auto w = digits(whole);
  const auto f = digits(frac);
  if (!w || !f) return std::nullopt;
  int64_t den = 1;
  for (size_t i = 0; i < frac.size(); ++i) den *= 10;
  Rational x = Rational(*w) + Rational(*f, den);
  if (cut) x += Rational(1, 2 * den);
  // Up to 3 places is taken as written: 0.3 of a division is a real length.
  // From 4 places on, 0.6667 stands for the fraction it rounds.
  if (frac.size() >= 4) x = simplest(x, Rational(1, 2 * den));
  return negative ? -x : x;
}

const std::vector<NoteValue>& noteValues() {
  static const std::vector<NoteValue> values = {
      {"maxima", Rational(8)},       {"long", Rational(4)},
      {"breve", Rational(2)},        {"whole", Rational(1)},
      {"half", Rational(1, 2)},      {"quarter", Rational(1, 4)},
      {"eighth", Rational(1, 8)},    {"16th", Rational(1, 16)},
      {"32nd", Rational(1, 32)},     {"64th", Rational(1, 64)},
      {"128th", Rational(1, 128)},   {"256th", Rational(1, 256)},
      {"512th", Rational(1, 512)},   {"1024th", Rational(1, 1024)},
  };
  return values;
}

std::optional<size_t> noteValueIndex(std::string_view type) {
  const auto& values = noteValues();
  const auto found = std::find_if(values.begin(), values.end(),
                                  [&](const auto& v) { return type == v.type; });
  if (found == values.end()) return std::nullopt;
  return static_cast<size_t>(found - values.begin());
}

int countFrom(pugi::xml_node first) {
  int count = 0;
  for (auto e = first; e; e = e.next_sibling(first.name())) ++count;
  return count;
}

Rational dotted(const Rational& length, int dots) {
  // Each dot adds half of what the last one added.
  const auto parts = int64_t{1} << std::min(dots, 30);
  return length * Rational(2 * parts - 1, parts);
}

int floorMod(int a, int b) { return (a % b + b) % b; }

int staffOf(pugi::xml_node e) { return intOf(e.child("staff")).value_or(1); }

NoteParts::NoteParts(pugi::xml_node note) {
  // In the order that a file has them: the next is a few further on.
  static constexpr std::pair<const char*, pugi::xml_node NoteParts::*>
      kParts[] = {
          {"grace", &NoteParts::grace},
          {"cue", &NoteParts::cue},
          {"chord", &NoteParts::chord},
          {"pitch", &NoteParts::pitch},
          {"unpitched", &NoteParts::unpitched},
          {"rest", &NoteParts::rest},
          {"duration", &NoteParts::duration},
          {"tie", &NoteParts::tie},
          {"voice", &NoteParts::voice},
          {"type", &NoteParts::type},
          {"dot", &NoteParts::dot},
          {"accidental", &NoteParts::accidental},
          {"time-modification", &NoteParts::timeModification},
          {"stem", &NoteParts::stem},
          {"notehead", &NoteParts::notehead},
          {"staff", &NoteParts::staff},
          {"beam", &NoteParts::beam},
          {"notations", &NoteParts::notations},
          {"lyric", &NoteParts::lyric},
  };
  constexpr size_t kCount = std::size(kParts);
  size_t at = 0;
  for (const auto e : note.children()) {
    // The space between the lines of a file, too, is a child.
    if (e.type() != pugi::node_element) continue;
    const char* const name = e.name();
    for (size_t k = 0; k < kCount; ++k, at = at + 1 < kCount ? at + 1 : 0) {
      const auto& [is, member] = kParts[at];
      if (*name != *is || std::strcmp(name, is) != 0) continue;
      if (!(this->*member)) this->*member = e;
      break;
    }
  }
}

Rational spanOf(pugi::xml_node duration, const Rational& divisions) {
  const auto d = parseDecimal(trimmedText(duration));
  if (!d || *d <= Rational(0)) return Rational(0);
  return inWholeNotes(*d, divisions);
}

Rational tupletRatio(pugi::xml_node timeModification) {
  if (!timeModification) return Rational(1);
  const auto actual = intOf(timeModification.child("actual-notes"));
  const auto normal = intOf(timeModification.child("normal-notes"));
  if (!actual || !normal || *actual <= 0 || *normal <= 0) return Rational(1);
  return Rational(*normal, *actual);
}

int Pitch::midi() const {
  static constexpr int kSemitones[] = {9, 11, 0, 2, 4, 5, 7};  // A to G.
  const int i = step - 'A';
  const int base = i >= 0 && i < 7 ? kSemitones[i] : 0;
  return (octave + 1) * 12 + base + wholeAlter();
}

int Pitch::wholeAlter() const {
  // The same way below zero, so that it is as far from one note to another
  // wherever they are written.
  return static_cast<int>(std::floor(alter + 0.5));
}

std::optional<Rational> TimeSignature::length() const {
  if (groups.empty()) return std::nullopt;
  Rational sum;
  for (const Group& g : groups) {
    for (std::string_view rest = g.beats; !rest.empty();) {
      const size_t plus = std::min(rest.find('+'), rest.size());
      const auto n = toInt(rest.substr(0, plus));
      if (!n || *n <= 0) return std::nullopt;
      sum += Rational(*n, g.beatType);
      rest.remove_prefix(std::min(plus + 1, rest.size()));
    }
  }
  return sum;
}

std::optional<TimeSignature::Beats> TimeSignature::beats() const {
  const auto whole = length();
  if (!whole) return std::nullopt;
  Beats out{0, 1};
  for (const Group& g : groups) out.type = std::max(out.type, g.beatType);
  // Beat types that are no powers of two may not divide one another.
  Rational count = *whole * Rational(out.type);
  int64_t type = out.type;
  if (count.denominator() != 1) {
    count = Rational(whole->numerator());
    type = whole->denominator();
  }
  constexpr int64_t kMost = std::numeric_limits<int>::max();
  if (count.numerator() > kMost || type > kMost) return std::nullopt;
  return Beats{static_cast<int>(count.numerator()), static_cast<int>(type)};
}

std::string Score::title() const { return impl_->title(); }
std::string Score::composer() const { return impl_->composer(); }

std::string Score::Impl::title() const {
  const auto root = document.document_element();
  const std::string title =
      trimmedText(root.child("work").child("work-title"));
  return title.empty() ? trimmedText(root.child("movement-title")) : title;
}

std::string Score::Impl::composer() const {
  std::string out;
  for (const auto c : document.document_element()
                          .child("identification")
                          .children("creator")) {
    if (std::string_view(c.attribute("type").value()) == "composer") {
      out = trimmedText(c);
    }
  }
  return out;
}

const std::optional<KeySignature>& Attributes::keyFor(int staff) const {
  const auto found = staffKeys.find(staff);
  return found == staffKeys.end() ? key : found->second;
}

int Attributes::transposeFor(int staff) const {
  auto found = transpose.find(staff);
  if (found == transpose.end()) found = transpose.find(0);
  return found == transpose.end() ? 0 : found->second;
}

std::vector<std::optional<size_t>> Score::Impl::firstEndings() const {
  // Often written in the first part only.
  std::vector<bool> starts(measureLengths.size()), stops(starts);
  for (const Other& o : others) {
    if (o.element.name() != std::string_view("barline")) continue;
    const std::string_view type =
        o.element.child("ending").attribute("type").value();
    if (type == "start") starts[o.measure] = true;
    if (type == "stop" || type == "discontinue") stops[o.measure] = true;
  }
  std::vector<std::optional<size_t>> out(starts.size());
  std::optional<size_t> first;
  for (size_t i = 0; i < starts.size(); ++i) {
    if (!starts[i]) continue;
    if (first && i > 0 && stops[i - 1]) {
      out[i] = first;
    } else {
      first = i;
    }
  }
  return out;
}

bool Score::Impl::isJoined(NoteId id) const {
  return id > 0 && notes[id].isChord && notes[id].part == notes[id - 1].part &&
         notes[id].measure == notes[id - 1].measure;
}

/// By note, what besideInLine() finds before its chord.
std::vector<NoteId> Score::Impl::previousInLine() const {
  std::vector<NoteId> out(notes.size(), kNoNote);
  // The last chord of each layer in the measure, and of each voice on each
  // staff in the measures before it.
  std::unordered_map<int, NoteId> inMeasure;
  std::map<std::pair<std::string_view, int>, NoteId> before;
  size_t start = 0;  // Of the measure.
  for (size_t i = 0; i < notes.size(); ++i) {
    const Note& n = notes[i];
    const Note& first = notes[start];
    if (n.part != first.part || n.measure != first.measure) {
      inMeasure.clear();
      if (n.part != first.part) before.clear();
      for (; start < i; ++start) {
        const Note& x = notes[start];
        if (x.part == n.part && !x.isChord) before[{x.voice, x.staff}] = x.id;
      }
    }
    if (isJoined(n.id)) {
      out[i] = out[i - 1];
      continue;
    }
    const auto here = inMeasure.find(n.layer);
    const auto earlier = before.find({n.voice, n.staff});
    out[i] = here != inMeasure.end()     ? here->second
             : earlier != before.end() ? earlier->second
                                       : kNoNote;
    if (!n.isChord) inMeasure[n.layer] = n.id;
  }
  return out;
}

/// Links each tie end to a start of the same key that ends where it begins,
/// or for a note beginning a later ending, where the first ending begins. A
/// gap in the line between the two, left by an unfilled measure, is let pass.
///
/// Two voices can tie the same key on one staff, and a tie can cross staves
/// or voices, so the closest matches are made first.
void Score::Impl::linkTies() {
  struct Start {
    Rational end;
    NoteId id;
  };
  // By part, then key. Unpitched notes tie by their place, apart from pitched
  // ones.
  using Key = std::pair<int, int>;
  std::map<Key, std::vector<Start>> starts;
  std::vector<std::pair<Key, NoteId>> stops;
  const auto writtenAt = [&](const Note& n) {
    return measureStarts[n.measure] + written[n.id];
  };
  // Every link goes forward in this order, so ties never loop. Grace notes
  // take no time: only their place in the document tells them apart.
  const auto isBefore = [&](const Note& a, const Note& b) {
    const Rational x = writtenAt(a), y = writtenAt(b);
    return x < y || (x == y && a.id < b.id);
  };
  const auto keyOf = [](const Note& n) -> std::optional<Key> {
    const auto& p = n.pitch ? n.pitch : n.displayPitch;
    if (n.isRest || !p) return std::nullopt;
    return Key{n.part, p->midi() * 2 + (n.pitch ? 0 : 1)};
  };
  for (const Note& n : notes) {
    const auto key = keyOf(n);
    if (!key) continue;
    if (n.tieStart) starts[*key].push_back({writtenAt(n) + n.duration, n.id});
    if (n.tieStop) stops.push_back({*key, n.id});
  }
  for (auto& [key, list] : starts) {
    std::stable_sort(list.begin(), list.end(),
                     [](const Start& a, const Start& b) { return a.end < b.end; });
  }
  // More than this many notes of one key do not end at one time.
  constexpr int kMostStarts = 64;
  const auto link = [&](const Key& key, Note& n, const Rational& at,
                        int closeness, bool again) {
    const auto found = starts.find(key);
    if (found == starts.end()) return;
    const auto& list = found->second;
    auto it = std::upper_bound(
        list.begin(), list.end(), at - sameTime(),
        [](const Rational& t, const Start& s) { return t < s.end; });
    const Rational until = at + sameTime();
    for (int i = 0; i < kMostStarts && it != list.end() && it->end < until;
         ++i, ++it) {
      Note& from = notes[it->id];
      if (!isBefore(from, n)) continue;
      if (from.tiedTo != kNoNote && !again) continue;
      if ((from.voice == n.voice ? 2 : 0) + (from.staff == n.staff ? 1 : 0) !=
          closeness) {
        continue;
      }
      n.tiedFrom = from.id;
      if (from.tiedTo == kNoNote) from.tiedTo = n.id;
      return;
    }
  };
  const auto endings = firstEndings();
  for (const bool intoEnding : {false, true}) {
    for (int closeness = 3; closeness >= 0; --closeness) {
      for (const auto& [key, id] : stops) {
        Note& n = notes[id];
        if (n.tiedFrom != kNoNote) continue;
        const auto& first = endings[n.measure];
        if (!intoEnding) {
          link(key, n, writtenAt(n), closeness, false);
        } else if (first && n.onset.isZero()) {
          link(key, n, measureStarts[*first], closeness, true);
        }
      }
    }
  }
  if (std::all_of(stops.begin(), stops.end(), [&](const auto& stop) {
        return notes[stop.second].tiedFrom != kNoNote;
      })) {
    return;
  }
  const auto previous = previousInLine();
  for (const auto& [key, id] : stops) {
    Note& n = notes[id];
    const NoteId before = n.tiedFrom == kNoNote ? previous[id] : kNoNote;
    if (before == kNoNote) continue;
    // No chord has as many notes.
    constexpr int kMostNotes = 500;
    for (NoteId c = before; c < before + kMostNotes && has(c) &&
                            (c == before || isJoined(c));
         ++c) {
      Note& from = notes[c];
      if (!from.tieStart || from.tiedTo != kNoNote || keyOf(from) != key ||
          !isBefore(from, n)) {
        continue;
      }
      from.tiedTo = id;
      n.tiedFrom = c;
      break;
    }
  }
}

static bool hasPercussionClef(const Part& p) {
  return std::any_of(p.measures.begin(), p.measures.end(), [](const Measure& m) {
    const auto& clefs = m.attributes.clefs;
    return std::any_of(clefs.begin(), clefs.end(), [](const auto& c) {
      return c.second.sign == "percussion";
    });
  });
}

void Score::Impl::findPercussion() {
  std::unordered_map<std::string_view, Part*> byId;
  for (Part& p : parts) byId[p.id] = &p;
  const auto list = document.document_element().child("part-list");
  for (const auto sp : list.children("score-part")) {
    const auto part = byId.find(sp.attribute("id").value());
    if (part == byId.end()) continue;
    const bool hasClef = hasPercussionClef(*part->second);
    for (const auto m : sp.children("midi-instrument")) {
      // Channel 10 alone says nothing: files that number their channels through
      // give it to the tenth part, whatever that is.
      if (intOf(m.child("midi-unpitched")).value_or(0) > 0 ||
          (hasClef && intOf(m.child("midi-channel")) == 10)) {
        part->second->percussion = true;
      }
    }
  }
  // One that only has unpitched notes, though the file does not say so.
  std::vector<char> pitched(parts.size()), unpitched(parts.size());
  for (const Note& n : notes) {
    if (!n.isRest) (n.pitch ? pitched : unpitched)[n.part] = 1;
  }
  for (size_t p = 0; p < parts.size(); ++p) {
    if (unpitched[p] && !pitched[p]) parts[p].percussion = true;
  }
}

void Score::Impl::read() {
  elements.clear();
  parts.clear();
  notes.clear();
  measureStarts.clear();
  measureLengths.clear();
  written.clear();
  others.clear();

  const auto root = document.document_element();
  std::unordered_map<std::string, pugi::xml_node> declared;
  for (const auto sp : root.child("part-list").children("score-part")) {
    declared[sp.attribute("id").value()] = sp;
  }

  // By the signature, for a measure that no part has anything in.
  std::vector<Rational> whenEmpty;
  const bool sibelius = isFromSibelius(root);
  for (const auto pe : root.children("part")) {
    Part part;
    part.id = pe.attribute("id").value();
    const auto sp = declared[part.id];
    part.name = trimmedText(sp.child("part-name"));
    part.abbreviation = trimmedText(sp.child("part-abbreviation"));
    part.namePrinted = isPrinted(sp.child("part-name"));
    part.abbreviationPrinted = isPrinted(sp.child("part-abbreviation"));
    Attributes attrs;
    Layers layers(notes);
    for (const auto me : pe.children("measure")) {
      Measure measure;
      measure.number = me.attribute("number").value();
      measure.implicit =
          std::string_view(me.attribute("implicit").value()) == "yes";
      measure.attributes = attrs;
      const size_t index = part.measures.size();
      const size_t firstNote = notes.size();
      Rational pos, end, forwardEnd, lastOnset;
      // Where the last <forward> took the position. One that only places a
      // direction or a chord symbol and is then backed up over is no
      // silence; one that ends a voice with a hidden rest is.
      std::optional<Rational> forwardTo;
      bool placed = false;
      const auto countForward = [&] {
        if (forwardTo && *forwardTo > forwardEnd) forwardEnd = *forwardTo;
        forwardTo.reset();
      };
      int segment = 0;
      // By the clefs at the first note: the next measure's may come last.
      std::optional<bool> inPitches;  // The transposition is.
      const auto settleTranspose = [&] {
        if (!inPitches) inPitches = sibelius && clefsTransposeAlready(attrs);
      };
      // Those that come within the measure, by staff and time: the file may
      // have them, and the notes, in another order.
      std::map<int, std::map<Rational, int>> transposes;
      const auto transposeAt = [&](const Rational& at, int staff) {
        int semitones = measure.attributes.transposeFor(staff);
        Rational latest;
        for (const int of : {0, staff}) {
          const auto changes = transposes.find(of);
          if (changes == transposes.end()) continue;
          const auto next = changes->second.upper_bound(at + sameTime());
          if (next == changes->second.begin()) continue;
          const auto& [since, by] = *std::prev(next);
          if (since < latest) continue;
          latest = since;
          semitones = by;
        }
        return semitones;
      };
      const size_t firstOther = others.size();
      const auto keep = [&](pugi::xml_node e, const Rational& at) {
        others.push_back({static_cast<int>(parts.size()), index, at, e, 0});
      };
      for (const auto c : me.children()) {
        const std::string_view name = c.name();
        if (name == "note") {
          countForward();
          settleTranspose();
          Note n;
          n.id = static_cast<NoteId>(notes.size());
          n.part = static_cast<int>(parts.size());
          n.measure = static_cast<int>(index);
          // <tie> is the sound and <tied> the drawing; some exports (KAWAI
          // ScoreMaker) write only <tied>.
          const auto readTies = [&](pugi::xml_node first) {
            for (auto t = first; t; t = t.next_sibling(first.name())) {
              const std::string_view type = t.attribute("type").value();
              if (type == "start") n.tieStart = true;
              if (type == "stop") n.tieStop = true;
            }
          };
          const NoteParts has(c);
          readTies(has.tie);
          for (auto x = has.notations; x; x = x.next_sibling("notations")) {
            readTies(x.child("tied"));
          }
          for (auto x = has.lyric; x; x = x.next_sibling("lyric")) {
            n.lyrics.push_back(lyricOf(x));
          }
          n.isChord = static_cast<bool>(has.chord);
          n.isGrace = static_cast<bool>(has.grace);
          n.isCue = static_cast<bool>(has.cue);
          n.isRest = static_cast<bool>(has.rest);
          n.printed = isPrinted(c);
          n.duration =
              n.isGrace ? Rational(0) : spanOf(has.duration, attrs.divisions);
          n.notatedLength = notatedLength(has);
          if (!n.isChord) {
            lastOnset = pos;
            pos += n.duration;
          }
          n.onset = lastOnset;
          if (n.onset + n.duration > end) end = n.onset + n.duration;
          n.staff = intOf(has.staff).value_or(1);
          n.pitch = pitchOf(has.pitch, "step", "octave");
          n.displayPitch = pitchOf(n.isRest ? has.rest : has.unpitched,
                                   "display-step", "display-octave");
          if (n.pitch) n.soundingKey = n.pitch->midi();
          // A grace note is before a change that it takes no time to reach.
          if (n.pitch && n.isGrace && !*inPitches) {
            *n.soundingKey += attrs.transposeFor(n.staff);
          }
          const auto voice = trimmedText(has.voice);
          n.voice = voice.empty() ? "1" : voice;
          layers.add(n,
                     voice.empty() ? "b" + std::to_string(segment)
                                   : "v" + voice,
                     segment);
          elements.push_back(c);
          written.push_back(n.onset);
          notes.push_back(std::move(n));
        } else if (name == "attributes") {
          keep(c, pos);
          merge(attrs, c);
          if (pos.isZero()) {
            merge(measure.attributes, c);
          } else {
            for (const auto t : c.children("transpose")) {
              const int staff = staffNumberOf(t).value_or(0);
              if (staff == 0) {
                for (auto& changes : transposes) changes.second.erase(pos);
              }
              const auto by = attrs.transpose.find(staff);
              if (by != attrs.transpose.end()) {
                transposes[staff][pos] = by->second;
              }
            }
          }
        } else if (name == "backup") {
          if (placed) forwardTo.reset();
          countForward();
          ++segment;
          pos -= spanOf(c.child("duration"), attrs.divisions);
          if (pos.isNegative()) pos = Rational(0);
        } else if (name == "forward") {
          pos += spanOf(c.child("duration"), attrs.divisions);
          forwardTo = pos;
          placed = false;
        } else if (name == "sound") {
          keep(c, offsetFrom(pos, c, attrs));
        } else if (name == "direction" || name == "harmony" ||
                   name == "figured-bass") {
          placed = forwardTo.has_value();
          keep(c, offsetFrom(pos, c, attrs));
        } else if (name == "barline" || name == "print") {
          keep(c, pos);
        }
      }
      countForward();
      measure.notes.resize(notes.size() - firstNote);
      std::iota(measure.notes.begin(), measure.notes.end(),
                static_cast<NoteId>(firstNote));
      layers.settle();
      settleTranspose();
      if (*inPitches) {
        measure.attributes.transpose.clear();
      } else {
        for (const NoteId id : measure.notes) {
          Note& n = notes[static_cast<size_t>(id)];
          if (!n.soundingKey || n.isGrace) continue;
          *n.soundingKey += transposeAt(n.onset, n.staff);
        }
        for (size_t i = firstOther; i < others.size(); ++i) {
          Other& o = others[i];
          if (o.element.name() == std::string_view("harmony")) {
            o.transpose = transposeAt(o.at, staffOf(o.element));
          }
        }
      }

      const auto asked = attrs.time ? attrs.time->length() : std::nullopt;
      // Exports leave forwards past the signature; those lengthen nothing.
      const Rational silence =
          asked && forwardEnd > *asked ? *asked : forwardEnd;
      Rational length = std::max(end, silence);
      if (asked && (length - *asked).abs() < hair()) length = *asked;
      if (index == measureLengths.size()) {
        measureLengths.push_back(length);
        whenEmpty.push_back(Rational(0));
      }
      if (asked && *asked > whenEmpty[index]) whenEmpty[index] = *asked;
      if (length > measureLengths[index]) {
        measureLengths[index] = length;
      }
      part.measures.push_back(std::move(measure));
    }
    parts.push_back(std::move(part));
  }

  Rational t;
  for (size_t m = 0; m < measureLengths.size(); ++m) {
    Rational& l = measureLengths[m];
    if (l.isZero()) l = whenEmpty[m];
    measureStarts.push_back(t);
    t += l;
  }
  findPercussion();
  linkTies();
}

/// read() has them all right inside a measure, in the order of the file.
void Score::Impl::copyElements(const Impl& from) {
  document.reset(from.document);
  fileSize = from.fileSize;
  elements.clear();
  others = from.others;
  size_t other = 0;
  auto part = document.document_element().child("part");
  for (const auto p : from.document.document_element().children("part")) {
    auto measure = part.child("measure");
    for (const auto m : p.children("measure")) {
      auto copy = measure.first_child();
      for (const auto e : m.children()) {
        // What pugixml has no memory for it leaves out.
        if (!copy) throw std::bad_alloc();
        const size_t note = elements.size();
        if (note < from.elements.size() && e == from.elements[note]) {
          elements.push_back(copy);
        } else if (other < others.size() && e == from.others[other].element) {
          others[other++].element = copy;
        }
        copy = copy.next_sibling();
      }
      measure = measure.next_sibling("measure");
    }
    part = part.next_sibling("part");
  }
  // Else some would still be those of `from`.
  if (elements.size() != from.elements.size() || other != others.size()) {
    throw std::logic_error("elements that are not in a measure");
  }
}

std::optional<int> intOf(pugi::xml_node e) {
  return e ? toInt(trimmedText(e)) : std::nullopt;
}

std::optional<int> staffNumberOf(pugi::xml_node e) {
  return toInt(e.attribute("number").value());
}

bool isPrinted(pugi::xml_node e) {
  return std::string_view(e.attribute("print-object").value()) != "no";
}

bool sameLine(const Note& a, const Note& b) {
  // Layers are numbered within a measure.
  return a.measure == b.measure ? a.layer == b.layer
                                : a.voice == b.voice && a.staff == b.staff;
}

NoteId Score::Impl::besideInLine(NoteId id, int step) const {
  const Note& n = notes[id];
  for (NoteId i = id + step; has(i) && notes[i].part == n.part; i += step) {
    if (!notes[i].isChord && sameLine(notes[i], n)) return i;
  }
  return kNoNote;
}

std::vector<NoteId> Score::Impl::chordOf(NoteId id) const {
  if (!has(id)) return {};
  NoteId first = id;
  while (isJoined(first)) --first;
  std::vector<NoteId> chord{first};
  for (NoteId i = first + 1; has(i) && isJoined(i); ++i) chord.push_back(i);
  return chord;
}

Score::Score(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Score::Score(Score&&) noexcept = default;
Score& Score::operator=(Score&&) noexcept = default;
Score::~Score() = default;

std::optional<Score> Score::parse(std::string_view xml, std::string* error) {
  const auto fail = [&](std::string reason) -> std::optional<Score> {
    if (error) *error = std::move(reason);
    return std::nullopt;
  };
  auto impl = std::make_unique<Impl>();
  // Everything the file holds, white space included, so that it can be
  // written back. pugixml expands no user-defined entities.
  const auto loaded = impl->document.load_buffer(
      xml.data(), xml.size(), pugi::parse_full | pugi::parse_ws_pcdata);
  if (!loaded) {
    return fail(std::string(loaded.description()) + " at byte " +
                std::to_string(loaded.offset));
  }
  const auto root = impl->document.document_element();
  if (std::string_view(root.name()) != "score-partwise") {
    return fail("not partwise MusicXML: <" + std::string(root.name()) + ">");
  }
  // pugixml knows the Unicode encodings and Latin-1, and takes any other for
  // UTF-8.
  if (loaded.encoding == pugi::encoding_utf8 && !isUtf8(xml)) {
    return fail("unsupported encoding");
  }
  Check check(loaded.encoding != pugi::encoding_utf8 ||
              xml.find("&#") != std::string_view::npos);
  if (!impl->document.traverse(check)) return fail("nested too deeply");
  // toXml() writes UTF-8 whatever the file was in.
  for (const auto c : impl->document.children()) {
    if (c.type() != pugi::node_declaration) continue;
    if (auto encoding = c.attribute("encoding")) encoding.set_value("UTF-8");
  }
  impl->fileSize = xml.size();
  impl->read();
  return Score(std::move(impl));
}

int Part::staffCount() const {
  int count = 1;
  for (const Measure& m : measures) {
    count = std::max(count, m.attributes.staves);
  }
  return std::min(count, 16);
}

const std::vector<Part>& Score::parts() const { return impl_->parts; }
const std::vector<Note>& Score::notes() const { return impl_->notes; }
const std::vector<Rational>& Score::measureStarts() const {
  return impl_->measureStarts;
}
const std::vector<Rational>& Score::measureLengths() const {
  return impl_->measureLengths;
}
std::vector<NoteId> Score::chordOf(NoteId id) const {
  return impl_->chordOf(id);
}

std::string Score::toXml() const {
  StringWriter w;
  w.out.reserve(impl_->fileSize + impl_->fileSize / 8);
  impl_->document.save(w, "",
                       pugi::format_raw | pugi::format_no_declaration,
                       pugi::encoding_utf8);
  return std::move(w.out);
}

std::string Score::noteXml(NoteId id) const {
  if (!impl_->has(id)) return {};
  StringWriter w;
  impl_->elements[id].print(w, "", pugi::format_raw, pugi::encoding_utf8);
  return std::move(w.out);
}

}  // namespace ismel
