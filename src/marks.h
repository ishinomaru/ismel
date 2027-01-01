#pragma once

#include <initializer_list>
#include <map>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "score_impl.h"

namespace ismel {

using Names = std::initializer_list<const char*>;

bool isOneOf(const char* name, Names names);

/// The marks written as a start on one note and a stop on another. What stands
/// here is kept whole by the edits and where a score is written out.
inline constexpr Names kPairedMarks = {
    "slur",  "tremolo",   "wavy-line", "glissando",
    "slide", "hammer-on", "pull-off",  "tuplet"};
/// Whether a paired mark may go over a bar line.
bool goesOverBars(const char* name);

/// The lines written with a start and a stop in directions, kept whole where a
/// score is written out.
inline constexpr Names kLines = {"wedge", "octave-shift", "pedal", "dashes",
                                 "bracket"};

/// The elements inside the <notations> of `note`: the notations themselves,
/// and those grouped in <ornaments>, <technical> or <articulations>.
std::vector<pugi::xml_node> marksOf(pugi::xml_node note);
/// The same, from its first <notations>.
std::vector<pugi::xml_node> marksFrom(pugi::xml_node notations);

std::string_view attributeOf(pugi::xml_node e, const char* name);
const char* typeOf(pugi::xml_node e);
/// The `number` as written, "1" without one.
std::string numberOf(pugi::xml_node e);

bool hasElements(pugi::xml_node e);
/// Takes `mark` out, and what held it as far up as the <note> when that is
/// left empty.
void removeMark(pugi::xml_node mark);

/// The <attributes> before anything in the measure takes time.
std::vector<pugi::xml_node> leadingAttributes(pugi::xml_node measure);

/// The <root> or <bass> of a chord name, as `prefix` says, at octave 4.
std::optional<Pitch> namedPitch(pugi::xml_node e, const std::string& prefix);

/// Reading position: when the note starts, then where it is written, which
/// puts grace notes around their principal.
std::pair<Rational, NoteId> placeOf(const Score::Impl& s, NoteId id);

/// Two ends of one of kPairedMarks.
struct MarkPair {
  NoteId from = kNoNote;
  NoteId to = kNoNote;
  pugi::xml_node start;
  pugi::xml_node stop;
  std::vector<pugi::xml_node> between;  // type="continue".
};

/// The complete pairs of a part. A start or stop without its other end is in
/// none.
std::vector<MarkPair> pairsOf(const Score::Impl& s, int part);

/// The strokes of a tremolo between two notes, up to 8.
int strokesOf(const MarkPair& tremolo);

/// A line written with a start and a stop in directions, such as a hairpin, by
/// the part, the staff and the `number`.
struct LineKey {
  int part;
  int staff;
  std::string number;

  bool operator<(const LineKey& o) const {
    return std::tie(part, number, staff) < std::tie(o.part, o.number, o.staff);
  }
};

/// The open line that a stop at `key` ends: the one there, or else one on
/// another staff of the part, as a stop may be written.
template <typename T>
auto lineEndedAt(std::map<LineKey, T>& open, const LineKey& key) {
  const auto own = open.find(key);
  if (own != open.end()) return own;
  const auto other = open.lower_bound({key.part, 0, key.number});
  return other != open.end() && other->first.part == key.part &&
                 other->first.number == key.number
             ? other
             : open.end();
}

}  // namespace ismel
