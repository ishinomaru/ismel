#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ismel/score.h"

namespace ismel {

/// What a text is, for the host to choose a font by.
enum class TextStyle {
  title,
  composer,
  partName,
  measureNumber,
  lyric,
  words,      // Expressions, in italics.
  tempo,      // In bold.
  rehearsal,  // In bold.
  harmony,
  ending,
  fret,  // And other texts for strings, without serifs.
  solfege,
  pageNumber,
};

/// Seven degrees, each from two semitones down to two up.
constexpr size_t kSolfegeCount = 7 * 5;

/// A sheet of paper, in staff spaces, and its margins. As it is, A4 with
/// staves 7 mm high.
struct PageSize {
  double width = 119.05, height = 168.37;
  double left = 5.67, top = 5.67, right = 5.67, bottom = 5.67;
};

/// The one the file asks for.
std::optional<PageSize> pageSizeOf(const Score& score);

/// Which measures have their numbers over them: none, the first of each system,
/// or all, but never the first of the score.
enum class MeasureNumbers { none, ofSystems, ofMeasures };

/// All lengths are in staff spaces, the distance between two staff lines, with
/// x to the right and y down.
struct LayoutOptions {
  /// Systems are broken to fit and spread to fill it. 0 puts the whole score
  /// on one endless system.
  double width = 100;

  /// Puts the systems on pages of this size, one page under the other, in place
  /// of `width`. With a system higher than that they are larger, in the same
  /// proportions, for it to fit: as with smaller staves on the same paper.
  std::optional<PageSize> page;
  bool pageNumbers = true;

  /// Which parts to show, by index. Those past its end are shown.
  std::vector<bool> parts;

  /// Breaks systems and pages where the file does, as well as where they are
  /// full.
  bool fileBreaks = false;

  bool title = true;
  bool composer = true;  // Under the title, if that is drawn.
  /// It is made smaller where it is wider than the paper.
  double titleSize = 4;
  bool partNames = true;
  MeasureNumbers measureNumbers = MeasureNumbers::ofSystems;

  /// Of the lyrics and what is sung in their place, from a quarter to four.
  double lyricScale = 1;

  /// What is sung to the degrees of the major scale that has the key's
  /// signature, its do first (so la is where minor begins), each altered by -2
  /// to 2 semitones. Then every voice has a line of them under the lyrics.
  /// Empty for none.
  std::vector<std::string> solfege;

  /// What to draw in place of the text of a note's lyric, by its index there;
  /// nothing for what is written. The score stays as it is.
  std::function<std::optional<std::string>(NoteId note, int lyric,
                                           std::string_view text)>
      lyricText;

  /// How wide `text` is in the font the host draws `style` with, its em `size`
  /// staff spaces. Without one the width is estimated.
  std::function<double(std::string_view text, TextStyle style, double size)>
      measureText;
};

/// A glyph of the music font, its origin at (x, y). At `scale` 1 the font's em
/// is 4 staff spaces.
struct GlyphItem {
  char32_t code;
  double x, y;
  double scale;
  NoteId note;  // The note it belongs to, or kNoNote; so in every item.
};

struct LineItem {
  double x1, y1, x2, y2;
  double width;
  double dash;  // The length of a dash and of a gap. 0 for a solid line.
  NoteId note;
};

/// A beam: a parallelogram with upright ends. The line given is its middle.
struct BeamItem {
  double x1, y1, x2, y2;
  double height;
  NoteId note;
};

/// A slur or tie: a Bezier curve, thickest in the middle.
struct CurveItem {
  double x1, y1, x2, y2, x3, y3, x4, y4;
  double endWidth, middleWidth;
  NoteId note;
};

struct TextItem {
  std::string text;
  double x, y;   // The left end of the baseline.
  double width;  // As measured.
  double size;   // Of the font's em.
  TextStyle style;
  NoteId note;
  int lyric = -1;  // Which of the note's lyrics it is.
};

/// One staff of a system.
struct StaffBox {
  int part;
  int staff;  // From 1.
  double y;   // Of the top line, or where a staff of five would have it.
  double height;
};

/// Where a time in a measure is, in whole notes from its start: where the heads
/// of the notes then begin.
struct Moment {
  double at;
  double x;
};

struct MeasureBox {
  int measure;
  double x, width;
  /// In order. The last is the measure's end, at its bar line.
  std::vector<Moment> moments;
};

struct ItemCounts {
  size_t glyphs = 0, lines = 0, beams = 0, curves = 0, texts = 0, notes = 0;
};

struct PageBox {
  double y;  // Of its top. All are as high as the page asked for.
  int system;  // The first on it.
};

struct SystemBox {
  double x, y, width, height;  // From the top line to the bottom one.
  double top, bottom;          // With all that stands around the staves.
  std::vector<StaffBox> staves;
  std::vector<MeasureBox> measures;
  /// How many items come before the system's own, which go on to where the
  /// next system's begin. Before the first system's is the title.
  ItemCounts before;
};

/// The clef and key that hold on a staff of an endless system, from where they
/// are written until the next: for a view to show at its edge when those are out
/// of sight. Tablatures and percussion have none.
struct HeldSigns {
  int staff;        // Into SystemBox::staves.
  double from, to;  // Where they, or the one that changes, are written.
  double width;
  size_t glyphs;  // Where its own begin in Layout::heldGlyphs.
};

/// Where a note's head, or a rest, is.
struct NoteBox {
  NoteId note;
  int system;
  double x, y, width, height;
};

/// A time in a score as laid out.
struct Place {
  int system = -1;  // -1 when there is no such measure.
  double x = 0;
};

/// A time in a score as written, without repeats: whole notes from the start
/// of a measure.
struct ScoreTime {
  int measure = -1;  // -1 when nothing is laid out.
  double at = 0;
};

/// A score laid out: what to draw, and where things are.
struct Layout {
  double width = 0;
  double height = 0;
  std::vector<GlyphItem> glyphs;
  std::vector<LineItem> lines;
  std::vector<BeamItem> beams;
  std::vector<CurveItem> curves;
  std::vector<TextItem> texts;
  std::vector<SystemBox> systems;
  std::vector<NoteBox> notes;
  std::vector<PageBox> pages;
  std::vector<HeldSigns> held;  // By staff, from left to right.
  /// Their x is from the edge.
  std::vector<GlyphItem> heldGlyphs;

  /// The note at a point, or the nearest within `reach`.
  NoteId noteAt(double x, double y, double reach = 1) const;

  /// Where a time is, for a cursor. Between two moments it is on the way from
  /// one to the other.
  Place placeOf(int measure, double at) const;

  /// The time at a point, in the system nearest to it.
  ScoreTime timeAt(double x, double y) const;
};

/// Throws std::length_error for more staves times measures (a million) than any
/// score has.
Layout layOut(const Score& score, const LayoutOptions& options = {});

}  // namespace ismel
