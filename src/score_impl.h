#pragma once

#include "ismel/score.h"
#include "pugixml.hpp"

namespace ismel {

/// A staff past this is read past.
constexpr int kMaxStaff = 100;

struct Score::Impl {
  pugi::xml_document document;
  size_t fileSize = 0;  // About what it takes to write the document.
  std::vector<pugi::xml_node> elements;  // The <note> of each note.
  std::vector<Part> parts;
  std::vector<Note> notes;
  std::vector<Rational> measureStarts;
  std::vector<Rational> measureLengths;
  /// Where in its measure each note is written: the onset, but for an
  /// after-grace, which comes where the note before it ends.
  std::vector<Rational> written;

  /// An <attributes>, <direction>, <harmony>, <figured-bass>, <barline>,
  /// <print> or <sound>, and where in its measure it stands, by its <offset> too.
  struct Other {
    int part;
    size_t measure;
    Rational at;
    pugi::xml_node element;
    /// Of a <harmony>: written to sounding in semitones, as that of the notes.
    int transpose = 0;
  };
  std::vector<Other> others;

  /// Rebuilds everything but `document` from it.
  void read();

  /// Takes a copy of the document of `from`, with `elements` and `others` for
  /// it and nothing else. That takes a fraction of reading it.
  void copyElements(const Impl& from);

  bool has(NoteId id) const {
    return id >= 0 && id < static_cast<int>(notes.size());
  }
  std::vector<NoteId> chordOf(NoteId id) const;
  /// Whether a note is in a chord with the one before it.
  bool isJoined(NoteId id) const;

  /// The next (`step` 1) or previous (-1) note, rest or chord head in the
  /// line of music `id` is in.
  NoteId besideInLine(NoteId id, int step) const;

  std::string title() const;
  std::string composer() const;

 private:
  /// By measure: where the first of its run of endings starts, for a measure
  /// that starts a later one. Empty for any other.
  std::vector<std::optional<size_t>> firstEndings() const;
  std::vector<NoteId> previousInLine() const;
  void findPercussion();
  void linkTies();
};

/// The children of a <note>, found in one go: to ask for one by name goes
/// through them all. Of several with a name it is the first.
struct NoteParts {
  explicit NoteParts(pugi::xml_node note);

  pugi::xml_node grace, chord, cue, pitch, unpitched, rest, duration, tie,
      voice, type, dot, accidental, timeModification, stem, notehead, staff,
      beam, notations, lyric;
};

/// Whether two notes of a part are in one line of music.
bool sameLine(const Note& a, const Note& b);

/// Without surrounding white space.
std::string_view trim(std::string_view s);

/// The text directly inside `e`.
std::string rawText(pugi::xml_node e);
/// The same, trimmed of surrounding white space.
std::string trimmedText(pugi::xml_node e);

/// A MusicXML decimal. Empty when `s` is not one, or has more than 15 whole
/// digits.
std::optional<Rational> parseDecimal(std::string_view s);

/// What a <pitch> or <unpitched> says. Empty when it is not complete.
std::optional<Pitch> pitchOf(pugi::xml_node e, const char* stepName,
                             const char* octaveName);

/// A number read as an integer, a decimal rounded. Empty for anything else.
std::optional<int> intOf(pugi::xml_node e);
std::optional<int> staffNumberOf(pugi::xml_node e);

/// Puts `pitch` in place of what the <note> has.
void writePitch(pugi::xml_node note, const Pitch& pitch);

/// Whether `e` is not marked print-object="no".
bool isPrinted(pugi::xml_node e);

/// The <staff> that `e` is written to.
int staffOf(pugi::xml_node e);

/// What a <duration> says, in whole notes.
Rational spanOf(pugi::xml_node duration, const Rational& divisions);

/// What a <time-modification> says, normal over actual; 1 without one.
Rational tupletRatio(pugi::xml_node timeModification);

struct NoteValue {
  const char* type;
  Rational length;
};
/// Every <type>, longest first.
const std::vector<NoteValue>& noteValues();
/// Which of them a <type> is.
std::optional<size_t> noteValueIndex(std::string_view type);

/// How many there are like `first`, such as the <dot>s of a note, with it.
int countFrom(pugi::xml_node first);
/// `length` with so many dots, no more than 30.
Rational dotted(const Rational& length, int dots);

/// From 0 up to `b`, also where `a` is negative.
int floorMod(int a, int b);

}  // namespace ismel
