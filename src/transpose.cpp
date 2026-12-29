#include "ismel/transpose.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "marks.h"
#include "score_impl.h"

namespace ismel {
namespace {

using pugi::xml_node;

int floorDiv(int a, int b) { return (a >= 0 ? a : a - b + 1) / b; }
int ceilDiv(int a, int b) { return -floorDiv(-a, b); }

// ---- The circle of fifths ---------------------------------------------------

/// The shortest way round that `semitones` go; six are six sharps.
int fifthsOf(int semitones) {
  const int f = floorMod(7 * semitones, 12);
  return f > 6 ? f - 12 : f;
}

/// Eight sharps are four flats.
int foldKey(int fifths) {
  if (fifths > 7) return fifths - 12 * floorDiv(fifths + 4, 12);
  if (fifths < -7) return fifths + 12 * floorDiv(4 - fifths, 12);
  return fifths;
}

/// Where a key comes to when what is written in it moves.
int movedKey(int fifths, int semitones) {
  const int from = std::clamp(fifths, -100, 100);
  return semitones % 12 == 0 ? fifths : foldKey(from + fifthsOf(semitones));
}

constexpr char kSteps[] = "FCGDAEB";

/// The semitone of a step above C.
int semitoneOf(char step) { return Pitch{step, 0, -1}.midi(); }

/// `fifths` is how far its key moves round the circle.
Pitch moved(const Pitch& p, int semitones, int fifths) {
  const int alter = p.wholeAlter();
  const auto step =
      static_cast<int>(std::strchr(kSteps, p.step) - std::begin(kSteps));
  const int most = std::clamp(std::abs(alter), 1, 2);
  int place = step + 7 * alter + fifths;  // From F.
  place -= 12 * std::max(ceilDiv(place - 7 * most - 6, 12), 0);
  place += 12 * std::max(ceilDiv(-7 * most - place, 12), 0);
  Pitch out;
  out.step = kSteps[floorMod(place, 7)];
  const int newAlter = floorDiv(place, 7);
  out.alter = newAlter + (p.alter - alter);
  out.octave = floorDiv(12 * p.octave + semitoneOf(p.step) + alter + semitones -
                            newAlter - semitoneOf(out.step),
                        12);
  return out;
}

// ---- Elements ---------------------------------------------------------------

/// By what they alter, from two flats.
constexpr const char* kAccidentals[] = {"flat-flat", "flat", "natural", "sharp",
                                        "double-sharp"};

void writeAccidental(xml_node e, double alter) {
  e.text().set(kAccidentals[static_cast<int>(alter) + 2]);
}

/// The accidental over a trill or turn is that of the step above the note, and
/// one under it that of the step below. They stay as far from the note.
void moveOrnaments(xml_node note, const Pitch& from, const Pitch& to) {
  for (const auto m : marksOf(note)) {
    if (std::strcmp(m.name(), "accidental-mark") != 0) continue;
    const auto name = trimmedText(m);
    const auto known =
        std::find(std::begin(kAccidentals), std::end(kAccidentals), name);
    if (known == std::end(kAccidentals)) continue;
    const std::string_view side = m.attribute("placement").value();
    // From a note without an alteration to the step beside it.
    const auto away = [&](char step) {
      const int by = side == "below" ? 6 : 1;
      const char beside = static_cast<char>('A' + (step - 'A' + by) % 7);
      return floorMod(semitoneOf(beside) - semitoneOf(step), 12);
    };
    const int alter = static_cast<int>(known - kAccidentals) - 2 -
                      from.wholeAlter() + away(from.step) - away(to.step) +
                      to.wholeAlter();
    if (std::abs(alter) <= 2) {
      writeAccidental(m, alter);
    } else {
      m.parent().remove_child(m);
    }
  }
}

/// A <root> or <bass> of a chord name.
void moveName(xml_node e, const std::string& prefix, int semitones,
              int fifths) {
  const auto from = namedPitch(e, prefix);
  if (!from) return;
  auto stepNode = e.child((prefix + "-step").c_str());
  const auto alterName = prefix + "-alter";
  auto alterNode = e.child(alterName.c_str());
  const Pitch to = moved(*from, semitones, fifths);
  const char text[] = {to.step, '\0'};
  // How the old one is to be shown.
  stepNode.remove_attribute("text");
  stepNode.text().set(text);
  if (to.alter == 0) {
    e.remove_child(alterNode);
    return;
  }
  if (!alterNode) alterNode = e.insert_child_after(alterName.c_str(), stepNode);
  alterNode.remove_attribute("print-object");
  alterNode.text().set(static_cast<int>(to.alter));
}

/// Where MusicXML puts a <key> in <attributes>.
xml_node insertKey(xml_node attributes) {
  if (const auto keys = attributes.children("key"); !keys.empty()) {
    auto last = *keys.begin();
    for (const auto k : keys) last = k;
    return attributes.insert_child_after("key", last);
  }
  for (const auto c : attributes.children()) {
    if (c.type() == pugi::node_element &&
        !isOneOf(c.name(), {"footnote", "level", "divisions", "key"})) {
      return attributes.insert_child_before("key", c);
    }
  }
  return attributes.append_child("key");
}

class Mover {
 public:
  Mover(const Score& score, const Transposition& by)
      : s_(score.impl()),
        semitones_(std::clamp(by.semitones, -120, 120)),
        concert_(by.concertPitch) {
    for (const Part& p : s_.parts) {
      auto& staves = drums_.emplace_back();
      for (const Measure& m : p.measures) {
        for (const auto& [staff, clef] : m.attributes.clefs) {
          if (clef.sign == "percussion") staves.insert(staff);
        }
      }
    }
    for (const auto& o : s_.others) {
      if (o.at.isZero() ||
          o.element.name() != std::string_view("attributes")) {
        continue;
      }
      auto& keys = keysWithin_[{o.part, o.measure}];
      for (const auto key : o.element.children("key")) {
        const auto fifths = intOf(key.child("fifths"));
        if (!fifths || keys.size() >= kMostKeysWithin) continue;
        keys.push_back({o.at, staffNumberOf(key).value_or(0), *fifths});
      }
    }
  }

