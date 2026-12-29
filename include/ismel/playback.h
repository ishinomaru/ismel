#pragma once

#include <optional>
#include <string>
#include <vector>

#include "ismel/score.h"

namespace ismel {

/// What a score says about how it sounds, as plain facts in the order of its
/// measures: no repeat is played out, no tempo applied, and nothing is said of
/// how short a staccato is or how loud a forte. Times are from the start of a
/// measure, and they and lengths are in whole notes.
struct Playback {
  struct Instrument {
    /// From 0, of General MIDI. Empty when the file does not say.
    std::optional<int> program;
    int bank = 0;                  // From 0.
    std::optional<double> volume;  // 0 to 1.
    bool percussion = false;
  };

  enum Articulation : unsigned {
    accent = 1 << 0,
    strongAccent = 1 << 1,
    softAccent = 1 << 2,
    staccato = 1 << 3,
    staccatissimo = 1 << 4,
    spiccato = 1 << 5,
    tenuto = 1 << 6,
    detachedLegato = 1 << 7,
    fermata = 1 << 8,
    breath = 1 << 9,
    caesura = 1 << 10,
  };

  /// A note that sounds. Rests, cues, notes marked dynamics="0" and the notes a
  /// tie leads to are not among them. What those say of the end of the tone is
  /// its own: a fermata, breath, caesura or slide. Marks on rests are nowhere.
  struct Tone {
    NoteId note = kNoNote;
    int key = 0;      // Of percussion, the General MIDI drum.
    Rational length;  // Of a grace note, as written.
    Rational tied;    // With all the notes tied to it.
    bool tuplet = false;
    Rational stroke;  // How long each stroke of its tremolo is, or 0.
    unsigned articulations = 0;
    int slide = -1;  // Into Playback::slides.
  };

  /// The way from a note to another. MusicXML has no words for how it is
  /// played: `style`, `easeIn` and `easeOut` are the attributes gliss-style,
  /// gliss-ease-in and gliss-ease-out that a converter may add, "" and 0
  /// without them. One with gliss-play="0" is not here, nor is the note it
  /// starts at.
  struct Slide {
    NoteId from = kNoNote;  // The tone's own, or one tied to it.
    int toKey = 0;
    bool glissando = false;  // Else a slide.
    std::string style;
    int easeIn = 0, easeOut = 0;
  };

  // Notes from here on are indexes into `tones`.

  struct Arpeggio {
    bool down = false;
    std::vector<int> notes;
  };

  /// A tremolo between two chords.
  struct Alternation {
    std::vector<int> first, second;
  };

  /// Grace notes together before a chord or rest, or after it.
  struct Graces {
    bool after = false;
    bool slash = false;  // The first of them.
    std::vector<std::vector<int>> chords;
    Rational written;  // The length of the first.
    std::vector<int> principal;
    std::optional<Rational> principalLength;  // Empty when there is none.
    bool principalTuplet = false;
  };

  struct Syllable {
    std::vector<int> notes;  // Of the chord it is sung on.
    std::string verse;       // The label, "1" when there is none.
    std::string text;
    enum Place { single, begin, middle, end };
    Place place = single;  // In its word.
  };

  struct Dynamic {
    int part = 0, staff = 1;
    size_t measure = 0;
    Rational at;
    /// "mf", "sfz", or what one <dynamics> has, together where it is more than
    /// one sign: "sfzp". Empty for words with a loudness.
    std::string text;
    std::optional<double> sound;  // A percentage of velocity 90, as given.
  };

  struct Wedge {
    int part = 0, staff = 1;
    size_t measure = 0, toMeasure = 0;
    Rational at, to;
    bool louder = true;
    bool closed = false;  // Whether the file says where it ends.
    /// Written as "cresc.", "dim." or the like, and never closed.
    bool words = false;
  };

  struct Tempo {
    size_t measure = 0;
    Rational at;
    double bpm = 120;  // Quarter notes in a minute.
  };

  struct Swing {
    size_t measure = 0;
    Rational at;
    std::string unit = "eighth";   // Or "16th".
    double first = 1, second = 1;  // The shares of the two; even is straight.
  };

  struct ChordSymbol {
    struct Degree {
      int value = 0, alter = 0;
      std::string type;  // "add", "alter" or "subtract".
    };
    int part = 0;
    size_t measure = 0;
    Rational at;
    /// Sounding pitch classes from C, -1 for none.
    int root = -1, bass = -1;
    std::string kind;  // As in MusicXML; "none" for no chord.
    std::vector<Degree> degrees;
  };

  struct Section {
    size_t measure = 0;
    Rational at;
    std::string label;
  };

  /// The signs in a measure that lead on to another than the next.
  struct Flow {
    enum Jump { none, daCapo, dalSegno };
    enum Until { theEnd, theFine, theCoda };
    bool startsRepeat = false;
    int endsRepeat = 0;        // How often it is played in all, or 0.
    std::vector<int> endings;  // The times an ending that starts is for.
    bool startsEnding = false;
    bool stopsEnding = false;
    bool segno = false, coda = false, fine = false, toCoda = false;
    Jump jump = none;
    Until until = theEnd;

    bool hasSigns() const {
      return startsRepeat || endsRepeat || startsEnding || stopsEnding ||
             segno || coda || fine || toCoda || jump != none;
    }
  };

  std::vector<Instrument> instruments;  // By part.
  std::vector<std::string> firstVerse;  // By part: the first label, or "".
  std::vector<Tone> tones;
  std::vector<Slide> slides;
  std::vector<Arpeggio> arpeggios;
  std::vector<Alternation> alternations;
  std::vector<Graces> graces;
  std::vector<Syllable> syllables;
  std::vector<Dynamic> dynamics;
  std::vector<Wedge> wedges;
  std::vector<Tempo> tempos;  // In order; at one time, the last written.
  std::vector<Swing> swings;
  std::vector<ChordSymbol> chords;  // In order; at one time, of the first part.
  std::vector<Section> sections;
  std::vector<Flow> flow;     // By measure.
  std::vector<size_t> order;  // The measures as they are played.

  std::string toJson() const;
};

Playback playbackOf(const Score& score);

/// The measures in the order they are played, with the repeats, endings and
/// jumps in `flow`, one for each measure.
///
/// After a D.C. or D.S. nothing is repeated, and of endings the last is played,
/// as is the custom. When the Fine or To Coda to reach is only before where the
/// jump lands, repeats are taken, as they are the one way there. The coda has
/// its own repeats.
std::vector<size_t> playingOrder(const std::vector<Playback::Flow>& flow);

}  // namespace ismel
