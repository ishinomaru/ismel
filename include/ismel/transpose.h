#pragma once

#include "ismel/score.h"

namespace ismel {

struct Transposition {
  /// Moves the whole score, but for percussion.
  int semitones = 0;
  /// Writes the parts of transposing instruments as they sound.
  bool concertPitch = false;
};

/// The score moved, with the same notes by the same ids. Its keys move along,
/// to one of at most seven sharps or flats, and each note stays in its place in
/// the key, though not with a double sharp or flat for a single one. Chord
/// names move too. Frets and chord diagrams go.
Score transposed(const Score& score, const Transposition& by);

}  // namespace ismel
