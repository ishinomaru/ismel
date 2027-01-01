#pragma once

#include <array>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "glyphs.h"
#include "marks.h"
#include "ismel/layout.h"

namespace ismel {

using MeasureText = std::function<double(std::string_view, TextStyle, double)>;

/// Graces and cues are drawn at this size.
constexpr double kSmall = 0.65;
constexpr double kLyricSize = 2.3;
constexpr double kHarmonySize = 2.6;
/// Between chord names.
constexpr double kNameGap = 0.5;
constexpr double kFretSize = 1.9;
/// The height of a five-line staff.
constexpr double kStaffHeight = 4;
/// Between the strings of a tablature, in steps.
constexpr int kStringSteps = 3;
/// How far a bend or its release reaches to the right.
constexpr double kBendWidth = 1.4;
/// After each grace note.
constexpr double kGraceGap = 0.4;

/// A string pulled up by so many semitones, or let back down.
struct Bend {
  enum Kind { up, before, release };
  Kind kind = up;
  double by = 0;
};

/// Vertical places on a staff are counted in steps, half a staff space each,
/// down from the top line.
struct Head {
  NoteId id = kNoNote;
  int step = 0;
  const Glyph* glyph = nullptr;
  /// On a tablature: what stands on the string in place of the glyph.
  std::string fret;
  /// The file shows an accidental, and that in parentheses or as cautionary.
  bool asksSign = false, asksParens = false;
  char around = 0;   // The bracket it is in: '(', or '<' for a fret.
  double width = 0;  // Of the fret.
  std::vector<Bend> bends;
  double x = 0;  // From the chord's own place.
  const Glyph* accidental = nullptr;
  bool parens = false;
  double accidentalX = 0;
  bool shown = true;      // Of a notation. A hidden one keeps its room.
  bool letsRing = false;  // With a tie to nothing.
  bool isBracketed = false;
};

/// An articulation mark, by which side of the note it is on.
struct Articulation {
  const char* name;  // In MusicXML.
  const Glyph* above;
  const Glyph* below;
  bool small = false;  // Goes between the staff lines.
};

/// A sign over or under a chord. Those of the lowest kind are nearest.
struct Sign {
  enum Kind { finger, string, playing, ornament, fermata };
  Kind kind = playing;
  std::vector<const Glyph*> glyphs;  // Side by side.
  int side = 0;                      // 1 above, -1 below, 0 as is usual.
  int step = 0;                      // Of the note it is written to.
  bool late = false;                 // Between this chord and the next.
  const Glyph* accidental = nullptr;
  double scale = 1;
};

enum class BeamPart : char { none, begin, middle, end, hookRight, hookLeft };

struct Syllable {
  std::string text;
  int verse = 0;        // A line of lyrics, from 0.
  bool hyphen = false;  // Joined to the next one.
  bool extend = false;
  bool ends = false;  // Without a text: the line of the one before ends here.
  bool above = false;
  double width = 0;
  TextStyle style = TextStyle::lyric;
  NoteId note = kNoNote;
  int lyric = -1;  // Of the note's.
};

/// The notes that share a stem, or a rest.
struct Chord {
  std::vector<NoteId> notes;  // As written.
  size_t measure = 0;
  int staff = 0;  // Index into Engraving::staves.
  int layer = 0;
  Rational onset, duration;

  int type = 5;  // Index into noteValues(): a quarter.
  int dots = 0;
  bool isRest = false;
  bool onTab = false;
  bool fillsMeasure = false;  // A rest drawn in the middle of the measure.
  bool isGrace = false;
  bool slash = false;
  double scale = 1;

  int direction = 1;  // Of the stem: 1 up, -1 down.
  /// The staff has another line of music in the measure, which fixes the
  /// direction.
  bool shared = false;
  /// 1 or -1 where the direction is not free to choose: the chord goes on in
  /// another staff.
  int fixedDirection = 0;
  /// As written: 1, -1, or 0. Drums follow it where they are the only line of
  /// music in the measure: what is a foot's is not told by how low it stands.
  int writtenDirection = 0;
  bool hasStem = false;
  int flags = 0;            // Flags or beams.
  std::vector<Head> heads;  // From the top. A rest has one.
  std::array<BeamPart, 6> beams{};
  int beamGroup = -1;
  int crossBeam = -1;
  int tremolo = 0;

  std::vector<int> graces;       // Chords before this one.
  std::vector<int> afterGraces;  // And after it.

