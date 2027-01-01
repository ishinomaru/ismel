#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <utility>

#include "marks.h"
#include "score_impl.h"

namespace ismel {
namespace {

using pugi::xml_node;
using Impl = Score::Impl;

// ---- Elements ---------------------------------------------------------------

/// Where MusicXML 4.0 puts `name` among a <note>'s children.
size_t rankOf(const char* name) {
  static constexpr const char* kOrder[] = {
      "grace",      "cue",           "chord",      "pitch",
      "unpitched",  "rest",          "duration",   "tie",
      "instrument", "footnote",      "level",      "voice",
      "type",       "dot",           "accidental", "time-modification",
      "stem",       "notehead",      "notehead-text", "staff",
      "beam",       "notations",     "lyric",      "play",
      "listen",
  };
  size_t i = 0;
  while (i < std::size(kOrder) && std::strcmp(kOrder[i], name) != 0) ++i;
  return i;
}

/// The child of `note` a new `name` goes before; null for the end.
xml_node placeFor(xml_node note, const char* name) {
  const size_t rank = rankOf(name);
  for (const auto c : note.children()) {
    if (c.type() == pugi::node_element && rankOf(c.name()) > rank) return c;
  }
  return {};
}

xml_node insertNew(xml_node note, const char* name) {
  const auto before = placeFor(note, name);
  return before ? note.insert_child_before(name, before)
                : note.append_child(name);
}

xml_node insertCopy(xml_node note, xml_node child) {
  const auto before = placeFor(note, child.name());
  return before ? note.insert_copy_before(child, before)
                : note.append_copy(child);
}

void removeAll(xml_node e, Names names) {
  for (const char* name : names) {
    while (e.remove_child(name)) {
    }
  }
}

/// Copies `mark` into `note`, in the same group it is in. One that is there
/// already is left alone.
void copyMark(xml_node note, xml_node mark) {
  for (const auto m : marksOf(note)) {
    if (std::strcmp(m.name(), mark.name()) == 0 &&
        std::strcmp(typeOf(m), typeOf(mark)) == 0 &&
        numberOf(m) == numberOf(mark)) {
      return;
    }
  }
  auto into = note.child("notations");
  if (!into) into = insertNew(note, "notations");
  const auto group = mark.parent();
  if (std::strcmp(group.name(), "notations") != 0) {
    const auto existing = into.child(group.name());
    into = existing ? existing : into.append_child(group.name());
  }
  auto copy = into.append_copy(mark);
  // Offsets drawn for the note it was on.
  for (const char* a : {"default-x", "default-y", "relative-x", "relative-y",
                        "bezier-x", "bezier-y", "bezier-x2", "bezier-y2",
                        "bezier-offset", "bezier-offset2", "id"}) {
    copy.remove_attribute(a);
  }
}

/// Drops the ends of ties, <tie> and <tied>, of `type`.
void dropTie(xml_node note, const char* type) {
  for (auto t = note.child("tie"); t;) {
    const auto next = t.next_sibling("tie");
    if (std::strcmp(typeOf(t), type) == 0) note.remove_child(t);
    t = next;
  }
  for (const auto m : marksOf(note)) {
    if (std::strcmp(m.name(), "tied") == 0 &&
        std::strcmp(typeOf(m), type) == 0) {
      removeMark(m);
    }
  }
}

// ---- Values -----------------------------------------------------------------

/// `v` (>= 0) as a decimal, to 9 places when it does not end sooner: the
/// reader takes that back to the fraction.
std::string decimal(const Rational& v) {
  const int64_t whole = v.numerator() / v.denominator();
  Rational rest = v - Rational(whole);
  std::string out = std::to_string(whole);
  if (rest.isZero()) return out;
  constexpr int64_t kUnit = 1000000000;
  const auto digits = static_cast<int64_t>(
      std::llround(rest.toDouble() * static_cast<double>(kUnit)));
  if (digits >= kUnit) return std::to_string(whole + 1);
  std::string frac = std::to_string(kUnit + digits).substr(1);
  frac.erase(frac.find_last_not_of('0') + 1);
  return frac.empty() ? out : out + "." + frac;
}

/// A pitch MusicXML can write, on the MIDI keyboard. Its alter is to a
/// hundredth of a semitone.
bool isWritable(const Pitch& p) {
  if (p.step < 'A' || p.step > 'G') return false;
  if (p.octave < 0 || p.octave > 9) return false;
  if (!(std::abs(p.alter) <= 3)) return false;  // Also refuses NaN.
  const int key = p.midi();
  return key >= 0 && key <= 127;
}

bool samePitch(const Pitch& a, const Pitch& b) {
  return a.step == b.step && a.octave == b.octave &&
         std::lround(a.alter * 100) == std::lround(b.alter * 100);
}

struct DottedValue {
  const char* type;
  int dots;
};

/// The note value of `length`, up to two dots.
std::optional<DottedValue> noteValueOf(const Rational& length) {
  for (const NoteValue& v : noteValues()) {
    for (int dots = 0; dots <= 2; ++dots) {
      if (dotted(v.length, dots) == length) return DottedValue{v.type, dots};
    }
  }
  return std::nullopt;
}

// ---- Notes around a note ----------------------------------------------------

/// The notes a tie leads to from `id`, one for each ending it leads into.
std::vector<NoteId> tiedOnFrom(const Impl& s, NoteId id) {
  std::vector<NoteId> out;
  if (s.notes[id].tiedTo == kNoNote) return out;
  for (const Note& n : s.notes) {
    if (n.tiedFrom == id) out.push_back(n.id);
  }
  return out;
}

/// `id` and every note tied to it. Ties have no loops: see linkTies.
std::vector<NoteId> allTied(const Impl& s, NoteId id) {
  while (s.notes[id].tiedFrom != kNoNote) id = s.notes[id].tiedFrom;
  std::vector<NoteId> out{id};
  for (size_t i = 0; i < out.size(); ++i) {
    for (const NoteId t : tiedOnFrom(s, out[i])) out.push_back(t);
  }
  return out;
}

bool chordHasKey(const Impl& s, NoteId id, int key, NoteId except) {
  for (const NoteId c : s.chordOf(id)) {
    if (c != except && s.notes[c].pitch && s.notes[c].pitch->midi() == key) {
      return true;
    }
  }
  return false;
}

// ---- Paired marks -----------------------------------------------------------

/// A note of a tremolo between two is written with the length of both, and a
/// <time-modification> that halves it. Alone it is written with its own.
void unhalve(xml_node note) {
  auto type = note.child("type");
  auto tm = note.child("time-modification");
  const Rational ratio = tupletRatio(tm) * Rational(2);
  if (!type || !tm || ratio > Rational(1)) return;
  const auto value = noteValueIndex(trimmedText(type));
  if (!value || *value + 1 >= noteValues().size()) return;
  type.text().set(noteValues()[*value + 1].type);
  if (ratio == Rational(1)) {
    note.remove_child(tm);
  } else {
    // In a tuplet too.
    tm.child("actual-notes").text().set(ratio.denominator());
    tm.child("normal-notes").text().set(ratio.numerator());
  }
}

void dropPair(const Impl& s, const MarkPair& p) {
  if (std::strcmp(p.start.name(), "tremolo") == 0 && p.from != p.to) {
    for (const NoteId end : {p.from, p.to}) {
      for (const NoteId c : s.chordOf(end)) unhalve(s.elements[c]);
    }
  }
  removeMark(p.start);
  removeMark(p.stop);
  for (const auto m : p.between) removeMark(m);
}

/// Before `id` stops being a note: its slurs close in to the notes still
/// under them, and its other pairs go. `keep` names marks to leave alone.
void releasePairs(Impl& s, NoteId id, Names closing, Names keep) {
  for (const MarkPair& p : pairsOf(s, s.notes[id].part)) {
    if (p.from != id && p.to != id) continue;
    const char* const name = p.start.name();
    if (isOneOf(name, keep)) continue;
    const bool atStart = p.from == id;
    const NoteId other = atStart ? p.to : p.from;
    NoteId next = kNoNote;
    if (isOneOf(name, closing) && other != id) {
      const int step = atStart ? 1 : -1;
      next = s.besideInLine(id, step);
      while (next != kNoNote && s.notes[next].isRest) {
        next = s.besideInLine(next, step);
      }
      const NoteId end = s.chordOf(other).front();
      const bool inside =
          next != kNoNote && (atStart ? placeOf(s, next) < placeOf(s, end)
                                      : placeOf(s, end) < placeOf(s, next));
      if (!inside) next = kNoNote;
    }
    if (next == kNoNote) {
      dropPair(s, p);
    } else {
      const auto mark = atStart ? p.start : p.stop;
      copyMark(s.elements[next], mark);
      removeMark(mark);
    }
  }
}

// ---- Beams ------------------------------------------------------------------

std::string mainBeam(const Impl& s, NoteId id) {
  for (const auto b : s.elements[id].children("beam")) {
    if (numberOf(b) == "1") return trimmedText(b);
  }
  return {};
}

/// Takes the beams off every note of the group `head` is beamed in.
void dropBeamGroup(Impl& s, NoteId head) {
  const std::string own = mainBeam(s, head);
  std::vector<NoteId> group{head};
  const auto walk = [&](int step, const char* last, const char* past) {
    if (own.empty() || own == last) return;
    for (NoteId i = s.besideInLine(head, step); i != kNoNote;
         i = s.besideInLine(i, step)) {
      // Graces beamed among themselves can stand inside a group, and the
      // other way around.
      if (s.notes[i].isGrace != s.notes[head].isGrace) continue;
      const std::string beam = mainBeam(s, i);
      if (beam == past) return;
      group.push_back(i);
      if (beam == last) return;
    }
  };
  walk(-1, "begin", "end");
  walk(1, "end", "begin");
  for (const NoteId g : group) {
    for (const NoteId c : s.chordOf(g)) removeAll(s.elements[c], {"beam"});
  }
}

// ---- Chords -----------------------------------------------------------------

/// Hands what belongs to the chord rather than to the note `from` over to
/// `to`, another note of the chord.
void handOver(xml_node from, xml_node to) {
  for (const char* name : {"voice", "stem", "beam"}) {
    if (to.child(name)) continue;
    for (const auto c : from.children(name)) insertCopy(to, c);
  }
  for (const auto lyric : from.children("lyric")) {
    const auto verse = numberOf(lyric);
    const auto same = to.find_child([&](xml_node c) {
      return std::strcmp(c.name(), "lyric") == 0 && numberOf(c) == verse;
    });
    if (!same) insertCopy(to, lyric);
  }
  for (const auto m : marksOf(from)) {
    if (std::strcmp(m.parent().name(), "technical") == 0) continue;
    if (isOneOf(m.name(), {"tied", "glissando", "slide", "non-arpeggiate",
                           "accidental-mark"})) {
      continue;
    }
    copyMark(to, m);
  }
  if (auto grace = to.child("grace")) {
    for (const auto a : from.child("grace").attributes()) {
      if (!grace.attribute(a.name())) grace.append_copy(a);
    }
  }
}

Rational lengthOf(xml_node note) {
  const auto d = parseDecimal(trimmedText(note.child("duration")));
  return d && !d->isNegative() ? *d : Rational(0);
}

/// Makes `note`, new and after a chord, a rest that is not shown: a <forward>
/// may not count towards the measure's length. `head` is that of the chord.
void writeHiddenRest(xml_node note, const Rational& duration, xml_node head) {
  note.append_attribute("print-object").set_value("no");
  note.append_child("rest");
  note.append_child("duration").text().set(decimal(duration).c_str());
  for (const char* name : {"voice", "staff"}) {
    if (const auto c = head.child(name)) insertCopy(note, c);
  }
}

/// Puts another note in the place of `head`, the first of a chord, and gives
/// it back. `rest` are the others.
///
/// What follows starts where the first note ends, so it is one as long as
/// `head`, or else the difference is made up for.
xml_node promote(xml_node head, const std::vector<xml_node>& rest) {
  auto parent = head.parent();
  const Rational length = lengthOf(head);
  for (auto e : rest) {
    if (lengthOf(e) != length) continue;
    if (e != rest.front()) e = parent.insert_move_before(e, head);
    removeAll(e, {"chord"});
    return e;
  }
  auto first = rest.front();
  removeAll(first, {"chord"});
  const Rational gap = length - lengthOf(first);
  if (gap.isNegative()) {
    auto back = parent.insert_child_after("backup", rest.back());
    back.append_child("duration").text().set(decimal(gap.abs()).c_str());
  } else {
    writeHiddenRest(parent.insert_child_after("note", rest.back()), gap, head);
  }
  return first;
}

/// For a note of a chord that is to go: where the measure is only as long as it
/// says, a hidden rest takes that over. `last` is the end of the chord.
void keepLength(Impl& s, const Note& n, xml_node last) {
  const Rational end = n.onset + n.duration;
  for (const Note& o : s.notes) {
    if (o.measure == n.measure && o.id != n.id && o.onset + o.duration >= end) {
      return;
    }
  }
  const auto head = s.elements[s.chordOf(n.id).front()];
  const Rational gap = lengthOf(s.elements[n.id]) - lengthOf(head);
  if (gap.isNegative() || gap.isZero()) return;
  auto parent = last.parent();
  auto back = parent.insert_child_after("backup", last);
  back.append_child("duration").text().set(decimal(gap).c_str());
  writeHiddenRest(parent.insert_child_after("note", last), gap, head);
}

EditResult reread(Impl& s, xml_node e) {
  s.read();
  const auto at = std::find(s.elements.begin(), s.elements.end(), e);
  if (at == s.elements.end()) return {};
  return {EditError::none, static_cast<NoteId>(at - s.elements.begin())};
}

EditResult refuse(EditError why) { return {why, kNoNote}; }

}  // namespace

void writePitch(xml_node note, const Pitch& pitch) {
  removeAll(note, {"pitch", "unpitched", "rest"});
  auto p = insertNew(note, "pitch");
  const char step[] = {pitch.step, '\0'};
  p.append_child("step").text().set(step);
  const long cents = std::lround(pitch.alter * 100);
  if (cents != 0) {
    const std::string alter =
        (cents < 0 ? "-" : "") + decimal(Rational(std::labs(cents), 100));
    p.append_child("alter").text().set(alter.c_str());
  }
  p.append_child("octave").text().set(pitch.octave);
}

EditResult Score::setPitch(NoteId id, const Pitch& pitch) {
  Impl& s = *impl_;
  if (!s.has(id)) return refuse(EditError::noSuchNote);
  if (s.notes[id].isRest) return refuse(EditError::isRest);
  if (!s.notes[id].pitch) return refuse(EditError::notPitched);
  if (!isWritable(pitch)) return refuse(EditError::badPitch);
  const auto chain = allTied(s, id);
  for (const NoteId t : chain) {
    if (chordHasKey(s, t, pitch.midi(), t)) {
      return refuse(EditError::pitchInChord);
    }
  }
  if (std::all_of(chain.begin(), chain.end(), [&](NoteId t) {
        return samePitch(*s.notes[t].pitch, pitch);
      })) {
    return {EditError::none, id};
  }
  const xml_node e = s.elements[id];
  for (const NoteId t : chain) {
    writePitch(s.elements[t], pitch);
    removeAll(s.elements[t], {"accidental"});
    for (const auto m : marksOf(s.elements[t])) {
      if (isOneOf(m.name(), {"string", "fret"})) removeMark(m);
    }
  }
  return reread(s, e);
}

EditResult Score::deleteNote(NoteId id) {
  Impl& s = *impl_;
  if (!s.has(id)) return refuse(EditError::noSuchNote);
  const Note& n = s.notes[id];
  if (n.isRest) return refuse(EditError::isRest);
  xml_node e = s.elements[id];

  if (n.tiedFrom != kNoNote && tiedOnFrom(s, n.tiedFrom).size() == 1) {
    dropTie(s.elements[n.tiedFrom], "start");
  }
  for (const NoteId t : tiedOnFrom(s, id)) dropTie(s.elements[t], "stop");

  const auto chord = s.chordOf(id);
  if (chord.size() > 1) {
    releasePairs(s, id, {}, {"slur", "tremolo", "wavy-line", "tuplet"});
    std::vector<xml_node> rest;
    for (const NoteId c : chord) {
      if (c != id) rest.push_back(s.elements[c]);
    }
    if (n.isChord) keepLength(s, n, s.elements[chord.back()]);
    const xml_node first = n.isChord ? s.elements[chord.front()]
                                     : promote(e, rest);
    handOver(e, first);
    for (const auto m : marksOf(e)) {
      // Marks the ends of the chord it brackets.
      if (std::strcmp(m.name(), "non-arpeggiate") == 0) {
        const bool top = std::strcmp(typeOf(m), "top") == 0;
        copyMark(top && rest.back() != first ? rest.back() : first, m);
      }
    }
    if (rest.size() == 1) {
      for (const auto m : marksOf(first)) {
        if (isOneOf(m.name(), {"arpeggiate", "non-arpeggiate"})) removeMark(m);
      }
    }
    e.parent().remove_child(e);
    return reread(s, first);
  }

  dropBeamGroup(s, id);
  if (n.isGrace) {
    releasePairs(s, id, {"slur", "tuplet"}, {});
    e.parent().remove_child(e);
    s.read();
    return {};
  }
  releasePairs(s, id, {"slur"}, {"tuplet"});
  removeAll(e, {"pitch", "unpitched", "tie", "instrument", "accidental",
                "stem", "notehead", "notehead-text", "lyric", "play",
                "listen"});
  for (const auto m : marksOf(e)) {
    if (!isOneOf(m.name(), {"tuplet", "fermata"})) removeMark(m);
  }
  insertNew(e, "rest");
  return reread(s, e);
}

EditResult Score::restToNote(NoteId id, const Pitch& pitch) {
  Impl& s = *impl_;
  if (!s.has(id)) return refuse(EditError::noSuchNote);
  const Note& n = s.notes[id];
  if (!n.isRest) return refuse(EditError::notRest);
  if (!isWritable(pitch)) return refuse(EditError::badPitch);
  xml_node e = s.elements[id];

  // A rest filling the measure is drawn as a whole rest whatever its length,
  // and may leave its value out. Any other keeps the value it is written
  // with, which an imported MIDI's does not always match.
  const bool fills =
      std::strcmp(e.child("rest").attribute("measure").value(), "yes") == 0 ||
      (n.onset.isZero() && n.duration == s.measureLengths[n.measure]);
  if (!n.notatedLength || (fills && *n.notatedLength != n.duration)) {
    const Rational ratio = tupletRatio(e.child("time-modification"));
    const auto value =
        noteValueOf(n.duration * Rational(ratio.denominator(),
                                          ratio.numerator()));
    if (!value) return refuse(EditError::noNoteValue);
    removeAll(e, {"type", "dot"});
    insertNew(e, "type").text().set(value->type);
    for (int i = 0; i < value->dots; ++i) insertNew(e, "dot");
  }
  writePitch(e, pitch);
  e.remove_attribute("print-object");
  return reread(s, e);
}

EditResult Score::addToChord(NoteId id, const Pitch& pitch) {
  Impl& s = *impl_;
  if (!s.has(id)) return refuse(EditError::noSuchNote);
  const Note& n = s.notes[id];
  if (n.isRest) return refuse(EditError::isRest);
  if (!n.pitch) return refuse(EditError::notPitched);
  if (!isWritable(pitch)) return refuse(EditError::badPitch);
  if (chordHasKey(s, id, pitch.midi(), kNoNote)) {
    return refuse(EditError::pitchInChord);
  }
  const auto chord = s.chordOf(id);
  const xml_node last = s.elements[chord.back()];
  auto added = last.parent().insert_copy_after(s.elements[id], last);
  xml_node arpeggio;
  for (const auto m : marksOf(s.elements[id])) {
    if (isOneOf(m.name(), {"arpeggiate", "non-arpeggiate"})) arpeggio = m;
  }
  removeAll(added, {"lyric", "tie", "beam", "notations", "accidental",
                    "chord", "notehead-text", "play", "listen"});
  added.remove_attribute("id");
  added.remove_attribute("print-object");
  insertNew(added, "chord");
  writePitch(added, pitch);
  // Each note of a rolled chord says so.
  if (arpeggio) copyMark(added, arpeggio);
  return reread(s, added);
}

}  // namespace ismel
