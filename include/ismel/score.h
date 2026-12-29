#pragma once

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ismel/rational.h"

namespace ismel {

/// A note's index in Score::notes(). Edits renumber notes: use the id an edit
/// returns, not one held from before it.
using NoteId = int;
constexpr NoteId kNoNote = -1;

struct Pitch {
  char step = 'C';  // 'A' to 'G'.
  double alter = 0;  // Semitones; a quarter tone is 0.5.
  int octave = 4;

  /// The MIDI key, a microtone rounded to the nearest semitone.
  int midi() const;
  /// In semitones, a quarter tone up as the next one.
  int wholeAlter() const;
};

struct KeySignature {
  int fifths = 0;
  std::string mode;  // Empty when not written.
  bool printed = true;
};

struct TimeSignature {
  struct Group {
    std::string beats;  // As written; may itself be a sum, "3+2".
    int beatType = 4;
  };
  std::vector<Group> groups;  // Empty for senza-misura.
  std::string symbol;
  bool printed = true;

  /// The measure length the signature asks for, if it asks for one.
  std::optional<Rational> length() const;

  struct Beats {
    int count = 4, type = 4;
  };
  /// All its groups as one, in the shortest of their beats: 5/8 for 3+2/8,
  /// and 7/8 for 2/4 + 3/8. None for numbers out of all measure.
  std::optional<Beats> beats() const;
};

struct Clef {
  std::string sign;
  std::optional<int> line;
  int octaveChange = 0;
};

struct Attributes {
  Rational divisions{1};  // Per quarter note. MusicXML allows a decimal.
  int staves = 1;
  /// Empty before any <key>, and for a non-traditional key (<key-step>).
  std::optional<KeySignature> key;
  /// Of staves with a <key> of their own.
  std::map<int, std::optional<KeySignature>> staffKeys;
  std::optional<TimeSignature> time;
  std::map<int, Clef> clefs;  // By staff, from 1.
  /// Written to sounding in semitones, by staff. Staff 0 holds a <transpose>
  /// without a number, which applies to every staff.
  std::map<int, int> transpose;
  bool doubled = false;  // The last <transpose> with an octave of <double>.

  const std::optional<KeySignature>& keyFor(int staff) const;
  int transposeFor(int staff) const;
};

struct Lyric {
  std::string number;  // The verse label, "1" when the file gives none.
  /// Syllables sung on one note are joined by their <elision>, U+203F when
  /// that is empty.
  std::string text;
  std::string syllabic;
  bool extend = false;     // Goes on in a line through the notes after.
  bool extendEnd = false;  // Such a line ends at this note.
  bool above = false;  // Of the staff.
  bool printed = true;
};

/// A <note>: pitched, unpitched, or a rest.
struct Note {
  NoteId id = kNoNote;
  int part = 0;     // Index into Score::parts().
  int measure = 0;  // Index into Part::measures.
  int staff = 1;
  std::string voice;  // "1" when not written.
  /// Notes of one line of music in the measure share a layer, which follows
  /// a voice across staves. A voice number reused on another staff after a
  /// <backup> is another layer, and so is what follows a <backup> in a file
  /// without <voice>.
  int layer = 0;

  /// From the start of the measure, in whole notes. An after-grace takes the
  /// onset of the note it follows.
  Rational onset;
  Rational duration;  // Zero for a grace note.
  /// The length the note value shows: <type>, dots and tuplet ratio. Empty
  /// without a <type>.
  std::optional<Rational> notatedLength;

  bool isChord = false;  // Shares the onset of the note before it.
  bool isGrace = false;
  bool isAfterGrace = false;  // No principal note follows it in its layer.
  bool isCue = false;
  bool isRest = false;
  bool printed = true;

  std::optional<Pitch> pitch;  // Written. Empty for a rest or unpitched note.
  /// Where an unpitched note, or a rest that says so, sits on the staff.
  std::optional<Pitch> displayPitch;
  std::optional<int> soundingKey;  // `pitch` through the part's transpose.