  /// `to` is a copy of the score.
  void write(Score::Impl& to) {
    moveNotes(to);
    std::vector<Keys> keys;
    for (const Part& p : s_.parts) keys.emplace_back(p.measures.size());
    for (const auto& o : to.others) {
      const std::string_view name = o.element.name();
      if (name == "harmony") moveHarmony(o);
      if (name != "attributes" || isPercussion(o.part)) continue;
      // At the end of a measure it is for the next.
      const size_t next = o.measure + (o.at.isZero() ? 0 : 1);
      const size_t last = s_.parts[o.part].measures.size() - 1;
      for (auto key : o.element.children("key")) {
        const int staff = staffNumberOf(key).value_or(0);
        const auto fifths = moveKey(
            key, keyMoveAt(o.part, std::min(next, last), std::max(staff, 1)));
        if (next <= last) keys[o.part][next].push_back({staff, fifths});
      }
    }
    addKeys(to, keys);
    if (!concert_) return;
    for (const auto& o : to.others) {
      if (o.element.name() == std::string_view("attributes")) {
        dropTransposes(o.element, o.part);
      }
    }
  }

 private:
  /// The <key>s written for each measure: the staff, 0 for all, and the fifths
  /// unless it is none of the usual ones.
  using Keys = std::vector<std::vector<std::pair<int, std::optional<int>>>>;

  bool isPercussion(int part) const { return s_.parts[part].percussion; }

  const Attributes& at(int part, size_t measure) const {
    return s_.parts[part].measures[measure].attributes;
  }

  std::string clefAt(int part, size_t measure, int staff) const {
    const auto& clefs = at(part, measure).clefs;
    const auto clef = clefs.find(staff);
    return clef == clefs.end() ? "" : clef->second.sign;
  }

  /// Whether a staff is to be written as it sounds. Drums stay where they are
  /// written, and what transposes them with them.
  bool isConcert(int part, int staff) const {
    return concert_ && !isPercussion(part) && drums_[part].count(staff) == 0;
  }

  int semitonesAt(int part, size_t measure, int staff) const {
    return semitones_ + (isConcert(part, staff)
                             ? at(part, measure).transposeFor(staff)
                             : 0);
  }

  int keyMoveAt(int part, size_t measure, int staff) const {
    return clefAt(part, measure, staff) == "percussion"
               ? 0
               : semitonesAt(part, measure, staff);
  }

  /// Of the key at a place, which may have come within the measure.
  std::optional<int> keyAt(int part, size_t measure, const Rational& at,
                           int staff) const {
    std::optional<int> out;
    if (const auto& key = this->at(part, measure).keyFor(staff)) {
      out = key->fifths;
    }
    const auto within = keysWithin_.find({part, measure});
    if (within == keysWithin_.end()) return out;
    Rational latest;  // They may be written out of their order in time.
    for (const KeyWithin& k : within->second) {
      if (k.at <= at && k.at >= latest && (k.staff == 0 || k.staff == staff)) {
        latest = k.at;
        out = k.fifths;
      }
    }
    return out;
  }