  std::vector<const Articulation*> articulations;
  std::vector<Sign> signs;
  const Glyph* breath = nullptr;
  bool arpeggio = false;
  /// Some heads are in a bracket, as they are not to be rolled.
  bool hasBracket = false;
  /// Slides from or to no certain pitch: into the first head (1, a plop) or
  /// the last (-1, a scoop), and out of the first (1, a doit) or the last (-1,
  /// a fall).
  int slideIn = 0, slideOut = 0;
  std::vector<Syllable> lyrics;

  double shift = 0;  // Of `x` from its column.
  /// How far it reaches to each side of `x`, with all but lyrics.
  double left = 0, right = 0;
  /// The same from its column, with its graces.
  double before = 0, after = 0;
  /// How far before `x` the slide into it begins, and how far after it the
  /// slide out does.
  double slideInAt = 0, slideOutAt = 0;

  // Set when the system is drawn.
  double x = 0;
  double tip = 0;  // Where the stem ends.
  /// The stem ends at a beam that is placed only with the staves.
  bool stemLater = false;
  /// The far edge of its articulations, from the staff.
  std::optional<double> marksEnd;
  /// The right end and height of its trill sign.
  double trillX = 0, trillY = 0;

  /// On a tablature, of the note head the frets are centered on.
  double headWidth() const { return heads[0].glyph->right * scale; }
  /// Where a head ends, from the chord's place.
  double endOf(const Head& h) const {
    return h.x + (h.fret.empty() ? h.glyph->right * scale : h.width);
  }
  int top() const { return heads.front().step; }
  int bottom() const { return heads.back().step; }
};

struct Staff {
  int part = 0;
  int number = 1;  // In the part.
  int lines = 5;
  bool hasLyrics = false;
  bool hasSolfege = false;
  bool isSung() const { return hasLyrics || hasSolfege; }
  /// Lines of lyrics, by verse, for words that meet others of their label. In a
  /// system without any they take no room.
  std::set<int> spareVerses;
  bool isTab = false;
  /// A tablature of a part that is also in notation, where the rest of what
  /// there is to tell stands.
  bool isSecond = false;
  double height = kStaffHeight;
};

/// The staves of a part, which stand together.
struct PartStaves {
  int part = 0;
  size_t first = 0, last = 0;  // Indexes into Engraving::staves, both in it.
};

struct ClefSign {
  const Glyph* glyph = nullptr;
  double y = 0;      // Of the glyph.
  int topStep = 38;  // The diatonic number of the top line; F5 is 38.
  bool percussion = false;
  bool isTab = false;
};

struct ClefChange {
  size_t measure;
  Rational at;
  ClefSign clef;
};

enum class DirectionKind {
  words,
  tempo,
  rehearsal,
  harmony,
  dynamics,
  segno,
  coda,
  fermata,  // On a bar line.
};

/// A piece of a tempo: a note value, or else a text.
struct TempoPiece {
  std::string text;
  const Glyph* note = nullptr;
  bool dotted = false;
};

/// A sign or text at a time, above or below a staff.
struct Direction {
  DirectionKind kind = DirectionKind::words;
  int staff = 0;
  size_t measure = 0;
  Rational at;
  std::string text;
  bool below = false;
  std::vector<TempoPiece> pieces;  // Of a tempo, in place of the text.
  double width = 0;  // Of a chord name.
  int dashes = -1;      // The span that goes on from the words.
  bool isJump = false;  // Words such as "D.C.", which end at the bar line.
};

/// A line from one time to another: a hairpin, an octave line, the dashes after
/// words, or a pedal.
struct Span {
  enum Kind { crescendo, diminuendo, octave, dashes, pedal };
  Kind kind = crescendo;
  int staff = 0;
  size_t fromMeasure = 0, toMeasure = 0;
  Rational from, to;
  bool below = false;
  const Glyph* sign = nullptr;
  bool afterWords = false;
  bool line = false;  // Of a pedal, as well as or in place of the signs.
  /// Where a pedal is let up and pressed again at once, by measure and time.
  std::vector<std::pair<size_t, Rational>> changes;
};

struct Ending {
  size_t from = 0, to = 0;  // Measures, both in it.
  std::string text;
  bool closed = false;
};

enum class Barline {
  none,
  single,
  dashed,
  doubled,
  final,
  heavyLight,
  repeatStart,
  repeatEnd,
  repeatBoth,
};

/// A tie, slur or slide between two chords.
struct Curve {
  int from, to;
  NoteId fromNote, toNote;
  int side = 0;  // 1 above, -1 below, 0 as the stems ask.
  /// A tie whose start is not just before, as into a second ending: only its
  /// end is drawn. `from` is then `to`.
  bool incoming = false;
};

/// Strokes between two chords that alternate.
struct Tremolo {
  int from, to;
  int strokes;
};

struct Tuplet {
  int from = 0, to = 0;  // Chords.
  std::string number;
  bool bracket = false;
  int side = 0;
  int staff = 0;  // The one it is drawn at.
};

/// A beam over chords on several staves of a part, or the strokes of a tremolo
/// between two of them.
struct CrossBeam {
  std::vector<int> chords;
  int upper = 0, lower = 0;  // The outermost staves.
  /// 1 over all the chords, -1 under them, 0 between those on the upper staff
  /// and the others.
  int direction = 0;
  int strokes = 0;
};

/// How a note on a string is reached from another, as a text above.
struct Technique {
  int from = 0, to = 0;  // Chords.
  std::string text;
};

/// Staves that a bracket or brace joins.
struct Group {
  enum Symbol { none, bracket, square, brace, line };
  Symbol symbol = none;
  size_t first = 0, last = 0;  // Staves, both in it.
  bool joinsBars = false;
  std::string name, abbreviation;
  int level = 0;  // How many others are nearer to the staves.
};

struct MeasureInfo {
  Barline start = Barline::none;
  Barline end = Barline::single;
  /// What `end` is where the next measure is on another system.
  Barline endAlone = Barline::single;
  bool breaksBefore = false;
  bool turnsBefore = false;  // To a new page.
  /// Blank space the file asks for before it, within a system.
  double gapBefore = 0;
  std::string number;
  Rational length;
  /// Of measures drawn as one long rest: how many there are, in all of them,
  /// and whether this is the first.
  int run = 0;
  bool startsRun = false;
  /// A sign stands on the bar line after it, which no system may end at.
  bool goesOn = false;
};

/// Adds to a list that will have a few: to grow from one takes a new piece of
/// memory for each of the first.
template <typename T>
void addTo(std::vector<T>& list, T item) {
  if (list.capacity() == 0) list.reserve(8);
  list.push_back(std::move(item));
}

/// A score as it will be drawn, but for where: its notes gathered in chords,
/// and what is written about them.
struct Engraving {
  std::vector<Staff> staves;
  std::vector<PartStaves> parts;
  std::vector<Group> groups;
  bool hasGroups = false;  // The file tells which staves belong together.
  std::vector<Chord> chords;
  std::vector<int> chordOfNote;  // By note; -1 for one that is not shown.
  /// By staff, then measure: the chords, graces aside, in order of time.
  std::vector<std::vector<std::vector<int>>> columns;
  /// The same with the graces, on the staff they stand on, which may not be
  /// that of their principal.
  std::vector<std::vector<std::vector<int>>> chordsOn;
  /// By staff, then measure: whether nothing at all is written there.
  std::vector<std::vector<char>> blank;
  /// The same: 1, 2 or 4 where a sign stands for that many measures before, in
  /// the first of as many.
  std::vector<std::vector<char>> repeats;
  std::vector<std::vector<int>> beamGroups;
  std::vector<MeasureInfo> measures;
  /// By staff, then measure. The time is null where there is none.
  std::vector<std::vector<int>> keys;
  std::vector<std::vector<const TimeSignature*>> times;
  std::vector<std::vector<ClefChange>> clefs;  // By staff, in order of time.
  std::vector<Direction> directions;
  std::vector<Span> spans;
  std::vector<Ending> endings;
  /// Pairs of chords on the staves of one part, as are the tuplets and
  /// tremolos.
  std::vector<Curve> ties, slurs, slides, trills;
  /// Chords spread over two staves: the part with the stem's end, and another
  /// the stem goes on to.
  std::vector<std::pair<int, int>> spread;
  std::vector<Tuplet> tuplets;
  std::vector<Tremolo> tremolos;
  std::vector<CrossBeam> crossBeams;
  std::vector<Technique> techniques;

  /// The clef in force from a time on.
  const ClefSign& clefAt(int staff, size_t measure, const Rational& at) const;
};

/// Reads what is to be drawn. `measure` gives the widths of the lyrics. Throws
/// std::length_error for more staves times measures than any score has.
Engraving engrave(const Score::Impl& score, const LayoutOptions& options,
                  const MeasureText& measure);

/// The room there is at least for a tie to nothing.
constexpr double kRing = 1;
/// How far a slide from or to no certain pitch goes, across and up or down,
/// and the space between it and what it is beside.
constexpr double kSlideWidth = 1.2, kSlideHeight = 1.6, kSlideGap = 0.25;

double lyricScaleOf(const LayoutOptions& options);

/// The room graces take, with a gap after each.
double gracesWidth(const Engraving& e, const std::vector<int>& graces);

/// How many steps a pitch is above C0.
int diatonicOf(const Pitch& p);

}  // namespace ismel
