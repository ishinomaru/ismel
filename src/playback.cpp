#include "ismel/playback.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <set>
#include <string_view>
#include <tuple>

#include "flow_words.h"
#include "marks.h"
#include "score_impl.h"

namespace ismel {

namespace {

using pugi::xml_node;
using Impl = Score::Impl;

bool isSpace(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

std::optional<double> numberIn(std::string_view s) {
  while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
  while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
  const auto v = parseDecimal(s);
  return v ? std::optional(v->toDouble()) : std::nullopt;
}

/// The first number in a text such as "ca. 120-132".
std::optional<double> numberWithin(std::string_view s) {
  const auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
  while (!s.empty() && !isDigit(s.front())) s.remove_prefix(1);
  size_t end = 0;
  bool hasPoint = false;
  for (; end < s.size() && (isDigit(s[end]) || (s[end] == '.' && !hasPoint));
       ++end) {
    hasPoint = hasPoint || s[end] == '.';
  }
  return numberIn(s.substr(0, end));
}

bool holds(const std::string& s, const char* part) {
  return s.find(part) != std::string::npos;
}

unsigned articulationOf(std::string_view name) {
  static const std::map<std::string_view, unsigned> kAll = {
      {"accent", Playback::accent},
      {"strong-accent", Playback::strongAccent},
      {"soft-accent", Playback::softAccent},
      {"staccato", Playback::staccato},
      {"staccatissimo", Playback::staccatissimo},
      {"spiccato", Playback::spiccato},
      {"tenuto", Playback::tenuto},
      {"detached-legato", Playback::detachedLegato},
      {"fermata", Playback::fermata},
      {"breath-mark", Playback::breath},
      {"caesura", Playback::caesura},
  };
  const auto found = kAll.find(name);
  return found == kAll.end() ? 0 : found->second;
}

/// What counts at the end of a tone, on whichever of its tied notes it is.
constexpr unsigned kHolds =
    Playback::fermata | Playback::breath | Playback::caesura;

class Reader {
 public:
  explicit Reader(const Impl& s) : s_(s) {}

  Playback read() {
    readInstruments();
    readNotes();
    return readFlow();
  }

  Playback readFlow() {
    // Those at notes are read before those in directions.
    const bool hasBoth = !out_.dynamics.empty();
    readOthers();
    if (hasBoth) {
      std::stable_sort(out_.dynamics.begin(), out_.dynamics.end(),
                       [](const auto& a, const auto& b) {
                         return std::tie(a.part, a.measure, a.at) <
                                std::tie(b.part, b.measure, b.at);
                       });
    }
    out_.order = playingOrder(out_.flow);
    return std::move(out_);
  }

 private:
  using Place = std::pair<size_t, Rational>;  // A measure and a time in it.
  using Tempos = std::map<Place, double>;
  using OpenWedges = std::map<LineKey, size_t>;

  // ---- Instruments ----------------------------------------------------------

  void readInstruments() {
    out_.instruments.resize(s_.parts.size());
    isOneDrum_.assign(s_.parts.size(), 0);
    std::map<std::string, size_t> byId;
    for (size_t p = 0; p < s_.parts.size(); ++p) byId[s_.parts[p].id] = p;
    const auto list = s_.document.document_element().child("part-list");
    for (const auto part : list.children("score-part")) {
      const auto found = byId.find(part.attribute("id").value());
      if (found == byId.end()) continue;
      auto& i = out_.instruments[found->second];
      const auto kit = part.children("score-instrument");
      isOneDrum_[found->second] = std::distance(kit.begin(), kit.end()) < 2;
      std::optional<int> bank;
      for (const auto m : part.children("midi-instrument")) {
        const auto program = intOf(m.child("midi-program"));
        if (program && !i.program) i.program = std::clamp(*program - 1, 0, 127);
        if (!bank) bank = intOf(m.child("midi-bank"));
        const auto volume = numberIn(m.child("volume").text().as_string());
        if (volume && !i.volume) i.volume = std::clamp(*volume / 100, 0.0, 1.0);
        const auto drum = intOf(m.child("midi-unpitched"));
        if (drum && *drum > 0) {
          drums_[{found->second, m.attribute("id").value()}] =
              std::min(*drum - 1, 127);
        }
      }
      i.bank = std::clamp(bank.value_or(1) - 1, 0, 16383);
    }
    for (size_t p = 0; p < s_.parts.size(); ++p) {
      out_.instruments[p].percussion = s_.parts[p].percussion;
    }
  }

  int drumOf(const Note& n, xml_node e) const {
    const auto found =
        drums_.find({static_cast<size_t>(n.part),
                     e.child("instrument").attribute("id").value()});
    if (found != drums_.end()) return found->second;
    // Of a part with only one it need not be said.
    const auto own = drums_.lower_bound({static_cast<size_t>(n.part), ""});
    if (isOneDrum_[static_cast<size_t>(n.part)] && !e.child("instrument") &&
        own != drums_.end() &&
        own->first.first == static_cast<size_t>(n.part) &&
        (std::next(own) == drums_.end() ||
         std::next(own)->first.first != own->first.first)) {
      return own->second;
    }
    // By where it stands: kick, snare, tom or cymbal.
    const auto& at = n.pitch ? n.pitch : n.displayPitch;
    const int key = at ? at->midi() : 0;
    return key < 52 ? 35 : key < 62 ? 38 : key < 70 ? 45 : 42;
  }

  // ---- Notes ----------------------------------------------------------------

  void readNotes() {
    toneOf_.assign(s_.notes.size(), -1);
    slideOf_.assign(s_.notes.size(), -1);
    muted_.assign(s_.notes.size(), 0);
    out_.firstVerse.resize(s_.parts.size());
    std::vector<MarkPair> tremolos;
    for (size_t p = 0; p < s_.parts.size(); ++p) {
      for (const MarkPair& pair : pairsOf(s_, static_cast<int>(p))) {
        const std::string_view name = pair.start.name();
        if (name == "slide" || name == "glissando") readSlide(pair);
        if (name == "tremolo" && pair.from != pair.to) tremolos.push_back(pair);
      }
    }
    for (const MarkPair& t : tremolos) {
      for (const NoteId side : {t.from, t.to}) {
        halves_[s_.chordOf(side)[0]] = strokesOf(t);
      }
    }
    const int count = static_cast<int>(s_.notes.size());
    holds_.assign(s_.notes.size(), 0);
    for (NoteId i = 0; i < count;) {
      const auto chord = s_.chordOf(i);
      i = chord.back() + 1;
      if (std::none_of(chord.begin(), chord.end(),
                       [&](NoteId id) { return goesOn(s_.notes[id]); })) {
        continue;
      }
      unsigned holds = 0;
      for (const NoteId id : chord) {
        for (const auto m : marksOf(s_.elements[id])) {
          holds |= articulationOf(m.name()) & kHolds;
        }
      }
      for (const NoteId id : chord) holds_[id] = holds;
    }
    for (NoteId i = 0; i < count;) {
      const auto chord = s_.chordOf(i);
      readChord(chord);
      i = chord.back() + 1;
    }
    closeGraces();
    for (const auto& [place, arpeggio] : arpeggios_) {
      if (!arpeggio.notes.empty()) out_.arpeggios.push_back(arpeggio);
    }
    for (const MarkPair& t : tremolos) {
      Playback::Alternation a{tonesOf(s_.chordOf(t.from)),
                              tonesOf(s_.chordOf(t.to))};
      if (!a.first.empty() || !a.second.empty()) {
        out_.alternations.push_back(std::move(a));
      }
    }
  }

  void readSlide(const MarkPair& p) {
    const xml_node e = p.start;
    if (std::strcmp(e.attribute("gliss-play").value(), "0") == 0) {
      muted_[p.from] = 1;
      return;
    }
    const auto& to = s_.notes[p.to].soundingKey;
    if (!to || !s_.notes[p.from].soundingKey) return;
    Playback::Slide slide;
    slide.from = p.from;
    slide.toKey = *to;
    slide.glissando = std::strcmp(e.name(), "glissando") == 0;
    slide.style = e.attribute("gliss-style").value();
    slide.easeIn = e.attribute("gliss-ease-in").as_int();
    slide.easeOut = e.attribute("gliss-ease-out").as_int();
    slideOf_[p.from] = static_cast<int>(out_.slides.size());
    out_.slides.push_back(std::move(slide));
  }

  std::vector<int> tonesOf(const std::vector<NoteId>& chord) const {
    std::vector<int> out;
    for (const NoteId n : chord) {
      if (toneOf_[n] >= 0) out.push_back(toneOf_[n]);
    }
    return out;
  }

  static Rational lengthOf(const Note& n) {
    return n.isGrace ? n.notatedLength.value_or(Rational(0)) : n.duration;
  }

  /// Sounds as part of the note it is tied from. A tie into a second ending
  /// starts a new one.
  bool goesOn(const Note& n) const {
    return n.tiedFrom != kNoNote && s_.notes[n.tiedFrom].tiedTo == n.id;
  }

  /// A tremolo between two notes is written with a ratio, too.
  bool isInTuplet(NoteId id, bool isHalf) const {
    const auto tm = s_.elements[id].child("time-modification");
    return tm && !(isHalf && tupletRatio(tm) == Rational(1, 2));
  }

  void readChord(const std::vector<NoteId>& chord) {
    const Note& first = s_.notes[chord[0]];
    unsigned articulations = 0;
    int strokes = 0;
    int roll = 0;  // 1 up, -1 down.
    std::set<std::string> loudness;  // Written to each note, but one.
    for (const NoteId id : chord) {
      for (const auto m : marksOf(s_.elements[id])) {
        const std::string_view name = m.name();
        articulations |= articulationOf(name);
        if (name == "dynamics") {
          std::string signs;
          for (const auto d : m.children()) {
            signs += std::string(d.name()) + trimmedText(d) + ' ';
          }
          if (!loudness.insert(std::move(signs)).second) continue;
          readDynamics({first.part, static_cast<size_t>(first.measure),
                        first.onset, m},
                       first.staff, m, {});
        } else if (name == "tremolo") {
          const std::string_view type = typeOf(m);
          // One that starts between two notes and is not finished is alone.
          if (type.empty() || type == "single" || type == "start") {
            strokes = std::clamp(intOf(m).value_or(3), 0, 8);
          }
        } else if (name == "arpeggiate") {
          const std::string_view way = m.attribute("direction").value();
          roll = way == "down" ? -1 : 1;
        }
      }
    }
    const auto half = halves_.find(chord[0]);
    const bool isHalf = half != halves_.end();
    if (isHalf) strokes = half->second;

    for (const NoteId id : chord) {
      const Note& n = s_.notes[id];
      const xml_node e = s_.elements[id];
      const auto dynamics = numberIn(e.attribute("dynamics").value());
      if (n.isRest || n.isCue || muted_[id] || goesOn(n) ||
          (dynamics && *dynamics == 0)) {
        continue;
      }
      Playback::Tone t;
      t.note = id;
      if (out_.instruments[n.part].percussion) {
        t.key = drumOf(n, e);
      } else if (n.soundingKey) {
        t.key = *n.soundingKey;
      } else {
        continue;
      }
      t.length = t.tied = lengthOf(n);
      t.articulations = articulations;
      int slide = slideOf_[id];
      for (NoteId next = n.tiedTo; next != kNoNote;
           next = s_.notes[next].tiedTo) {
        if (slideOf_[next] >= 0) slide = slideOf_[next];
        t.tied += s_.notes[next].duration;
        t.articulations |= holds_[next];
      }
      t.tuplet = isInTuplet(id, isHalf);
      if (!n.isGrace) {
        t.slide = slide;
        if (strokes) t.stroke = strokeOf(n, e, strokes, isHalf);
      }
      toneOf_[id] = static_cast<int>(out_.tones.size());
      out_.tones.push_back(std::move(t));
    }
    const auto tones = tonesOf(chord);
    if (roll && !first.isGrace) {
      auto& a =
          arpeggios_[{first.part, first.measure, first.onset, first.staff}];
      a.down = roll < 0;
      a.notes.insert(a.notes.end(), tones.begin(), tones.end());
    }
    if (!first.isGrace) readLyrics(chord, tones);
    gatherGraces(first, tones);
  }

  /// Each stroke halves the written value, its own flags counted: one on a
  /// quarter or longer makes eighths, one on an eighth sixteenths. A dot adds
  /// strokes and does not slow them. In a tuplet they are as short as it is.
  static Rational strokeOf(const Note& n, xml_node e, int strokes, bool half) {
    const auto type = noteValueIndex(trimmedText(e.child("type")));
    const Rational quarter(1, 4), by(1, std::int64_t{1} << strokes);
    if (!type) {
      return (n.duration.isZero() ? quarter : std::min(n.duration, quarter)) *
             by;
    }
    const Rational value = noteValues()[*type].length;
    Rational written = dotted(value, std::min(countFrom(e.child("dot")), 8));
    if (half) written = written * Rational(1, 2);
    const Rational stroke = std::min(value, quarter) * by;
    if (n.duration.isZero()) return stroke;
    return stroke * n.duration *
           Rational(written.denominator(), written.numerator());
  }

  void readLyrics(const std::vector<NoteId>& chord,
                  const std::vector<int>& tones) {
    if (tones.empty()) return;
    std::map<std::string_view, size_t> byVerse;  // Into the syllables.
    for (const NoteId id : chord) {
      const Note& n = s_.notes[id];
      for (const Lyric& l : n.lyrics) {
        const std::string text = sungText(l.text);
        if (text.empty()) continue;
        auto& verse = out_.firstVerse[n.part];
        if (verse.empty() || verseBefore(l.number, verse)) verse = l.number;
        Playback::Syllable syllable;
        syllable.notes = tones;
        syllable.verse = l.number;
        syllable.text = text;
        syllable.place = l.syllabic == "begin"    ? Playback::Syllable::begin
                         : l.syllabic == "middle" ? Playback::Syllable::middle
                         : l.syllabic == "end"    ? Playback::Syllable::end
                                                  : Playback::Syllable::single;
        // A verse has one syllable here; some files write it several times.
        const auto [same, isNew] =
            byVerse.emplace(l.number, out_.syllables.size());
        if (isNew) {
          out_.syllables.push_back(std::move(syllable));
        } else {
          out_.syllables[same->second] = std::move(syllable);
        }
      }
    }
  }

  /// Without spaces around it, wide and unbreakable ones among them, and with
  /// plain ones in it.
  static std::string sungText(const std::string& text) {
    std::string out;
    std::string spaces;
    for (size_t i = 0; i < text.size();) {
      const std::string_view rest = std::string_view(text).substr(i);
      if (rest.substr(0, 3) == "\xE3\x80\x80") {
        spaces += rest.substr(0, 3);
        i += 3;
      } else if (rest.substr(0, 2) == "\xC2\xA0") {
        spaces += ' ';
        i += 2;
      } else if (rest[0] == ' ') {
        spaces += ' ';
        ++i;
      } else {
        if (!out.empty()) out += spaces;
        spaces.clear();
        out += rest[0];
        ++i;
      }
    }
    return out;
  }

  // ---- Graces ---------------------------------------------------------------

  /// A line of music in the measure being read.
  struct Line {
    std::optional<Playback::Graces> graces;  // Not at their principal yet.
    std::vector<int> principal;
    std::optional<Rational> length;
    bool tuplet = false;
  };

  void gatherGraces(const Note& first, const std::vector<int>& tones) {
    const std::pair<int, int> measure{first.part, first.measure};
    if (measure != measure_) {
      closeGraces();
      measure_ = measure;
    }
    const xml_node e = s_.elements[first.id];
    Line& line = lines_[first.layer];
    if (first.isGrace) {
      if (!line.graces) {
        line.graces.emplace();
        line.graces->after = first.isAfterGrace;
        line.graces->slash =
            std::strcmp(e.child("grace").attribute("slash").value(), "yes") ==
            0;
        line.graces->written = lengthOf(first);
      }
      line.graces->chords.push_back(tones);
      return;
    }
    line.principal = tones;
    line.length = first.duration;
    line.tuplet = isInTuplet(first.id, halves_.count(first.id) > 0);
    settle(line);
  }

  void closeGraces() {
    for (auto& [layer, line] : lines_) settle(line);
    lines_.clear();
  }

  void settle(Line& line) {
    if (!line.graces) return;
    Playback::Graces g = std::move(*line.graces);
    line.graces.reset();
    // One that is silent keeps its place among the others.
    if (std::all_of(g.chords.begin(), g.chords.end(),
                    [](const auto& c) { return c.empty(); })) {
      return;
    }
    g.principal = line.principal;
    g.principalLength = line.length;
    g.principalTuplet = line.tuplet;
    out_.graces.push_back(std::move(g));
  }

  // ---- What stands around the notes -----------------------------------------
  // The signs for the whole score are often written in one part only, and that
  // not always the first.

  void readOthers() {
    out_.flow.resize(s_.measureLengths.size());
    OpenWedges wedges;
    Tempos tempos;
    std::set<Place> named;
    for (const auto& o : s_.others) {
      const std::string_view name = o.element.name();
      if (name == "barline") {
        readBarline(o, out_.flow[o.measure]);
      } else if (name == "sound") {
        readSound(o, o.element, tempos);
        readJump(o.element, out_.flow[o.measure]);
      } else if (name == "direction") {
        readDirection(o, wedges, tempos);
      } else if (name == "harmony") {
        readHarmony(o, named);
      }
    }
    dropWordsOfWedges();
    for (const auto& [at, bpm] : tempos) {
      out_.tempos.push_back({at.first, at.second, bpm});
    }
    std::stable_sort(out_.chords.begin(), out_.chords.end(),
                     [](const auto& a, const auto& b) {
                       return Place{a.measure, a.at} < Place{b.measure, b.at};
                     });
    for (auto& [at, label] : sections_) {
      out_.sections.push_back({at.first, at.second, std::move(label)});
    }
  }

  /// Whether `part` is the first with something, which `first` holds.
  static bool isFirst(std::optional<int>& first, int part) {
    if (!first) first = part;
    return *first == part;
  }

  void readBarline(const Impl::Other& o, Playback::Flow& f) {
    const xml_node e = o.element;
    // A sign at the end of a measure is for the next.
    const bool atStart = attributeOf(e, "location") == "left";
    if (const size_t m = o.measure + (atStart ? 0 : 1); m < out_.flow.size()) {
      if (e.child("segno")) out_.flow[m].segno = true;
      if (e.child("coda")) out_.flow[m].coda = true;
    }
    if (const auto repeat = e.child("repeat")) {
      const std::string_view way = repeat.attribute("direction").value();
      if (way == "forward") f.startsRepeat = true;
      if (way == "backward") {
        f.endsRepeat =
            std::max(f.endsRepeat,
                     std::clamp(repeat.attribute("times").as_int(2), 2, 1000));
      }
    }
    const auto ending = e.child("ending");
    if (!ending || !isFirst(endingPart_, o.part)) return;
    const std::string_view type = typeOf(ending);
    if (type == "start") {
      f.startsEnding = true;
      f.endings.clear();
      const char* c = ending.attribute("number").value();
      while (*c) {
        char* end = nullptr;
        const long n = std::strtol(c, &end, 10);
        if (end == c) {
          ++c;
          continue;
        }
        if (n > 0 && n <= 1000) f.endings.push_back(static_cast<int>(n));
        c = end;
      }
    } else if (type == "stop" || type == "discontinue") {
      f.stopsEnding = true;
    }
  }

  static void readJump(xml_node sound, Playback::Flow& f) {
    const auto says = [&](const char* name) {
      const auto value = attributeOf(sound, name);
      return !value.empty() && value != "no";
    };
    if (says("segno")) f.segno = true;
    if (says("coda")) f.coda = true;
    if (says("fine")) f.fine = true;
    if (says("tocoda")) f.toCoda = true;
    if (f.jump != Playback::Flow::none) return;
    if (says("dacapo")) {
      f.jump = Playback::Flow::daCapo;
    } else if (says("dalsegno")) {
      f.jump = Playback::Flow::dalSegno;
    }
  }

  /// "D.C. al Fine" and such, which say more than <sound> can.
  static void readJumpWords(const FlowSign& sign, Playback::Flow& f) {
    const auto words = sign.kind;
    if (words == FlowWords::fine) {
      f.fine = true;
      return;
    }
    if (words == FlowWords::toCoda) {
      f.toCoda = true;
      return;
    }
    const std::string t = lower(sign.text);
    const auto until = holds(t, "fine")   ? Playback::Flow::theFine
                       : holds(t, "coda") ? Playback::Flow::theCoda
                                          : Playback::Flow::theEnd;
    if (until == Playback::Flow::theEnd && f.jump != Playback::Flow::none) {
      return;
    }
    f.jump = words == FlowWords::daCapo ? Playback::Flow::daCapo
                                        : Playback::Flow::dalSegno;
    f.until = until;
  }

  void readSound(const Impl::Other& o, xml_node sound, Tempos& tempos) {
    const auto bpm = numberIn(sound.attribute("tempo").value());
    if (bpm && *bpm > 0) tempos[{o.measure, o.at}] = *bpm;
    const auto swing = sound.child("swing");
    if (!swing || !isFirst(swingPart_, o.part)) return;
    Playback::Swing s;
    s.measure = o.measure;
    s.at = o.at;
    if (trimmedText(swing.child("swing-type")) == "16th") s.unit = "16th";
    if (!swing.child("straight")) {
      s.first = numberIn(swing.child("first").text().as_string()).value_or(1);
      s.second = numberIn(swing.child("second").text().as_string()).value_or(1);
      if (s.first <= 0 || s.second <= 0) s.first = s.second = 1;
    }
    out_.swings.push_back(std::move(s));
  }

  static std::optional<double> bpmOf(xml_node metronome) {
    const auto perMinute =
        numberWithin(metronome.child("per-minute").text().as_string());
    if (!perMinute || *perMinute <= 0) return std::nullopt;
    const auto unit = lower(trimmedText(metronome.child("beat-unit")));
    const auto type = noteValueIndex(unit);
    const Rational beat = type ? noteValues()[*type].length : Rational(1, 4);
    const double bpm =
        *perMinute * 4 *
        dotted(beat, countFrom(metronome.child("beat-unit-dot"))).toDouble();
    return std::isfinite(bpm) ? std::optional(bpm) : std::nullopt;
  }

  void readDirection(const Impl::Other& o, OpenWedges& wedges, Tempos& tempos) {
    Playback::Flow& flow = out_.flow[o.measure];
    const int staff = staffOf(o.element);
    const auto sound = o.element.child("sound");
    readSound(o, sound, tempos);
    readJump(sound, flow);
    const auto given = numberIn(sound.attribute("tempo").value());
    bool timed = given && *given > 0;
    bool isToCoda = !attributeOf(sound, "tocoda").empty();
    for (const FlowSign& sign : flowSignsOf(o.element)) {
      readJumpWords(sign, flow);
      if (std::strcmp(sign.pieces.back().name(), "coda") == 0) isToCoda = true;
    }
    bool hasDynamics = false;
    for (const auto t : o.element.children("direction-type")) {
      for (const auto e : t.children()) {
        const std::string_view name = e.name();
        if (name == "metronome" && !timed) {
          if (const auto bpm = bpmOf(e)) {
            tempos[{o.measure, o.at}] = *bpm;
            timed = true;
          }
        } else if (name == "dynamics") {
          readDynamics(o, staff, e, sound);
          hasDynamics = true;
        } else if (name == "words") {
          readWedgeWords(o, staff, trimmedText(e));
        } else if (name == "wedge") {
          readWedge(o, staff, e, wedges);
        } else if (name == "segno") {
          flow.segno = true;
        } else if (name == "coda") {
          (isToCoda ? flow.toCoda : flow.coda) = true;
        } else if (name == "rehearsal") {
          auto label = trimmedText(e);
          if (!label.empty()) {
            sections_.emplace(Place{o.measure, o.at}, std::move(label));
          }
        }
      }
    }
    if (hasDynamics) return;
    const auto percent = numberIn(sound.attribute("dynamics").value());
    if (!percent || *percent < 0) return;
    Playback::Dynamic only;
    only.part = o.part;
    only.staff = staff;
    only.measure = o.measure;
    only.at = o.at;
    only.sound = percent;
    out_.dynamics.push_back(std::move(only));
  }

  void readDynamics(const Impl::Other& o, int staff, xml_node e,
                    xml_node sound) {
    Playback::Dynamic out;
    for (const auto d : e.children()) {
      if (d.type() != pugi::node_element) continue;
      out.text += std::strcmp(d.name(), "other-dynamics") == 0 ? trimmedText(d)
                                                               : d.name();
    }
    const auto percent = numberIn(sound.attribute("dynamics").value());
    if (percent && *percent >= 0) out.sound = percent;
    if (out.text.empty() && !out.sound) return;
    out.part = o.part;
    out.staff = staff;
    out.measure = o.measure;
    out.at = o.at;
    out_.dynamics.push_back(std::move(out));
  }

  /// A "cresc." where a wedge of its kind begins says the same.
  void dropWordsOfWedges() {
    const auto start = [](const Playback::Wedge& w) {
      return std::tuple(w.part, w.staff, w.measure, w.at, w.louder);
    };
    std::set<std::tuple<int, int, size_t, Rational, bool>> drawn;
    for (const auto& w : out_.wedges) {
      if (!w.words) drawn.insert(start(w));
    }
    auto& all = out_.wedges;
    all.erase(std::remove_if(all.begin(), all.end(),
                             [&](const auto& w) {
                               return w.words && drawn.count(start(w)) > 0;
                             }),
              all.end());
  }

  void readWedgeWords(const Impl::Other& o, int staff, std::string words) {
    static const std::set<std::string> kLouder = {"crescendo", "cresc",
                                                  "cresc.", "cres."};
    static const std::set<std::string> kSofter = {
        "decrescendo", "decresc", "decresc.", "decr.",
        "diminuendo",  "dim",     "dim."};
    for (char& c : words) {
      if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    }
    const bool louder = kLouder.count(words) > 0;
    if (!louder && !kSofter.count(words)) return;
    Playback::Wedge w;
    w.part = o.part;
    w.staff = staff;
    w.measure = w.toMeasure = o.measure;
    w.at = w.to = o.at;
    w.louder = louder;
    w.words = true;
    out_.wedges.push_back(w);
  }

  void readWedge(const Impl::Other& o, int staff, xml_node e,
                 OpenWedges& wedges) {
    const std::string_view type = typeOf(e);
    const LineKey key{o.part, staff, numberOf(e)};
    if (type == "crescendo" || type == "diminuendo") {
      if (const auto open = wedges.find(key); open != wedges.end()) {
        // Written twice.
        const Playback::Wedge& w = out_.wedges[open->second];
        if (w.measure == o.measure && w.at == o.at &&
            w.louder == (type == "crescendo")) {
          return;
        }
      }
      Playback::Wedge w;
      w.part = o.part;
      w.staff = staff;
      w.measure = w.toMeasure = o.measure;
      w.at = w.to = o.at;
      w.louder = type == "crescendo";
      wedges[key] = out_.wedges.size();
      out_.wedges.push_back(w);
      return;
    }
    if (type != "stop") return;
    const auto open = lineEndedAt(wedges, key);
    if (open == wedges.end()) return;
    Playback::Wedge& w = out_.wedges[open->second];
    w.toMeasure = o.measure;
    w.to = o.at;
    w.closed = true;
    wedges.erase(open);
  }

  static int pitchClassOf(xml_node e, const char* name, int transpose) {
    const auto pitch = namedPitch(e.child(name), name);
    return pitch ? floorMod(pitch->midi() + transpose, 12) : -1;
  }

  void readHarmony(const Impl::Other& o, std::set<Place>& named) {
    Playback::ChordSymbol c;
    c.part = o.part;
    c.measure = o.measure;
    c.at = o.at;
    c.kind = trimmedText(o.element.child("kind"));
    c.root = pitchClassOf(o.element, "root", o.transpose);
    c.bass = pitchClassOf(o.element, "bass", o.transpose);
    if (c.root < 0 && c.kind != "none") return;
    for (const auto d : o.element.children("degree")) {
      const auto value = intOf(d.child("degree-value"));
      if (!value) continue;
      const auto type = trimmedText(d.child("degree-type"));
      c.degrees.push_back({*value, intOf(d.child("degree-alter")).value_or(0),
                           type.empty() ? "add" : type});
    }
    if (named.insert({o.measure, o.at}).second) {
      out_.chords.push_back(std::move(c));
    }
  }

  const Impl& s_;
  Playback out_;
  std::map<std::pair<size_t, std::string>, int> drums_;  // By part and id.
  std::vector<int> toneOf_, slideOf_;                    // By note.
  std::vector<char> muted_;
  /// Of the chord of each note that goes on: what of kHolds is written to it.
  std::vector<unsigned> holds_;
  std::vector<char> isOneDrum_;  // By part.
  std::map<NoteId, int> halves_;  // The strokes, by a chord's first note.
  /// By part, measure, time and staff.
  std::map<std::tuple<int, int, Rational, int>, Playback::Arpeggio> arpeggios_;
  std::optional<int> endingPart_, swingPart_;
  std::map<Place, std::string> sections_;
  std::pair<int, int> measure_{-1, -1};
  std::map<int, Line> lines_;  // By layer.
};

// ---- JSON -------------------------------------------------------------------

class Json {
 public:
  Json& key(const char* name) {
    comma();
    text(name);
    out_ += ':';
    fresh_ = true;
    return *this;
  }
  void open(char c) {
    comma();
    out_ += c;
    fresh_ = true;
  }
  void close(char c) {
    out_ += c;
    fresh_ = false;
  }
  void value(int v) { raw(std::to_string(v)); }
  void value(unsigned v) { raw(std::to_string(v)); }
  // `size_t` is one of these three, and not the same one everywhere.
  void value(unsigned long v) { raw(std::to_string(v)); }
  void value(unsigned long long v) { raw(std::to_string(v)); }
  void value(bool v) { raw(v ? "true" : "false"); }
  void value(const Rational& v) { value(v.toDouble()); }
  void value(double v) {
    // As most are: the same digits, in a fraction of the time.
    if (std::abs(v) < 1e6 && v == std::trunc(v)) {
      return value(static_cast<int>(v));
    }
    // So are those of few digits, as most other lengths are.
    constexpr std::int64_t kOne = 1'000'000'000;
    const double scaled = std::round(v * kOne);
    if (std::abs(v) < 1e6 && scaled / kOne == v) {
      const auto digits = std::to_string(
          kOne + std::abs(static_cast<std::int64_t>(scaled)) % kOne);
      return raw((v < 0 ? "-" : "") +
                 std::to_string(static_cast<int>(std::abs(v))) + '.' +
                 digits.substr(1, digits.find_last_not_of('0')));
    }
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.17g", v);
    // Whatever the locale.
    for (char& c : buffer) {
      if (c == ',') c = '.';
    }
    raw(std::isfinite(v) ? buffer : "null");
  }
  void value(const std::string& s) {
    comma();
    text(s);
  }
  template <typename T>
  void value(const std::optional<T>& v) {
    if (v) {
      value(*v);
    } else {
      raw("null");
    }
  }
  template <typename T>
  void value(const std::vector<T>& all) {
    open('[');
    for (const auto& v : all) value(v);
    close(']');
  }
  template <typename T>
  Json& field(const char* name, const T& v) {
    key(name).value(v);
    return *this;
  }
  std::string take() { return std::move(out_); }

 private:
  void comma() {
    if (!fresh_) out_ += ',';
    fresh_ = false;
  }
  void raw(const std::string& s) {
    comma();
    out_ += s;
  }
  void text(const std::string& s) {
    out_ += '"';
    for (const char c : s) {
      if (c == '"' || c == '\\') {
        out_ += '\\';
        out_ += c;
      } else if (static_cast<unsigned char>(c) < 0x20) {
        char buffer[8];
        std::snprintf(buffer, sizeof buffer, "\\u%04x",
                      static_cast<unsigned>(static_cast<unsigned char>(c)));
        out_ += buffer;
      } else {
        out_ += c;
      }
    }
    out_ += '"';
  }

  std::string out_;
  bool fresh_ = true;  // Nothing before the next value.
};

}  // namespace

std::string lower(std::string s) {
  for (char& c : s) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return s;
}

bool verseBefore(const std::string& a, const std::string& b) {
  const auto isDigit = [](char c) { return c >= '0' && c <= '9'; };
  size_t i = 0, j = 0;
  while (i < a.size() && j < b.size()) {
    if (isDigit(a[i]) && isDigit(b[j])) {
      const auto number = [&](const std::string& s, size_t& k) {
        const size_t from = std::min(s.find_first_not_of('0', k), s.size());
        for (k = from; k < s.size() && isDigit(s[k]);) ++k;
        return std::string_view(s).substr(from, k - from);
      };
      const auto x = number(a, i), y = number(b, j);
      if (x.size() != y.size()) return x.size() < y.size();
      if (x != y) return x < y;
    } else if (a[i] != b[j]) {
      return static_cast<unsigned char>(a[i]) < static_cast<unsigned char>(b[j]);
    } else {
      ++i;
      ++j;
    }
  }
  return a.size() - i < b.size() - j;
}

FlowWords flowWordsOf(const std::string& text) {
  std::string t = lower(text);
  std::replace(t.begin(), t.end(), '\n', ' ');
  // "D.C.", "D. C.", "DC" or in full.
  const auto isJump = [&](const char* full, char initial) {
    if (t.rfind(full, 0) == 0) return true;
    if (t.empty() || t[0] != 'd') return false;
    size_t at = 1;
    if (at < t.size() && t[at] == '.') at = t.find_first_not_of(' ', at + 1);
    if (at >= t.size() || t[at] != initial) return false;
    return ++at == t.size() || t[at] < 'a' || t[at] > 'z';
  };
  if (isJump("da capo", 'c')) return FlowWords::daCapo;
  if (isJump("dal segno", 's')) return FlowWords::dalSegno;
  if (t == "fine") return FlowWords::fine;
  for (size_t to = t.find("to"); to != std::string::npos;
       to = t.find("to", to + 1)) {
    if (to > 0 && t[to - 1] >= 'a' && t[to - 1] <= 'z') continue;  // "Presto"
    // With or without a space between.
    const auto next = t.find_first_not_of(" \t\r\n", to + 2);
    if (next != std::string::npos && t.compare(next, 4, "coda") == 0) {
      return FlowWords::toCoda;
    }
  }
  return FlowWords::none;
}

/// Longer words are no sign. Reading them again for each piece would take long.
constexpr size_t kLongestSign = 200;

/// Whether a piece of a <direction> goes on with the words before it, or is
/// something of its own.
static bool goesOnWith(const std::string& before, const std::string& next,
                       bool isSign) {
  if (before.size() > kLongestSign) return false;
  const std::string a = lower(before), b = lower(next);
  const auto endsIn = [&](const std::string& word) {
    if (a.size() < word.size() ||
        a.compare(a.size() - word.size(), word.size(), word) != 0) {
      return false;
    }
    return a.size() == word.size() || a[a.size() - word.size() - 1] == ' ';
  };
  const auto startsWith = [&](const char* word) { return b.rfind(word, 0) == 0; };
  const auto kind = flowWordsOf(a);
  if (endsIn("to")) return startsWith("coda");
  if (kind == FlowWords::toCoda) return isSign;
  if (kind == FlowWords::daCapo || kind == FlowWords::dalSegno) {
    return endsIn("al") || startsWith("al ") || b == "al";
  }
  return (a == "da" && startsWith("capo")) || (a == "dal" && startsWith("segno"));
}

std::vector<FlowSign> flowSignsOf(xml_node direction) {
  std::vector<FlowSign> all;
  FlowSign whole;
  xml_node coda;  // Before any words.
  for (const auto type : direction.children("direction-type")) {
    for (const auto e : type.children()) {
      const bool isSign = std::strcmp(e.name(), "coda") == 0;
      if (!isSign && std::strcmp(e.name(), "words") != 0) continue;
      const auto text = isSign ? std::string("coda") : trimmedText(e);
      if (text.empty()) continue;
      if (!all.empty() && goesOnWith(all.back().text, text, isSign)) {
        // To the sign, and not at it.
        if (flowWordsOf(all.back().text) != FlowWords::toCoda) {
          all.back().text += ' ' + text;
        }
        all.back().pieces.push_back(e);
      } else if (isSign) {
        if (all.empty()) coda = e;
      } else {
        all.push_back({FlowWords::none, text, {e}});
      }
      if (isSign) continue;
      whole.text += (whole.text.empty() ? "" : " ") + text;
      whole.pieces.push_back(e);
    }
  }
  // Other words may stand before where a jump ends: "D.S.", "e poi", "Coda".
  const auto isJump = [](const FlowSign& s) {
    const auto kind = flowWordsOf(s.text);
    return kind == FlowWords::daCapo || kind == FlowWords::dalSegno;
  };
  for (size_t i = 0; i < all.size(); ++i) {
    if (!isJump(all[i]) || holds(lower(all[i].text), "coda")) continue;
    size_t end = i + 1, length = 0;
    bool isFound = false;
    for (; end < all.size() && length < kLongestSign && !isFound; ++end) {
      if (isJump(all[end])) break;
      length += all[end].text.size() + 1;
      isFound = holds(lower(all[end].text), "coda");
    }
    if (!isFound) continue;
    for (size_t k = i + 1; k < end; ++k) {
      all[i].text += ' ' + all[k].text;
      all[i].pieces.insert(all[i].pieces.end(), all[k].pieces.begin(),
                           all[k].pieces.end());
      all[k] = {};
    }
    i = end - 1;
  }
  std::vector<FlowSign> out;
  for (FlowSign& sign : all) {
    if (coda && lower(sign.text) == "to") sign.text += " coda";
    sign.kind = flowWordsOf(sign.text);
    if (sign.kind == FlowWords::none) continue;
    if (coda && sign.kind == FlowWords::toCoda) {
      sign.pieces.push_back(coda);
      coda = {};
    }
    out.push_back(std::move(sign));
  }
  // In pieces that tell nothing alone.
  whole.kind = flowWordsOf(whole.text);
  if (out.empty() && whole.kind != FlowWords::none) out.push_back(std::move(whole));
  return out;
}

Playback playbackOf(const Score& score) { return Reader(score.impl()).read(); }

Playback flowOf(const Score::Impl& score) { return Reader(score).readFlow(); }

std::string Playback::toJson() const {
  Json j;
  const auto list = [&](const char* name, const auto& all, const auto& write) {
    j.key(name).open('[');
    for (const auto& item : all) {
      j.open('{');
      write(item);
      j.close('}');
    }
    j.close(']');
  };
  j.open('{');
  list("instruments", instruments, [&](const Instrument& i) {
    j.field("program", i.program).field("bank", i.bank);
    j.field("volume", i.volume).field("percussion", i.percussion);
  });
  j.field("firstVerse", firstVerse);
  // By far the most, so without names: note, key, length, tied, tuplet,
  // stroke, articulations and slide of each.
  j.key("tones").open('[');
  for (const Tone& t : tones) {
    j.value(t.note);
    j.value(t.key);
    j.value(t.length);
    j.value(t.tied);
    j.value(t.tuplet ? 1 : 0);
    j.value(t.stroke);
    j.value(t.articulations);
    j.value(t.slide);
  }
  j.close(']');
  list("slides", slides, [&](const Slide& s) {
    j.field("from", s.from).field("toKey", s.toKey).field("glissando", s.glissando);
    j.field("style", s.style).field("easeIn", s.easeIn);
    j.field("easeOut", s.easeOut);
  });
  list("arpeggios", arpeggios, [&](const Arpeggio& a) {
    j.field("down", a.down).field("notes", a.notes);
  });
  list("alternations", alternations, [&](const Alternation& a) {
    j.field("first", a.first).field("second", a.second);
  });
  list("graces", graces, [&](const Graces& g) {
    j.field("after", g.after).field("slash", g.slash);
    j.field("chords", g.chords).field("written", g.written);
    j.field("principal", g.principal);
    j.field("principalLength", g.principalLength);
    j.field("principalTuplet", g.principalTuplet);
  });
  list("syllables", syllables, [&](const Syllable& s) {
    static const char* const kPlaces[] = {"single", "begin", "middle", "end"};
    j.field("notes", s.notes).field("verse", s.verse).field("text", s.text);
    j.field("place", std::string(kPlaces[s.place]));
  });
  list("dynamics", dynamics, [&](const Dynamic& d) {
    j.field("part", d.part).field("staff", d.staff);
    j.field("measure", d.measure).field("at", d.at);
    j.field("text", d.text).field("sound", d.sound);
  });
  list("wedges", wedges, [&](const Wedge& w) {
    j.field("part", w.part).field("staff", w.staff);
    j.field("measure", w.measure).field("at", w.at);
    j.field("toMeasure", w.toMeasure).field("to", w.to);
    j.field("louder", w.louder).field("closed", w.closed);
    j.field("words", w.words);
  });
  list("tempos", tempos, [&](const Tempo& t) {
    j.field("measure", t.measure).field("at", t.at).field("bpm", t.bpm);
  });
  list("swings", swings, [&](const Swing& s) {
    j.field("measure", s.measure).field("at", s.at).field("unit", s.unit);
    j.field("first", s.first).field("second", s.second);
  });
  list("chords", chords, [&](const ChordSymbol& c) {
    j.field("part", c.part).field("measure", c.measure).field("at", c.at);
    j.field("root", c.root).field("bass", c.bass).field("kind", c.kind);
    list("degrees", c.degrees, [&](const ChordSymbol::Degree& d) {
      j.field("value", d.value).field("alter", d.alter).field("type", d.type);
    });
  });
  list("sections", sections, [&](const Section& s) {
    j.field("measure", s.measure).field("at", s.at).field("label", s.label);
  });
  list("flow", flow, [&](const Flow& f) {
    static const char* const kJumps[] = {"", "daCapo", "dalSegno"};
    static const char* const kUntil[] = {"", "fine", "coda"};
    // Nothing for most.
    if (f.startsRepeat) j.field("startsRepeat", true);
    if (f.endsRepeat) j.field("endsRepeat", f.endsRepeat);
    if (f.startsEnding) j.field("endings", f.endings);
    if (f.stopsEnding) j.field("stopsEnding", true);
    if (f.segno) j.field("segno", true);
    if (f.coda) j.field("coda", true);
    if (f.fine) j.field("fine", true);
    if (f.toCoda) j.field("toCoda", true);
    if (f.jump) j.field("jump", std::string(kJumps[f.jump]));
    if (f.until) j.field("until", std::string(kUntil[f.until]));
  });
  j.field("order", order);
  j.close('}');
  return j.take();
}

}  // namespace ismel