  bool tieStart = false;  // As written; it may reach nothing.
  bool tieStop = false;
  NoteId tiedFrom = kNoNote;
  /// A tie can lead into each of several endings. This is then the note in
  /// the first; the others have this note as their `tiedFrom`.
  NoteId tiedTo = kNoNote;

  std::vector<Lyric> lyrics;
};

struct Measure {
  std::string number;  // MusicXML's label; may repeat or skip.
  bool implicit = false;  // It has no number to show, as a pickup.
  /// In force at the start: those carried in, with every <attributes> written
  /// at time 0 of the measure applied.
  Attributes attributes;
  std::vector<NoteId> notes;
};

struct Part {
  std::string id;
  std::string name;
  std::string abbreviation;
  bool namePrinted = true, abbreviationPrinted = true;
  /// Its notes are drums, as its <midi-instrument>s say or as it has no others.
  bool percussion = false;
  std::vector<Measure> measures;
  /// How many staves it ever has; at least one.
  int staffCount() const;
};

enum class EditError {
  none,
  noSuchNote,
  isRest,          // The edit needs a note.
  notRest,         // The edit needs a rest.
  notPitched,      // The edit needs a pitched note.
  badPitch,        // The pitch cannot be written.
  pitchInChord,    // The chord already has that key.
  noNoteValue,     // No single note value fills the rest.
};

struct EditResult {
  EditError error = EditError::none;
  /// The note the edit made or changed, in the edited score.
  NoteId note = kNoNote;

  explicit operator bool() const { return error == EditError::none; }
};

/// A score read from partwise MusicXML, and the edits on it.
///
/// The XML stays the source of truth. Edits change it and the model is read
/// again from it, so what the model does not know about survives being
/// written back.
class Score {
 public:
  /// Null for anything but well-formed partwise MusicXML, with the reason in
  /// `error` when given.
  static std::optional<Score> parse(std::string_view xml,
                                    std::string* error = nullptr);

  Score(Score&&) noexcept;
  Score& operator=(Score&&) noexcept;
  ~Score();

  const std::vector<Part>& parts() const;
  /// Every note, rests included, by part, measure and document order.
  const std::vector<Note>& notes() const;

  /// Where each measure starts from the start of the score, in whole notes.
  const std::vector<Rational>& measureStarts() const;
  /// Where the last note or <forward> of any part ends (a forward counting
  /// up to the time signature), or the signature's length when empty.
  const std::vector<Rational>& measureLengths() const;

  /// As its file has them, without the white space around them; else empty.
  std::string title() const;
  std::string composer() const;

  /// The notes sounding together with `id`, its chord's first note first.
  std::vector<NoteId> chordOf(NoteId id) const;

  /// The score as UTF-8 MusicXML.
  std::string toXml() const;
  /// One note's <note> element. Empty for an unknown id.
  std::string noteXml(NoteId id) const;

  // Edits. None changes the timing of anything else in the measure, but for
  // the grace notes that end a voice when what they follow is deleted. One
  // that fails leaves the score as it was.

  /// Moves `id`, and every note tied to it, to `pitch`. The written
  /// accidental and the tablature position go, as they no longer match.
  EditResult setPitch(NoteId id, const Pitch& pitch);

  /// Takes `id` out. A note on its own becomes a rest of the same length,
  /// whose id is returned. One note of a chord goes, and the id is that of
  /// the chord's first note. A grace note goes, and there is no id.
  ///
  /// Marks that pair the note with another are not left half open: its ties
  /// and glissandos go, a slur closes in to the next note under it, and the
  /// beam group is left with flags.
  EditResult deleteNote(NoteId id);

  /// Turns the rest `id` into a note of the same length.
  EditResult restToNote(NoteId id, const Pitch& pitch);

  /// Adds a note to the chord of `id`, or makes one, of the same length.
  EditResult addToChord(NoteId id, const Pitch& pitch);

  // For the library's own use.
  struct Impl;
  explicit Score(std::unique_ptr<Impl> impl);
  const Impl& impl() const { return *impl_; }

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace ismel