  /// How far round the circle what is written at a place goes.
  int fifthsAt(int part, size_t measure, const Rational& at, int staff,
               int semitones) const {
    if (const auto key = keyAt(part, measure, at, staff)) {
      const int from = std::clamp(*key, -100, 100);
      const int by = movedKey(from, semitonesAt(part, measure, staff)) - from;
      if (floorMod(by - 7 * semitones, 12) == 0) return by;
    }
    return fifthsOf(semitones);
  }

  void moveNotes(Score::Impl& to) const {
    // As they are written then, for those they are tied to.
    std::vector<std::optional<Pitch>> written(s_.notes.size());
    for (const Note& n : s_.notes) {
      if (!n.pitch) continue;
      Pitch& out = written[n.id].emplace(*n.pitch);
      const auto measure = static_cast<size_t>(n.measure);
      if (isPercussion(n.part) ||
          clefAt(n.part, measure, n.staff) == "percussion") {
        continue;
      }
      const int by = semitones_ + (isConcert(n.part, n.staff)
                                       ? *n.soundingKey - n.pitch->midi()
                                       : 0);
      if (by == 0) continue;
      out = moved(*n.pitch, by, fifthsAt(n.part, measure, n.onset, n.staff, by));
      if (n.tiedFrom != kNoNote && n.tiedFrom < n.id) {
        // Another key in between must not give it another name.
        const Note& before = s_.notes[n.tiedFrom];
        const auto& name = written[before.id];
        if (name && isSame(*before.pitch, *n.pitch) &&
            name->midi() == out.midi()) {
          out = *name;
        }
      }
      moveNote(to.elements[n.id], *n.pitch, out,
               clefAt(n.part, measure, n.staff) == "TAB");
    }
  }

  static bool isSame(const Pitch& a, const Pitch& b) {
    return a.step == b.step && a.alter == b.alter && a.octave == b.octave;
  }

  void moveNote(xml_node e, const Pitch& from, const Pitch& to,
                bool isTab) const {
    moveOrnaments(e, from, to);
    writePitch(e, to);
    if (const auto accidental = e.child("accidental")) {
      if (to.alter == std::round(to.alter) && std::abs(to.alter) <= 2) {
        writeAccidental(accidental, to.alter);
      } else {
        e.remove_child(accidental);
      }
    }
    if (semitones_ == 0) return;  // The strings sound as before.
    const auto marks = marksOf(e);
    const bool fretted =
        isTab ||
        std::any_of(marks.begin(), marks.end(), [](xml_node m) {
          return std::strcmp(m.name(), "fret") == 0;
        });
    for (auto m : marks) {
      if (fretted && isOneOf(m.name(), {"string", "fret"})) {
        m.parent().remove_child(m);
      }
    }
  }

  void moveHarmony(const Score::Impl::Other& o) const {
    const int staff = staffOf(o.element);
    const int by = semitones_ + (isConcert(o.part, staff) ? o.transpose : 0);
    if (by == 0) return;
    const int fifths = fifthsAt(o.part, o.measure, o.at, staff, by);
    auto e = o.element;
    for (const auto root : e.children("root")) {
      moveName(root, "root", by, fifths);
    }
    for (const auto bass : e.children("bass")) {
      moveName(bass, "bass", by, fifths);
    }
    while (by % 12 != 0 && e.remove_child("frame")) {
    }
  }

  /// What it is then.
  static std::optional<int> moveKey(xml_node key, int semitones) {
    auto fifths = key.child("fifths");
    const auto written = intOf(fifths);
    if (!written || semitones % 12 == 0) return written;
    // The naturals for the one before.
    key.remove_child("cancel");
    const int to = movedKey(*written, semitones);
    fifths.text().set(to);
    return to;
  }

  /// Where there was no need for one: at the start of a part without any,
  /// where an instrument in another key is taken up, and for a staff that
  /// moves otherwise than the first.
  void addKeys(Score::Impl& to, const std::vector<Keys>& keys) const {
    const auto root = to.document.document_element();
    size_t p = 0;
    for (const auto part : root.children("part")) {
      const int index = static_cast<int>(p);
      if (!s_.parts[p].percussion) {
        size_t m = 0;
        Written written;
        for (auto measure : part.children("measure")) {
          addKeysIn(measure, index, m, keys[p][m], written);
          ++m;
        }
      }
      ++p;
    }
  }

