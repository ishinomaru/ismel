#pragma once

#include <optional>
#include <string>
#include <vector>

#include "ismel/score.h"

namespace ismel {

/// A score with its repeats, endings and jumps written out, to be read
/// straight through. Edits go to the score it is made from, which is then
/// unrolled again.
struct Unrolled {
  Score score;

  // Where what it has comes from, by its own measures and notes.

  std::vector<size_t> measures;
  std::vector<int> passes;    // Which time through its measure, from 1.
  std::vector<NoteId> notes;  // The same <note> in the score.
  /// By measure and part: the verse that is sung there as the first, or ""
  /// where the verses are as written.
  std::vector<std::vector<std::string>> verses;
};

/// Empty for a score that has nothing to write out, or whose parts do not have
/// the same number of measures.
///
/// A measure played several times has the k-th verse the k-th time, on the
/// line of the first, and all of them when it has no k-th; one in a later
/// ending the verse of the time that is for. Where a measure
/// follows another than in the score, what holds there is stated again: clef,
/// key, time, transposition, tempo and swing. Ties and slurs that lead nowhere
/// are cut, and hairpins, octave lines, pedals and dashes closed and opened
/// anew. Measures keep their numbers. Those never played are not there.
std::optional<Unrolled> unroll(const Score& score);

}  // namespace ismel