  /// The keys as written so far, by staff, 0 for all.
  struct Written {
    std::map<int, std::optional<int>> keys;
    std::set<int> had;  // The staves the score itself has had one for.

    bool has(int staff) const { return had.count(0) + had.count(staff) > 0; }
    std::optional<int> at(int staff) const {
      auto key = keys.find(staff);
      if (key == keys.end()) key = keys.find(0);
      return key == keys.end() ? std::nullopt : key->second;
    }
    void set(int staff, std::optional<int> fifths) {
      if (staff == 0) keys.clear();
      keys[staff] = fifths;
    }
  };

  void addKeysIn(xml_node measure, int part, size_t m,
                 const Keys::value_type& own, Written& written) const {
    const Attributes& a = at(part, m);
    int staves = std::clamp(a.staves, 1, kMaxStaff);
    if (!a.staffKeys.empty()) {
      staves = std::max(staves, a.staffKeys.rbegin()->first);
    }
    for (const auto& [staff, fifths] : own) {
      written.set(staff, fifths);
      written.had.insert(staff);
    }
    std::vector<std::pair<int, int>> missing;
    for (int staff = 1; staff <= staves; ++staff) {
      const auto& key = a.keyFor(staff);
      // One that is none of the usual ones stays.
      if (!key && written.has(staff)) continue;
      const int by = keyMoveAt(part, m, staff);
      const auto is = written.at(staff);
      // None at all is that of C.
      if (!key && !is && by % 12 == 0) continue;
      const int fifths = movedKey(key ? key->fifths : 0, by);
      if (is != fifths) missing.push_back({staff, fifths});
    }
    if (missing.empty()) return;
    const bool forAll =
        missing.size() == static_cast<size_t>(staves) &&
        std::all_of(missing.begin(), missing.end(), [&](const auto& k) {
          return k.second == missing[0].second;
        });
    if (forAll) {
      missing.resize(1);
      missing[0].first = 0;
    }
    for (const auto& [staff, fifths] : missing) {
      addKey(measure, fifths, staff);
      written.set(staff, fifths);
    }
  }

  void dropTransposes(xml_node attributes, int part) {
    std::vector<xml_node> all;
    for (const auto t : attributes.children("transpose")) all.push_back(t);
    for (const auto t : all) {
      const auto staff = staffNumberOf(t);
      if (isPercussion(part) || (staff && !isConcert(part, *staff))) continue;
      if (!staff) {
        for (const int drum : drums_[part]) {
          if (++copies_ > kMostCopies) break;
          // With what counts only: the file may have anything in there.
          auto own = attributes.insert_child_before("transpose", t);
          own.append_attribute("number") = drum;
          for (const char* name : {"diatonic", "chromatic", "octave-change"}) {
            if (const auto n = intOf(t.child(name))) {
              own.append_child(name).text() = *n;
            }
          }
          if (const auto twice = t.child("double")) {
            const bool above =
                std::strcmp(twice.attribute("above").value(), "yes") == 0;
            auto copy = own.append_child("double");
            if (above) copy.append_attribute("above") = "yes";
          }
        }
      }
      attributes.remove_child(t);
    }
  }

  static void addKey(xml_node measure, int fifths, int staff) {
    // After any that is written there.
    const auto lead = leadingAttributes(measure);
    auto key = insertKey(lead.empty() ? measure.prepend_child("attributes")
                                      : lead.back());
    if (staff) key.append_attribute("number") = staff;
    key.append_child("fifths").text() = fifths;
  }

  const Score::Impl& s_;
  const int semitones_;
  const bool concert_;
  struct KeyWithin {
    Rational at;
    int staff;  // 0 for all.
    int fifths;
  };
  /// The keys that do not come at the start, by part and measure.
  std::map<std::pair<int, size_t>, std::vector<KeyWithin>> keysWithin_;
  static constexpr size_t kMostKeysWithin = 200;

  /// The staves of each part that have a percussion clef somewhere.
  std::vector<std::set<int>> drums_;

  /// Of transpositions, for the drums. No score has as many.
  static constexpr int kMostCopies = 100000;
  int copies_ = 0;
};

}  // namespace

Score transposed(const Score& score, const Transposition& by) {
  auto impl = std::make_unique<Score::Impl>();
  impl->document.reset(score.impl().document);
  impl->read();
  // What pugixml has no memory for it leaves out.
  if (impl->elements.size() != score.impl().elements.size() ||
      impl->others.size() != score.impl().others.size()) {
    throw std::bad_alloc();
  }
  Mover(score, by).write(*impl);
  impl->read();
  return Score(std::move(impl));
}

}  // namespace ismel
