//   test_layout [folder of *.musicxml]
//   test_layout --write

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <iomanip>
#include <limits>
#include <set>
#include <stdexcept>

#include "glyphs.h"
#include "layout_checks.h"

using namespace ismel;

namespace {

LayoutOptions plain(double width = 100) {
  LayoutOptions o;
  o.width = width;
  o.title = o.partNames = false;
  return o;
}

int glyphCount(const Layout& l, const Glyph& g) {
  return static_cast<int>(
      std::count_if(l.glyphs.begin(), l.glyphs.end(),
                    [&](const GlyphItem& i) { return i.code == g.code; }));
}

std::vector<GlyphItem> glyphsOf(const Layout& l, const Glyph& g) {
  std::vector<GlyphItem> out;
  std::copy_if(l.glyphs.begin(), l.glyphs.end(), std::back_inserter(out),
               [&](const GlyphItem& i) { return i.code == g.code; });
  return out;
}

const NoteBox& boxOf(const Layout& l, NoteId id) {
  for (const NoteBox& b : l.notes) {
    if (b.note == id) return b;
  }
  static const NoteBox none{kNoNote, 0, 0, 0, 0, 0};
  CHECK(!"the note is drawn");
  return none;
}

/// A note's place on its staff, in steps down from the top line.
int stepOf(const Layout& l, NoteId id, size_t staff = 0) {
  const NoteBox& b = boxOf(l, id);
  const double top =
      l.systems[static_cast<size_t>(b.system)].staves[staff].y;
  return static_cast<int>(std::lround((b.y + b.height / 2 - top) * 2));
}

const TextItem* textOf(const Layout& l, const std::string& text) {
  for (const TextItem& t : l.texts) {
    if (t.text == text) return &t;
  }
  return nullptr;
}

std::string clef(const std::string& sign, int line, int octave = 0) {
  std::string x = "<clef><sign>" + sign + "</sign><line>" +
                  std::to_string(line) + "</line>";
  if (octave) {
    x += "<clef-octave-change>" + std::to_string(octave) +
         "</clef-octave-change>";
  }
  return x + "</clef>";
}

/// Quarter notes, two to a measure.
std::vector<std::string> measures(int count) {
  std::vector<std::string> out;
  for (int i = 0; i < count; ++i) {
    out.push_back(note("G4", "2") + note("A4", "2"));
  }
  return out;
}

void heads() {
  auto l = layOut(score({note("F5", "2") + note("C4", "2")}), plain());
  CHECK_EQ(stepOf(l, 0), 0);
  CHECK_EQ(stepOf(l, 1), 10);
  CHECK_EQ(l.noteAt(boxOf(l, 1).x + 0.5, boxOf(l, 1).y + 0.5), 1);
  CHECK_EQ(l.noteAt(boxOf(l, 1).x - 0.4, boxOf(l, 1).y + 0.5), 1);
  CHECK_EQ(l.noteAt(boxOf(l, 1).x - 0.4, boxOf(l, 1).y + 0.5, 0.2), kNoNote);

  Options o;
  o.attributes = clef("F", 4);
  l = layOut(score({note("A3", "2") + note("C4", "2")}, o), plain());
  CHECK_EQ(stepOf(l, 0), 0);
  CHECK_EQ(stepOf(l, 1), -2);

  // An octave lower than it is written.
  o.attributes = clef("G", 2, -1);
  l = layOut(score({note("F4", "4", "half")}, o), plain());
  CHECK_EQ(stepOf(l, 0), 0);

  // A clef that changes within a measure.
  l = layOut(score({note("F5", "2") + "<attributes>" + clef("F", 4) +
                    "</attributes>" + note("A3", "2")}),
             plain());
  CHECK_EQ(stepOf(l, 0), 0);
  CHECK_EQ(stepOf(l, 1), 0);
  CHECK_EQ(glyphCount(l, glyphs::fClef), 1);

  // Seconds in a chord stand on both sides of the stem.
  l = layOut(score({note("G4", "2") + chordNote(note("A4", "2"))}), plain());
  CHECK(std::abs(boxOf(l, 0).x - boxOf(l, 1).x) > 0.9);
  l = layOut(score({note("G4", "2") + chordNote(note("B4", "2"))}), plain());
  CHECK(std::abs(boxOf(l, 0).x - boxOf(l, 1).x) < 0.01);
}

/// What a note holds is found in any order, and in all of its <notations>.
void notesInAnyOrder() {
  const auto beamed = [](const std::string& step, const std::string& beam) {
    return "<note><notations><articulations><staccato/></articulations>"
           "</notations><beam number=\"1\">" + beam + "</beam>"
           "<notations><tied type=\"let-ring\"/><technical><up-bow/>"
           "</technical></notations><beam number=\"2\">" + beam + "</beam>"
           "<stem>down</stem><type>16th</type><duration>1</duration>"
           "<pitch><step>" + step + "</step><octave>4</octave></pitch></note>";
  };
  const auto l = layOut(
      score({beamed("C", "begin") + beamed("D", "end") + note("C4", "2")}),
      plain());
  CHECK_EQ(l.beams.size(), 2u);
  CHECK_EQ(glyphCount(l, glyphs::stringsUpBow), 2);
  CHECK_EQ(glyphCount(l, glyphs::articStaccatoAbove) +
               glyphCount(l, glyphs::articStaccatoBelow), 2);
  CHECK_EQ(l.curves.size(), 2u);
}

void accidentals() {
  Options o;
  o.attributes = key(1);
  const auto l = layOut(
      score({note("F#4", "2") + note("F4", "2"),
             note("F4", "2") + note("F4", "2"), note("F#4", "4", "half"),
             note("C#5", "2") + note("C#4", "2")},
            o),
      plain());
  // One in the key signature, then the two Cs, each in its octave. The F
  // sharp after a measure with naturals is in the key.
  CHECK_EQ(glyphCount(l, glyphs::accidentalSharp), 3);
  // Once a measure.
  CHECK_EQ(glyphCount(l, glyphs::accidentalNatural), 2);

  // One that is not needed is drawn where the file has it, unless hidden.
  const auto asked = [&](const std::string& how) {
    N n = note("F#4", "4", "half");
    n.afterType = "<accidental" + how + ">sharp</accidental>";
    const auto out = layOut(score({std::string(n)}, o), plain());
    return std::pair(glyphCount(out, glyphs::accidentalSharp) - 1,
                     glyphCount(out, glyphs::accidentalParensLeft));
  };
  CHECK(asked("") == std::pair(1, 0));
  CHECK(asked(" cautionary=\"yes\"") == std::pair(1, 1));
  CHECK(asked(" parentheses=\"yes\"") == std::pair(1, 1));
  CHECK(asked(" print-object=\"no\"") == std::pair(0, 0));

  // That of a grace note stands clear of its head, too.
  const auto g = layOut(score({note("D#5", "", "eighth") + note("C5", "4", "half")}),
                        plain());
  const auto onGrace = glyphsOf(g, glyphs::accidentalSharp);
  CHECK(onGrace.size() == 1 && onGrace[0].x < boxOf(g, 0).x - 0.5);

  // A tied note keeps the accidental over the bar line without another.
  const auto t = layOut(score({tied(note("C#5", "4", "half"), "start"),
                               tied(note("C#5", "4", "half"), "stop")}),
                        plain());
  CHECK_EQ(glyphCount(t, glyphs::accidentalSharp), 1);
  CHECK_EQ(t.curves.size(), 1u);

  // Two voices on one line of the staff share a head only at one pitch.
  const auto two = [](const N& a, const N& b) {
    return layOut(score({inVoice(a, "1") + backup("4") + inVoice(b, "2")}),
                  plain());
  };
  auto v = two(note("F#4", "4", "half"), note("F#4", "4", "half"));
  CHECK_EQ(boxOf(v, 0).x, boxOf(v, 1).x);
  CHECK_EQ(glyphCount(v, glyphs::accidentalSharp), 1);
  v = two(note("F4", "4", "half"), note("F#4", "4", "half"));
  CHECK(boxOf(v, 1).x > boxOf(v, 0).x + 1);
  CHECK_EQ(glyphCount(v, glyphs::accidentalSharp), 1);
  CHECK_EQ(glyphCount(v, glyphs::accidentalNatural), 1);
  CHECK(glyphsOf(v, glyphs::accidentalNatural)[0].x + 0.6 <
        glyphsOf(v, glyphs::accidentalSharp)[0].x);
  // Moved aside for two others, one still has its accidental beside it.
  v = layOut(score({inVoice(note("F4", "4", "half"), "1") + backup("4") +
                    inVoice(note("G#4", "4", "half"), "2") + backup("4") +
                    inVoice(note("F4", "4", "half"), "3")}),
             plain());
  const double sharp = glyphsOf(v, glyphs::accidentalSharp).at(0).x;
  CHECK(sharp < boxOf(v, 0).x && sharp > boxOf(v, 0).x - 1.5);
  // The signs of two voices keep off each other and all heads there.
  v = layOut(score({inVoice(note("C#5", "4", "half"), "1") + backup("4") +
                    inVoice(note("F#4", "4", "half"), "2") +
                    chordNote(inVoice(note("G#4", "4", "half"), "2")) +
                    chordNote(inVoice(note("A#4", "4", "half"), "2"))}),
             plain());
  const auto signs = glyphsOf(v, glyphs::accidentalSharp);
  CHECK_EQ(signs.size(), 4u);
  const Glyph& s = glyphs::accidentalSharp;
  for (size_t i = 0; i < signs.size(); ++i) {
    for (size_t j = 0; j < i; ++j) {
      CHECK(std::abs(signs[i].x - signs[j].x) >= s.right ||
            std::abs(signs[i].y - signs[j].y) >= s.bottom - s.top);
    }
    for (const NoteBox& b : v.notes) {
      CHECK(signs[i].x + s.right <= b.x || signs[i].x >= b.x + b.width ||
            signs[i].y + s.bottom <= b.y || signs[i].y + s.top >= b.y + b.height);
    }
  }
}

/// Times and their places.
void cursor() {
  std::vector<std::string> many;
  for (int i = 0; i < 12; ++i) many.push_back(note("C5", "2") + note("C5", "2"));
  const auto l = layOut(score(many), plain(40));
  CHECK(l.systems.size() > 1);
  for (const NoteId id : {0, 1, 9, 23}) {
    const auto place = l.placeOf(id / 2, id % 2 * 0.25);
    CHECK_EQ(place.system, boxOf(l, id).system);
    CHECK(std::abs(place.x - boxOf(l, id).x) < 0.01);
  }
  // Between two notes, and on to the bar line.
  CHECK(std::abs(l.placeOf(0, 0.125).x - (boxOf(l, 0).x + boxOf(l, 1).x) / 2) <
        0.01);
  const auto& first = l.systems[0].measures[0];
  CHECK_EQ(l.placeOf(0, 0.5).x, first.x + first.width);
  CHECK_EQ(l.placeOf(0, 9).x, first.x + first.width);
  CHECK_EQ(l.placeOf(0, -1).x, l.placeOf(0, 0).x);
  CHECK_EQ(l.placeOf(12, 0).system, -1);
  CHECK_EQ(l.placeOf(-1, 0).system, -1);
  CHECK_EQ(Layout{}.placeOf(0, 0).system, -1);
  CHECK_EQ(Layout{}.timeAt(0, 0).measure, -1);

  // Above, below and beside the score is the nearest time.
  CHECK_EQ(l.timeAt(-5, -50).measure, 0);
  CHECK_EQ(l.timeAt(-5, -50).at, 0.0);
  CHECK_EQ(l.timeAt(500, 500).measure, 11);
  CHECK_EQ(l.timeAt(500, 500).at, 0.5);
  const auto& second = l.systems[1];
  CHECK_EQ(l.timeAt(second.x, second.y).measure, second.measures[0].measure);

  // A measure is as long as in the score, whatever is drawn in it.
  const std::string hidden =
      "<note print-object=\"no\"><rest/><duration>6</duration></note>";
  const auto s = score({note("C5", "8", "whole"), "",
                        note("C5", "2", "quarter") + hidden,
                        note("C5", "2", "quarter")});
  const auto sparse = layOut(s, plain());
  CHECK_EQ(faultOf(s, sparse, plain()), "");
  const auto& third = sparse.systems[0].measures[2];
  const double from = sparse.placeOf(2, 0.25).x;
  CHECK(from < third.x + third.width - 0.5);
  CHECK(std::abs(sparse.placeOf(2, 0.625).x -
                 (from + third.x + third.width) / 2) < 0.01);
}

/// What must not run into a bar line, or out of sight.
void edges() {
  const auto l = layOut(
      score({note("C5", "4", "half"),
             "<direction><direction-type><dynamics><sffz/></dynamics>"
             "</direction-type></direction>" + note("C5", "4", "half")}),
      plain());
  const double bar = l.systems[0].measures[1].x;
  for (const Glyph* g :
       {&glyphs::dynamicSforzando, &glyphs::dynamicForte, &glyphs::dynamicZ}) {
    for (const auto& i : glyphsOf(l, *g)) CHECK(i.x + g->left > bar);
  }
  CHECK_EQ(glyphCount(l, glyphs::dynamicForte), 2);

  // Nor out of the system, and those before one that is moved make room.
  const auto chord = [](const std::string& kind) {
    return "<harmony><root><root-step>F</root-step></root><kind text=\"" +
           kind + "\">other</kind></harmony>";
  };
  const auto h = layOut(
      score({note("C5", "4", "half"),
             note("C5", "2") + chord("dim7") + note("C5", "1", "eighth") +
             chord("minor-major") + note("C5", "1", "eighth")}),
      plain());
  const auto* first = textOf(h, "Fdim7");
  const auto* second = textOf(h, "Fminor-major");
  CHECK(first && second);
  if (first && second) {
    const auto& system = h.systems[0];
    CHECK(second->x + second->width <= system.x + system.width + 0.01);
    CHECK(first->x + first->width < second->x);
  }

  // One said to be past the end does not make the measure longer.
  const auto past = [&](const std::string& offset) {
    std::string name = chord("7");
    name.insert(name.rfind("</harmony>"), offset);
    return layOut(score({name + std::string(note("C5", "4", "half")),
                         note("C5", "4", "half")}),
                  plain());
  };
  CHECK(std::abs(boxOf(past("<offset>6</offset>"), 1).x -
                 boxOf(past(""), 1).x) < 0.01);

  // Nor does it come before the name that is written before it.
  const auto named = [](const char* step, const char* offset) {
    return "<harmony><root><root-step>" + std::string(step) +
           "</root-step></root><kind>major</kind><offset>" + offset +
           "</offset></harmony>";
  };
  const std::string whole = note("C5", "8", "whole");
  const auto ordered =
      layOut(score({named("C", "0") + named("G", "4") + named("A", "8") + whole,
                    named("D", "0") + whole}),
             plain());
  const auto *g = textOf(ordered, "G"), *a = textOf(ordered, "A"),
             *next = textOf(ordered, "D");
  CHECK(g && a && next);
  if (g && a && next) {
    CHECK(g->x < a->x);
    CHECK(std::abs(next->x - boxOf(ordered, 1).x) < 0.01);
    // It stands by the last, and does not push that away.
    const auto without =
        layOut(score({named("C", "0") + named("G", "4") + whole}), plain());
    CHECK(std::abs(g->x - textOf(without, "G")->x) < 0.01);
    CHECK(a->x + a->width < next->x);
  }

  // Each stands at its time: the measures are as wide as they need.
  const auto names = score({chord("maj7") + note("C5", "8", "whole"),
                            chord("m7") + note("C5", "8", "whole"),
                            chord("dim") + note("C5", "2", "quarter") +
                                chord("7b9") + note("C5", "2", "quarter") +
                                chord("7sus4") + note("C5", "2", "quarter") +
                                chord("6") + note("C5", "2", "quarter")});
  for (const double width : {0.0, 40.0}) {
    const auto n = layOut(names, plain(width));
    CHECK_EQ(faultOf(names, n, plain(width)), "");
    NoteId id = 0;
    for (const char* name :
         {"Fmaj7", "Fm7", "Fdim", "F7b9", "F7sus4", "F6"}) {
      const auto* t = textOf(n, name);
      const NoteBox& box = boxOf(n, id++);
      CHECK(t && std::abs(t->x - box.x) < 0.01);
    }
  }

  // After the last note, a mark is still before the bar line.
  const auto late = layOut(
      score({note("C5", "8", "whole") +
                 "<direction><direction-type><dynamics><f/></dynamics>"
                 "</direction-type></direction>",
             note("C5", "8", "whole")}),
      plain());
  const auto f = glyphsOf(late, glyphs::dynamicForte);
  CHECK_EQ(f.size(), 1u);
  if (!f.empty()) {
    CHECK(f[0].x + glyphs::dynamicForte.right <
          late.systems[0].measures[1].x);
  }

  // The title of an endless system is where that starts.
  const std::string xml =
      "<score-partwise><work><work-title>Long</work-title></work>" +
      score(measures(30)).toXml().substr(
          score(measures(30)).toXml().find("<part-list>"));
  LayoutOptions o;
  o.width = 0;
  const auto endless = layOut(parsed(xml), o);
  CHECK(textOf(endless, "Long") && textOf(endless, "Long")->x < 1);
}

/// What stands before the notes of two voices, or beside a grace.
void signs() {
  // The signs of two notes at one height are in the order of the heads.
  auto l = layOut(
      score({inVoice(note("G5", "4", "half"), "1") +
             chordNote(note("C5", "4", "half")) + backup("4") +
             inVoice(note("C#5", "4", "half"), "2")}),
      plain());
  CHECK(boxOf(l, 1).x < boxOf(l, 2).x);
  CHECK(glyphsOf(l, glyphs::accidentalNatural).at(0).x <
        glyphsOf(l, glyphs::accidentalSharp).at(0).x);

  // Arpeggios are in one line, before all signs.
  const std::string wave = "<arpeggiate/>";
  l = layOut(score({marked(note("G5", "4", "half"), wave) + backup("4") +
                    marked(inVoice(note("A#4", "4", "half"), "2"), wave)}),
             plain());
  CHECK(l.curves.size() > 1);
  for (const auto& c : l.curves) {
    CHECK(std::abs(c.x1 - l.curves[0].x1) < 0.01);
    CHECK(c.x1 < glyphsOf(l, glyphs::accidentalSharp).at(0).x);
  }

  // Graces are before the heads and signs of the other voice.
  l = layOut(score({inVoice(note("C5", "4", "half"), "1") + backup("4") +
                    inVoice(note("C5", "", "eighth"), "2") +
                    inVoice(note("B4", "4", "half"), "2")}),
             plain());
  CHECK(boxOf(l, 1).x + boxOf(l, 1).width < boxOf(l, 0).x);
  l = layOut(score({note("C5", "", "eighth") + note("C5", "4", "half") +
                    backup("4") + inVoice(note("A#4", "4", "half"), "2")}),
             plain());
  CHECK(boxOf(l, 0).x + boxOf(l, 0).width <
        glyphsOf(l, glyphs::accidentalSharp).at(0).x);

  // One without a principal has its sign beside it.
  l = layOut(score({note("C5", "4", "half") + backup("4") +
                    inVoice(note("F#4", "", "eighth"), "2")}),
             plain());
  CHECK(glyphsOf(l, glyphs::accidentalSharp).at(0).x > boxOf(l, 1).x - 1.2);

  // Graces and signs keep off a key that changes with their measure.
  l = layOut(score({note("C5", "4", "half"),
                    "<attributes>" + key(3) + "</attributes>" +
                        note("A4", "", "eighth") + note("B4", "", "eighth") +
                        note("C5", "4", "half")}),
             plain());
  const auto sharps = glyphsOf(l, glyphs::accidentalSharp);
  CHECK_EQ(sharps.size(), 3u);
  for (const auto& i : sharps) {
    CHECK(i.x + glyphs::accidentalSharp.right < boxOf(l, 1).x);
  }

  // Marks start and end beside a grace, not on it.
  const auto slide = [](const std::string& type) {
    return "<slide type=\"" + type + "\" number=\"1\"/>";
  };
  l = layOut(score({marked(note("C5", "4", "half"), slide("start")),
                    marked(note("F#5", "", "eighth"), slide("stop")) +
                        note("G5", "4", "half")}),
             plain());
  const auto ofNote = [&](NoteId id, double width) {
    for (const auto& i : l.lines) {
      if (i.note == id && std::abs(i.width - width) < 0.001) return i;
    }
    CHECK(!"the line is drawn");
    return l.lines[0];
  };
  CHECK(ofNote(0, 0.16).x2 < glyphsOf(l, glyphs::accidentalSharp).at(0).x);
  l = layOut(score({note("G4", "4", "half") +
                        marked(note("C5", "", "eighth"), slide("start")),
                    marked(note("G5", "4", "half"), slide("stop"))}),
             plain());
  CHECK(ofNote(1, 0.16).x1 > boxOf(l, 1).x + boxOf(l, 1).width);
}

void beamsAndStems() {
  const auto eighth = [](const std::string& what, const std::string& beam) {
    return beamed(note(what, "1", "eighth"), beam);
  };
  auto l = layOut(score({eighth("G4", "begin") + eighth("A4", "end") +
                         note("C4", "1", "eighth") + note("C6", "1", "eighth")}),
                  plain());
  CHECK_EQ(l.beams.size(), 1u);
  CHECK_EQ(glyphCount(l, glyphs::flag8thUp), 1);
  CHECK_EQ(glyphCount(l, glyphs::flag8thDown), 1);
  // Over the heads, over all of the group.
  CHECK(l.beams[0].y1 < boxOf(l, 1).y - 2);
  CHECK(l.beams[0].x1 < boxOf(l, 1).x);
  CHECK(l.beams[0].x2 > boxOf(l, 1).x + 0.9);

  // A rest inside a group keeps off its beam.
  l = layOut(score({eighth("C5", "begin") + note("", "1", "eighth") +
                    eighth("C5", "continue") + eighth("C5", "end")}),
             plain());
  CHECK_EQ(l.beams.size(), 1u);
  CHECK(boxOf(l, 1).y + boxOf(l, 1).height <=
        std::min(l.beams[0].y1, l.beams[0].y2));

  // Drums follow the file, under a beam its first note, and others do not.
  const auto drum = [](const std::string& step, const char* stem,
                       const std::string& type) {
    N out = note("x" + step + "5", type == "half" ? "2" : "1", type);
    out.afterType = std::string("<stem>") + stem + "</stem>";
    return out;
  };
  const auto stems = [](const Layout& of) {
    std::string out;
    for (const LineItem& i : of.lines) {
      if (i.note == kNoNote || i.y1 == i.y2) continue;  // A ledger line.
      out += i.y2 < i.y1 ? '^' : 'v';
    }
    return out;
  };
  CHECK_EQ(stems(layOut(score({drum("G", "up", "half") +
                               drum("G", "down", "half")}),
                        plain())),
           "^v");
  CHECK_EQ(stems(layOut(score({beamed(drum("G", "up", "eighth"), "begin") +
                               beamed(drum("G", "down", "eighth"), "end")}),
                        plain())),
           "^^");
  N pitched = note("C6", "4", "half");
  pitched.afterType = "<stem>up</stem>";
  CHECK_EQ(stems(layOut(score({pitched}), plain())), "v");

  // A tie between stems that differ is above, but not over another voice.
  const auto tieSide = [](const Layout& of, NoteId from) {
    CHECK_EQ(of.curves.size(), 1u);
    return of.curves[0].y1 < boxOf(of, from).y + 0.5 ? '^' : 'v';
  };
  for (const bool up : {true, false}) {
    CHECK_EQ(tieSide(layOut(score({tied(drum("B", up ? "up" : "down", "half"),
                                        "start") +
                                   tied(drum("B", up ? "down" : "up", "half"),
                                        "stop")}),
                            plain()),
                     0),
             '^');
  }
  CHECK_EQ(tieSide(layOut(score({tied(note("E4", "4", "half"), "start"),
                                 inVoice(note("G4", "4", "half"), "1") +
                                     backup("4") +
                                     inVoice(tied(note("E4", "4", "half"),
                                                  "stop"),
                                             "2")}),
                          plain()),
                   0),
           'v');

  // Nor over the rest of a chord.
  CHECK_EQ(tieSide(layOut(score({tied(note("E4", "4", "half"), "start"),
                                 tied(note("E4", "4", "half"), "stop") +
                                     chordNote(note("G4", "4", "half")) +
                                     chordNote(note("G5", "4", "half"))}),
                          plain()),
                   0),
           'v');

  // Two voices have their stems apart.
  l = layOut(score({inVoice(note("C5", "4", "half"), "1") + backup("4") +
                    inVoice(note("E4", "4", "half"), "2")}),
             plain());
  double up = 0, down = 0;
  for (const LineItem& i : l.lines) {
    if (i.note == 0) up = i.y2 - i.y1;
    if (i.note == 1) down = i.y2 - i.y1;
  }
  CHECK(up < 0);
  CHECK(down > 0);
}

/// Two staves, G and F clef.
Options piano() {
  Options o;
  o.attributes = "<staves>2</staves><clef number=\"1\"><sign>G</sign>"
                 "<line>2</line></clef><clef number=\"2\"><sign>F</sign>"
                 "<line>4</line></clef>";
  return o;
}

void chords() {
  // The first note of a chord may be hidden.
  N hidden = note("E5", "2");
  hidden.attributes = "print-object=\"no\"";
  auto l = layOut(
      score({note("C5", "2") + hidden + chordNote(note("G5", "2"))}), plain());
  CHECK_EQ(l.notes.size(), 2u);
  CHECK(boxOf(l, 2).x > boxOf(l, 0).x + 2);

  // A grace note on the other staff than its principal.
  l = layOut(score({inVoice(note("C3", "", "eighth"), "1", 2) +
                    inVoice(note("C5", "4", "half"), "1", 1)},
                   piano()),
             plain());
  CHECK_EQ(stepOf(l, 0, 1), 5);
  CHECK_EQ(stepOf(l, 1, 0), 3);

  // Graces at a rest that fills the measure.
  l = layOut(score({note("C5", "4", "half"),
                    note("", "4", "") + note("G4", "", "eighth"),
                    note("G4", "", "eighth") + note("", "4", ""),
                    note("C5", "4", "half")}),
             plain());
  const auto& bars = l.systems[0].measures;
  CHECK(boxOf(l, 2).x > boxOf(l, 1).x + 1);
  CHECK(boxOf(l, 2).x + boxOf(l, 2).width < bars[2].x);
  CHECK(boxOf(l, 3).x > bars[2].x && boxOf(l, 3).x < boxOf(l, 4).x);
}

void rests() {
  // One line: the rest hangs from it, and the bar lines cross it.
  Options o;
  o.attributes = "<staff-details><staff-lines>1</staff-lines></staff-details>"
                 "<clef><sign>percussion</sign></clef>";
  auto l = layOut(score({note("", "4", "")}, o), plain());
  const double top = l.systems[0].staves[0].y;
  CHECK_EQ(glyphsOf(l, glyphs::restWhole).at(0).y, top + 2);
  CHECK(std::any_of(l.lines.begin(), l.lines.end(), [&](const LineItem& i) {
    return i.x1 == i.x2 && i.y1 == top + 1 && i.y2 == top + 3;
  }));

  // A pickup's rest shows its own value; one as long as the time asks does not.
  l = layOut(score({note("", "2"), note("", "4", "half")}), plain());
  CHECK_EQ(glyphCount(l, glyphs::restQuarter), 1);
  CHECK_EQ(glyphCount(l, glyphs::restWhole), 1);

  // The rest of one voice keeps off the notes of the other.
  for (const char* key : {"C6", "F5", "A4"}) {
    l = layOut(score({inVoice(note("", "4", "half"), "1") + backup("4") +
                      inVoice(note(key, "2"), "2") +
                      inVoice(note(key, "2"), "2")}),
               plain());
    CHECK(boxOf(l, 0).y + boxOf(l, 0).height <= boxOf(l, 1).y - 0.1);
    l = layOut(score({inVoice(note(key, "4", "half"), "1") + backup("4") +
                      inVoice(note("", "2"), "2") +
                      inVoice(note("G3", "2"), "2")}),
               plain());
    CHECK(boxOf(l, 1).y >= boxOf(l, 0).y + 1 - 0.01);
  }
}

void tremolos() {
  const auto stroke = [](const std::string& type) {
    return "<ornaments><tremolo type=\"" + type + "\">3</tremolo></ornaments>";
  };
  const auto l = layOut(score({marked(note("C5", "2", "half"), stroke("start")) +
                               marked(note("E5", "2", "half"), stroke("stop"))}),
                        plain());
  CHECK_EQ(l.beams.size(), 3u);
  CHECK(l.beams[0].x1 > boxOf(l, 0).x && l.beams[0].x2 < boxOf(l, 1).x + 1.2);
}

std::string onString(int string, int fret, const std::string& more = "") {
  return "<technical><string>" + std::to_string(string) + "</string><fret>" +
         std::to_string(fret) + "</fret>" + more + "</technical>";
}

N fretted(const std::string& what, const std::string& duration,
          const std::string& type, const std::string& technical) {
  N n = note(what, duration, type);
  n.notations = technical;
  return n;
}

/// The strings of a system's first staff, as pieces of line.
std::vector<LineItem> stringsOf(const Layout& l, double y) {
  std::vector<LineItem> out;
  for (const LineItem& i : l.lines) {
    if (std::abs(i.y1 - y) < 1e-9 && i.y1 == i.y2 && i.note == kNoNote) {
      out.push_back(i);
    }
  }
  return out;
}

N marked(const std::string& what, const std::string& notations,
         const std::string& duration = "2") {
  N n = note(what, duration);
  n.notations = notations;
  return n;
}

void tablature() {
  Options tab;
  tab.attributes = key(3) + clef("TAB", 5);
  const auto s =
      score({fretted("E4", "1", "eighth", onString(2, 5)).operator std::string() +
                 std::string(fretted("G4", "1", "eighth", onString(2, 8))) +
                 std::string(fretted("E2", "2", "quarter", onString(6, 0)))},
            tab);
  const auto l = layOut(s, plain());
  const double top = l.systems[0].staves[0].y;
  CHECK_EQ(l.systems[0].height, 7.5);
  CHECK_EQ(glyphCount(l, glyphs::tabClef), 1);
  // Of the signatures only the time, and numbers for heads.
  CHECK_EQ(glyphCount(l, glyphs::accidentalSharp), 0);
  CHECK_EQ(glyphCount(l, glyphs::timeSig2), 1);
  CHECK_EQ(glyphCount(l, glyphs::noteheadBlack), 0);
  CHECK_EQ(glyphCount(l, glyphs::flag8thUp), 2);
  const auto* five = textOf(l, "5");
  CHECK(five && five->style == TextStyle::fret && five->note == 0);
  CHECK(std::abs(boxOf(l, 0).y + boxOf(l, 0).height / 2 - top - 1.5) < 1e-9);
  CHECK(std::abs(boxOf(l, 2).y + boxOf(l, 2).height / 2 - top - 7.5) < 1e-9);
  // A string is open around its frets.
  CHECK_EQ(stringsOf(l, top).size(), 1u);
  const auto second = stringsOf(l, top + 1.5);
  CHECK_EQ(second.size(), 3u);
  for (const LineItem& i : second) {
    for (const NoteId id : {0, 1}) {
      const NoteBox& b = boxOf(l, id);
      CHECK(i.x2 < b.x || i.x1 > b.x + b.width);
    }
  }

  // Without a string or fret one is found, on a string that is free.
  const auto textAt = [](const Layout& x, NoteId id) {
    for (const TextItem& t : x.texts) {
      if (t.note == id && t.style == TextStyle::fret) return t.text;
    }
    return std::string("none");
  };
  const auto found = layOut(
      score({std::string(fretted("E4", "2", "quarter", onString(1, 0))) +
             std::string(chordNote(note("F4", "2"))) +
             std::string(note("C2", "2"))},
            tab),
      plain());
  CHECK_EQ(textAt(found, 1), "6");  // On the second string.
  CHECK_EQ(textAt(found, 2), "?");
  Options bass;
  bass.attributes =
      clef("TAB", 5) +
      "<staff-details><staff-lines>4</staff-lines><staff-tuning line=\"1\">"
      "<tuning-step>D</tuning-step><tuning-octave>1</tuning-octave>"
      "</staff-tuning><capo>1</capo></staff-details>";
  const auto low =
      layOut(score({std::string(note("E1", "2")) + std::string(note("A1", "2"))}, bass), plain());
  CHECK_EQ(textAt(low, 0), "1");  // D1 with a capo is D sharp.
  CHECK_EQ(textAt(low, 1), "6");
  CHECK_EQ(low.systems[0].height, 4.5);
  CHECK_EQ(glyphCount(low, glyphs::tabClef4), 1);

  // How the notes are played.
  N start = fretted("D4", "1", "eighth",
                    "<slide type=\"start\"/>" +
                        onString(3, 7,
                                 "<hammer-on type=\"start\"/>"
                                 "<bend><bend-alter>1</bend-alter></bend>"
                                 "<bend><bend-alter>0</bend-alter><release/>"
                                 "</bend>"));
  N stop = fretted("E4", "1", "eighth",
                   "<slide type=\"stop\"/>" +
                       onString(3, 9, "<hammer-on type=\"stop\"/>"));
  N dead = fretted("E4", "2", "quarter", onString(3, 9));
  dead.afterType = "<notehead>x</notehead>";
  const auto played = layOut(
      score({std::string(start) + std::string(stop) + std::string(dead)}, tab),
      plain());
  CHECK(textOf(played, "H") && textOf(played, "sl."));
  CHECK(textOf(played, "\u00bd"));
  CHECK_EQ(glyphCount(played, glyphs::arrowheadBlackUp), 1);
  CHECK_EQ(glyphCount(played, glyphs::arrowheadBlackDown), 1);
  CHECK_EQ(textAt(played, 2), "X");
  // The bend has room.
  CHECK(glyphsOf(played, glyphs::arrowheadBlackDown)[0].x + 0.5 <
        boxOf(played, 1).x);

  // Two notes slid at once have one word.
  const auto slid = [&](const char* type) {
    const auto slide = [&](const char* number) {
      return "<slide type=\"" + std::string(type) + "\" number=\"" + number +
             "\"/>";
    };
    return std::string(
               fretted("E4", "1", "eighth", slide("1") + onString(2, 5))) +
           std::string(chordNote(
               fretted("G4", "1", "eighth", slide("2") + onString(1, 3))));
  };
  const auto once = layOut(score({slid("start") + slid("stop")}, tab), plain());
  CHECK_EQ(std::count_if(once.texts.begin(), once.texts.end(),
                         [](const TextItem& t) { return t.text == "sl."; }),
           1);

  // Each of two voices has its own string, and a rest is not on the other's.
  const auto voices = layOut(
      score({inVoice(note("G4", "2"), "1", 1) +
             inVoice(fretted("D4", "2", "quarter", onString(3, 7)), "1", 1) +
             "<backup><duration>4</duration></backup>" +
             inVoice(note("F4", "2"), "2", 1) + inVoice(note("", "2"), "2", 1)},
            tab),
      plain());
  CHECK_EQ(textAt(voices, 0), "3");
  CHECK_EQ(textAt(voices, 2), "6");
  const auto silent = glyphsOf(voices, glyphs::restQuarter);
  CHECK(silent.size() == 1 && silent[0].y > boxOf(voices, 1).y + 2);

  // A capo put on later is not on before.
  const auto later = layOut(
      score({std::string(note("E4", "2")),
             "<attributes><staff-details><capo>2</capo></staff-details>"
             "</attributes>" + std::string(note("A4", "2"))},
            tab),
      plain());
  CHECK_EQ(textAt(later, 0), "0");
  CHECK_EQ(textAt(later, 1), "3");

  // Strokes without a stem, a dot off the strings, and a ghost note's bracket.
  N struck = marked("D4", "<ornaments><tremolo type=\"single\">3</tremolo>"
                          "</ornaments><articulations><staccato/>"
                          "</articulations>");
  struck.afterType = "<notehead parentheses=\"yes\">normal</notehead>";
  const auto strokes = layOut(score({std::string(struck)}, tab), plain());
  CHECK_EQ(glyphCount(strokes, glyphs::tremolo3), 1);
  CHECK_EQ(textAt(strokes, 0), "(3)");
  const auto& staff = strokes.systems[0];
  for (const auto* dot :
       {&glyphs::articStaccatoAbove, &glyphs::articStaccatoBelow}) {
    for (const GlyphItem& g : glyphsOf(strokes, *dot)) {
      CHECK(g.y < staff.y || g.y > staff.y + staff.height);
    }
  }

  // Bent twice, the second goes higher; let down first, it comes from above.
  const auto bent = [&](const std::string& bends) {
    return layOut(score({std::string(fretted("D4", "2", "quarter",
                                             onString(3, 7, bends)))},
                        tab),
                  plain());
  };
  const std::string up = "<bend><bend-alter>1</bend-alter></bend>";
  const auto twice = glyphsOf(
      bent(up + "<bend><bend-alter>2</bend-alter></bend>"),
      glyphs::arrowheadBlackUp);
  CHECK(twice.size() == 2 && twice[1].y < twice[0].y - 1.5);
  const auto down = bent("<bend><bend-alter>0</bend-alter><release/></bend>");
  CHECK(down.curves.size() == 1 && down.curves[0].y1 < down.systems[0].y);

  // Beside the notation, a tablature leaves the rests and times to that.
  Options both;
  both.attributes = "<staves>2</staves>" +
                    std::string("<clef number=\"2\"><sign>TAB</sign></clef>");
  const auto two = layOut(
      score({inVoice(note("E4", "2"), "1", 1) + inVoice(note("", "2"), "1", 1) +
             "<backup><duration>4</duration></backup>" +
             inVoice(fretted("E4", "2", "quarter", onString(1, 0)), "5", 2) +
             inVoice(note("", "2"), "5", 2)},
            both),
      plain());
  CHECK_EQ(glyphCount(two, glyphs::restQuarter), 1);
  CHECK_EQ(glyphCount(two, glyphs::timeSig4), 1);
  CHECK_EQ(two.systems[0].height,
           two.systems[0].staves[1].y - two.systems[0].staves[0].y + 7.5);
}

std::string direction(const std::string& inside,
                      const std::string& placement = "below",
                      const std::string& sound = "") {
  return "<direction placement=\"" + placement + "\"><direction-type>" +
         inside + "</direction-type>" + sound + "</direction>";
}

std::string finger(const std::string& text) {
  return "<technical><fingering>" + text + "</fingering></technical>";
}

/// Fingers, bows and ornaments.
void signsOnNotes() {
  const auto l = layOut(
      score({std::string(marked("C5", finger("1"))) +
                 std::string(chordNote(marked("E5", finger("3")))) +
                 std::string(marked("C5", "<technical><string>2</string>"
                                          "<up-bow/></technical>")),
             std::string(marked("C5", "<ornaments><delayed-inverted-turn/>"
                                      "<accidental-mark>sharp</accidental-mark>"
                                      "</ornaments>")) +
                 std::string(marked("C5", "<fermata type=\"inverted\"/>"
                                          "<technical><harmonic/></technical>"))}),
      plain());
  const double top = l.systems[0].staves[0].y;
  const auto one = glyphsOf(l, glyphs::fingering1);
  const auto three = glyphsOf(l, glyphs::fingering3);
  CHECK_EQ(one.size(), 1u);
  CHECK_EQ(three.size(), 1u);
  if (one.size() == 1 && three.size() == 1) {
    // In the order of the notes, over the staff.
    CHECK(three[0].y < one[0].y - 0.9 && one[0].y <= top);
  }
  const auto string = glyphsOf(l, glyphs::guitarString2);
  const auto bow = glyphsOf(l, glyphs::stringsUpBow);
  CHECK(string.size() == 1 && bow.size() == 1 && bow[0].y < string[0].y);
  const auto turn = glyphsOf(l, glyphs::ornamentTurnInverted);
  CHECK(turn.size() == 1 && turn[0].x > boxOf(l, 3).x + 1);
  const auto sharp = glyphsOf(l, glyphs::accidentalSharp);
  CHECK(sharp.size() == 1 && turn.size() == 1 && sharp[0].y < turn[0].y);
  const auto fermata = glyphsOf(l, glyphs::fermataBelow);
  CHECK(fermata.size() == 1 && fermata[0].y > top + 4);
  CHECK_EQ(glyphCount(l, glyphs::stringsHarmonic), 1);

  // A trill goes on over the bar line and the end of a system.
  std::vector<std::string> many(12, note("C5", "4", "half"));
  many[0] = marked("C5",
                   "<ornaments><trill-mark/><wavy-line type=\"start\"/>"
                   "</ornaments>",
                   "4");
  many[11] =
      marked("C5", "<ornaments><wavy-line type=\"stop\"/></ornaments>", "4");
  const auto s = score(many);
  const auto t = layOut(s, plain(40));
  CHECK_EQ(faultOf(s, t, plain(40)), "");
  CHECK(t.systems.size() > 1);
  for (const auto& system : t.systems) {
    const auto waves = glyphsOf(t, glyphs::wiggleTrill);
    CHECK(std::any_of(waves.begin(), waves.end(), [&](const GlyphItem& i) {
      return i.y < system.y + 1 && i.y > system.top - 1;
    }));
  }
}

void pedals() {
  const auto pedal = [](const std::string& type, const std::string& line) {
    return direction("<pedal type=\"" + type + "\" line=\"" + line + "\"/>");
  };
  const std::string quarter = note("C5", "2");
  const auto l = layOut(score({pedal("start", "no") + quarter + quarter +
                                   pedal("stop", "no"),
                               pedal("start", "yes") + quarter +
                                   pedal("change", "yes") + quarter,
                               quarter + pedal("stop", "yes") + quarter,
                               pedal("start", "no") + quarter + quarter}),
                        plain());
  const auto press = glyphsOf(l, glyphs::keyboardPedalPed);
  const auto star = glyphsOf(l, glyphs::keyboardPedalUp);
  CHECK_EQ(press.size(), 2u);  // The last is never let up.
  CHECK_EQ(star.size(), 1u);
  const double bottom = l.systems[0].staves[0].y + 4;
  if (!press.empty() && !star.empty()) {
    CHECK_EQ(press[0].y, star[0].y);
    CHECK(press[0].x < star[0].x && press[0].y > bottom);
    CHECK(star[0].x < l.systems[0].measures[1].x);
  }
  // Pressed again with nothing said of letting go.
  const auto presses =
      layOut(score({pedal("start", "no") + quarter + quarter,
                    pedal("start", "no") + quarter + quarter,
                    pedal("change", "no") + quarter + quarter,
                    quarter + pedal("stop", "no") + quarter}),
             plain());
  CHECK_EQ(glyphCount(presses, glyphs::keyboardPedalPed), 3);
  // Two hooks and a notch.
  int upright = 0, slanted = 0;
  for (const LineItem& i : l.lines) {
    if (i.y1 < bottom + 0.1 || i.y2 < bottom + 0.1) continue;
    if (i.x1 == i.x2) {
      ++upright;
    } else if (i.y1 != i.y2) {
      ++slanted;
    }
  }
  CHECK_EQ(upright, 2);
  CHECK_EQ(slanted, 2);

  // One that goes on is still down until it is let up.
  const auto held = layOut(
      score({pedal("start", "no") + quarter + quarter,
             pedal("continue", "no") + quarter + quarter,
             quarter + quarter, quarter + pedal("stop", "no") + quarter}),
      plain());
  const auto up = glyphsOf(held, glyphs::keyboardPedalUp);
  CHECK_EQ(up.size(), 1u);
  if (!up.empty()) CHECK(up[0].x > held.systems[0].measures[3].x);
  // A line pressed again without an end, or with the end written late.
  for (const bool isLate : {false, true}) {
    const auto again = layOut(
        score({pedal("start", "yes") + quarter + quarter,
               pedal("start", "yes") + (isLate ? pedal("stop", "yes") : "") +
                   quarter + quarter,
               quarter + pedal("stop", "yes") + quarter}),
        plain());
    const auto& staff = again.systems[0].staves[0];
    const auto isLong = [&](const LineItem& i) {
      return i.y1 == i.y2 && i.y1 > staff.y + 4.1 && i.x2 - i.x1 > 3;
    };
    CHECK_EQ(std::count_if(again.lines.begin(), again.lines.end(), isLong), 2);
  }

  // Two lines of dashes, each after its own words.
  const auto start = [](const char* number) {
    return "<dashes type=\"start\" number=\"" + std::string(number) + "\"/>";
  };
  const auto stop = [](const char* number) {
    return "<dashes type=\"stop\" number=\"" + std::string(number) + "\"/>";
  };
  const auto both = layOut(
      score({direction("<words>cresc.</words>") + direction(start("1")) +
             direction("<words>rit.</words>", "above") +
             direction(start("2"), "above") + quarter + quarter + quarter +
             direction(stop("1")) + direction(stop("2"), "above") + quarter}),
      plain());
  CHECK_EQ(std::count_if(both.lines.begin(), both.lines.end(),
                         [](const LineItem& i) { return i.dash > 0; }),
           2);

  // Words are not for the dashes on the other side, though those end first.
  const auto sides = layOut(
      score({direction("<words>cresc.</words>") + direction(start("1")) +
             direction(start("2"), "above") + quarter + quarter +
             direction(stop("2"), "above") + quarter + direction(stop("1")) +
             quarter}),
      plain());
  const auto* cresc = textOf(sides, "cresc.");
  double end = 0;
  for (const LineItem& i : sides.lines) {
    if (cresc && i.dash > 0 && std::abs(i.y1 - cresc->y) < 1) end = i.x2;
  }
  CHECK(end > boxOf(sides, 2).x);

  // Dashes go on from their words, over the bar line.
  const auto d = layOut(
      score({direction("<words>cresc.</words>") +
                 direction("<dashes type=\"start\"/>") + quarter + quarter,
             quarter + direction("<dashes type=\"stop\"/>") + quarter}),
      plain());
  const auto* words = textOf(d, "cresc.");
  const auto dashes =
      std::find_if(d.lines.begin(), d.lines.end(),
                   [](const LineItem& i) { return i.dash > 0; });
  CHECK(words && dashes != d.lines.end());
  if (words && dashes != d.lines.end()) {
    CHECK(dashes->x1 > words->x + words->width);
    CHECK(dashes->x2 > d.systems[0].measures[1].x);
    CHECK(dashes->y1 < words->y && dashes->y1 > words->y - words->size);
  }

  // What sends the reader elsewhere ends at the bar line.
  const auto j = layOut(
      score({quarter + quarter +
                 direction("<words>D.S. al Coda</words>", "above",
                           "<sound dalsegno=\"a\"/>"),
             quarter + quarter}),
      plain());
  const auto* jump = textOf(j, "D.S. al Coda");
  CHECK(jump && std::abs(jump->x + jump->width -
                         j.systems[0].measures[1].x) < 0.01);
}

/// Measures with nothing to play.
void longRests() {
  const std::string quarter = note("C5", "2");
  const std::string rest =
      "<note><rest measure=\"yes\"/><duration>4</duration></note>";
  const auto s = score({quarter + quarter, rest, rest, "", rest,
                        quarter + quarter, rest, direction("<words>a</words>") +
                        rest, rest, "<attributes>" + key(2) + "</attributes>" + rest});
  const auto l = layOut(s, plain());
  CHECK_EQ(faultOf(s, l, plain()), "");
  CHECK_EQ(glyphCount(l, glyphs::timeSig4), 1 + 1);  // 2/4, and four measures.
  // On its own, and before the change of the key.
  CHECK_EQ(glyphCount(l, glyphs::restWhole), 2);
  CHECK_EQ(l.systems[0].measures.size(), 10u);
  const auto& measures = l.systems[0].measures;
  CHECK(std::abs(measures[2].width - measures[3].width) < 0.01);
  CHECK(measures[2].width < 4);
  // A system does not break it.
  for (const double width : {24.0, 30.0, 40.0}) {
    const auto n = layOut(s, plain(width));
    CHECK_EQ(faultOf(s, n, plain(width)), "");
    for (const auto& system : n.systems) {
      const int first = system.measures[0].measure;
      CHECK(first < 2 || first > 4);
    }
  }

  // Measures of hidden notes, or under a sign, are not rests.
  const std::string hidden =
      "<note print-object=\"no\"><rest/><duration>4</duration></note>";
  CHECK_EQ(layOut(score({quarter + quarter, hidden, hidden}), plain())
               .glyphs.size() -
               layOut(score({quarter + quarter}), plain()).glyphs.size(),
           0u);

  // An empty measure is a rest, but not one with a hidden one.
  const auto e = layOut(
      score({quarter + quarter, "", quarter + quarter,
             "<note print-object=\"no\"><rest/><duration>4</duration></note>"}),
      plain());
  CHECK_EQ(glyphCount(e, glyphs::restWhole), 1);

  const auto style = [](const std::string& type, const std::string& count) {
    return "<attributes><measure-style><measure-repeat type=\"" + type + "\">" +
           count + "</measure-repeat></measure-style></attributes>";
  };
  const auto r = layOut(
      score({quarter + quarter, style("start", "1") + quarter + quarter, "",
             style("stop", "") + quarter + quarter, style("start", "2"), "",
             style("stop", "") + quarter + quarter}),
      plain());
  CHECK_EQ(glyphCount(r, glyphs::repeat1Bar), 2);
  for (const char* length : {"2", "4"}) {
    std::vector<std::string> bars{quarter + quarter + quarter + quarter,
                                      style("start", length)};
    bars.resize(1 + std::stoul(length));
    bars.push_back(style("stop", "") + rest);
    bars.push_back(rest);
    const auto sign = *length == '2' ? &glyphs::repeat2Bars : &glyphs::repeat4Bars;
    // On one system, whatever the width.
    for (const double width : {0.0, 16.0, 22.0, 26.0, 30.0, 40.0}) {
      const auto n = layOut(score(bars), plain(width));
      CHECK_EQ(glyphCount(n, *sign), 1);
      CHECK_EQ(glyphCount(n, glyphs::timeSig4), 1);  // Only the rests' time.
    }
  }
  // Two measures that do not fit on one system are not pressed together, nor
  // is a chain of repeats that begin at different measures.
  std::string dense;
  for (int i = 0; i < 16; ++i) dense += note("C5", "1", "16th");
  const auto parts = [&](const std::vector<std::vector<std::string>>& all) {
    std::string xml = "<score-partwise><part-list>";
    for (size_t p = 0; p < all.size(); ++p) {
      const auto id = "P" + std::to_string(p);
      xml += "<score-part id=\"" + id + "\"><part-name/></score-part>";
    }
    xml += "</part-list>";
    for (size_t p = 0; p < all.size(); ++p) {
      xml += "<part id=\"P" + std::to_string(p) + "\">";
      for (size_t m = 0; m < all[p].size(); ++m) {
        xml += "<measure>" +
               std::string(m == 0 ? "<attributes><divisions>4</divisions>"
                                    "</attributes>"
                                  : "") +
               all[p][m] + "</measure>";
      }
      xml += "</part>";
    }
    return parsed(xml + "</score-partwise>");
  };
  const std::string filled = note("C5", "16", "whole");
  const auto from = [&](size_t start, size_t count) {
    std::vector<std::string> bars(count);
    for (size_t m = 0; m < start; ++m) bars[m] = filled;
    bars[start] = style("start", "2");
    return bars;
  };
  const auto tight = parts({std::vector<std::string>(8, dense), from(2, 8)});
  const auto t = layOut(tight, plain(40));
  CHECK_EQ(faultOf(tight, t, plain(40)), "");
  CHECK_EQ(t.systems.size(), 8u);
  CHECK_EQ(glyphCount(t, glyphs::repeat2Bars), 3);
  for (const auto& i : glyphsOf(t, glyphs::repeat2Bars)) {
    CHECK(i.x + glyphs::repeat2Bars.right < 40);
  }
  const auto chain = parts({std::vector<std::string>(24, dense), from(1, 24),
                            from(2, 24)});
  const auto k = layOut(chain, plain(100));
  CHECK(k.systems.size() >= 8);
  for (const auto& system : k.systems) CHECK(system.measures.size() <= 4);

  // A break of the file within such a repeat is not taken.
  auto broken = std::vector<std::string>(10, filled);
  broken[5] = "<print new-system=\"yes\"/>" + filled;
  auto breaking = plain(100);
  breaking.fileBreaks = true;
  auto signs = std::vector<std::string>(10, filled);
  signs[4] = style("start", "2");
  signs[5] = "";
  signs[6] = style("stop", "") + filled;
  CHECK_EQ(layOut(parts({broken, signs}), breaking).systems.size(),
           layOut(parts({std::vector<std::string>(10, filled), signs}), breaking)
               .systems.size());

  // The hidden rests of a tablature under a staff are nothing to see.
  std::string twoStaves =
      "<score-partwise><part-list><score-part id=\"P\"><part-name/>"
      "</score-part></part-list><part id=\"P\">";
  for (int m = 0; m < 4; ++m) {
    twoStaves +=
        "<measure>" +
        std::string(m ? ""
                      : "<attributes><divisions>1</divisions><staves>2</staves>"
                        "<clef number=\"1\"><sign>G</sign><line>2</line></clef>"
                        "<clef number=\"2\"><sign>TAB</sign><line>5</line>"
                        "</clef></attributes>") +
        "<note><rest measure=\"yes\"/><duration>4</duration><staff>1</staff>"
        "</note><backup><duration>4</duration></backup>"
        "<note print-object=\"no\"><rest measure=\"yes\"/>"
        "<duration>4</duration><voice>5</voice><staff>2</staff></note>"
        "</measure>";
  }
  CHECK_EQ(glyphCount(layOut(parsed(twoStaves + "</part></score-partwise>"),
                             plain()),
                      glyphs::restWhole),
           0);

  const auto two = glyphsOf(r, glyphs::repeat2Bars);
  CHECK_EQ(two.size(), 1u);
  if (!two.empty()) {
    CHECK(std::abs(two[0].x + glyphs::repeat2Bars.right / 2 -
                   r.systems[0].measures[5].x) < 0.01);
  }
  CHECK_EQ(glyphCount(r, glyphs::noteheadBlack), 6);
  CHECK_EQ(glyphCount(r, glyphs::restWhole), 0);
}

void groups() {
  const std::string measure =
      "<measure number=\"1\"><note><rest/><duration>4</duration></note>"
      "</measure>";
  const auto of = [&](const std::string& list) {
    std::string xml = "<score-partwise><part-list>" + list + "</part-list>";
    for (const char* id : {"A", "B", "C"}) {
      xml += "<part id=\"" + std::string(id) + "\">" + measure + "</part>";
    }
    return parsed(xml + "</score-partwise>");
  };
  const auto part = [](const std::string& id) {
    return "<score-part id=\"" + id + "\"><part-name>" + id +
           "</part-name></score-part>";
  };
  const auto start = [](const std::string& number, const std::string& inside) {
    return "<part-group type=\"start\" number=\"" + number + "\">" + inside +
           "</part-group>";
  };
  const auto stop = [](const std::string& number) {
    return "<part-group type=\"stop\" number=\"" + number + "\"/>";
  };
  LayoutOptions o;
  const auto l = layOut(
      of(start("1", "<group-name>All</group-name>"
                    "<group-symbol>brace</group-symbol>"
                    "<group-barline>no</group-barline>") +
         start("2", "<group-symbol>bracket</group-symbol>"
                    "<group-barline>yes</group-barline>") +
         part("A") + part("B") + stop("2") + part("C") + stop("1")),
      o);
  CHECK_EQ(glyphCount(l, glyphs::bracketTop), 1);
  CHECK_EQ(glyphCount(l, glyphs::brace), 1);
  // The outer one is further out, and its name before those of the parts.
  CHECK(glyphsOf(l, glyphs::brace)[0].x < glyphsOf(l, glyphs::bracketTop)[0].x);
  const auto *all = textOf(l, "All"), *a = textOf(l, "A");
  CHECK(all && a && all->x >= 0 && all->x + all->width < a->x);
  // A bar line from the first staff to the second and not on to the third.
  const auto& system = l.systems[0];
  const double end = system.x + system.width;
  const auto between = [&](size_t i) {
    const double from = system.staves[i].y + 4, to = system.staves[i + 1].y;
    return std::any_of(l.lines.begin(), l.lines.end(), [&](const LineItem& x) {
      return std::abs(x.x1 - end) < 0.5 && std::abs(x.y1 - from) < 0.01 &&
             std::abs(x.y2 - to) < 0.01;
    });
  };
  CHECK(between(0));
  CHECK(!between(1));
  // One part of a group alone has no bracket.
  o.parts = {true, false, true};
  const auto two = layOut(
      of(start("2", "<group-symbol>bracket</group-symbol>") + part("A") +
         part("B") + stop("2") + part("C")),
      o);
  CHECK_EQ(glyphCount(two, glyphs::bracketTop), 0);
}

void spreadChord() {
  // One chord on both staves of a piano: one flag, one stem through both.
  const auto l = layOut(
      score({inVoice(note("C5", "1", "eighth"), "1", 1) +
             chordNote(inVoice(note("C3", "1", "eighth"), "1", 2))},
            piano()),
      plain());
  CHECK_EQ(l.systems[0].staves.size(), 2u);
  CHECK_EQ(glyphCount(l, glyphs::flag8thUp), 1);
  CHECK(std::any_of(l.lines.begin(), l.lines.end(), [&](const LineItem& i) {
    return i.note == 0 && i.x1 == i.x2 &&
           std::max(i.y1, i.y2) > l.systems[0].staves[1].y &&
           std::min(i.y1, i.y2) < l.systems[0].staves[0].y + 4;
  }));
}

/// A curve of a chord's, or none.
const CurveItem* curveOf(const Layout& l, NoteId id) {
  for (const CurveItem& c : l.curves) {
    if (c.note == id) return &c;
  }
  return nullptr;
}

void slidesOfOneNote() {
  const auto with = [](N n, const std::string& marks) {
    n.notations += "<articulations>" + marks + "</articulations>";
    return n;
  };
  const N e = note("E4", "2");
  struct Case {
    const char* mark;
    bool isAfter, goesUp;  // On the page, from the head.
  };
  for (const Case& x : {Case{"falloff", true, false}, Case{"doit", true, true},
                        Case{"plop", false, true}, Case{"scoop", false, false}}) {
    const std::string mark = std::string("<") + x.mark + "/>";
    N sharp = with(note("F#4", "2"), mark);
    sharp.afterType = "<accidental>sharp</accidental>";
    const Score s =
        score({e + sharp + chordNote(note("C5", "2")) + e});
    const auto l = layOut(s, plain());
    CHECK_EQ(faultOf(s, l, plain()), "");
    CHECK_EQ(l.curves.size(), 1u);
    const CurveItem* c = curveOf(l, 1);
    CHECK(c);
    if (!c) continue;
    // From the head at that side of the chord.
    const NoteBox& box = boxOf(l, x.goesUp ? 2 : 1);
    CHECK(std::abs(c->y1 - (box.y + box.height / 2)) < 0.01);
    CHECK_EQ(c->y4 < c->y1, x.goesUp);
    if (x.isAfter) {
      CHECK(c->x1 > box.x + box.width && c->x4 > c->x1);
      CHECK(c->x4 < boxOf(l, 3).x);
    } else {
      CHECK(c->x1 < glyphsOf(l, glyphs::accidentalSharp)[0].x && c->x4 < c->x1);
      CHECK(c->x4 > boxOf(l, 0).x + boxOf(l, 0).width);
    }
  }
  // Past the dots, and a doit past the flag.
  const auto dotted = [&](const std::string& mark) {
    N n = with(note("A4", "3", "quarter"), mark);
    n.afterType = "<dot/>";
    return layOut(score({n + note("A4", "1", "eighth")}), plain());
  };
  const auto l = dotted("<falloff/>");
  const auto dots = glyphsOf(l, glyphs::augmentationDot);
  CHECK(dots.size() == 1 && curveOf(l, 0) &&
        curveOf(l, 0)->x1 > dots[0].x + glyphs::augmentationDot.right);
  const auto flagged = layOut(
      score({with(note("F4", "1", "eighth"), "<doit/>") + e}), plain());
  const auto flags = glyphsOf(flagged, glyphs::flag8thUp);
  CHECK(flags.size() == 1 && curveOf(flagged, 0) &&
        curveOf(flagged, 0)->x1 > flags[0].x + glyphs::flag8thUp.right);
  // Just past the head of another voice that is put beside it.
  const auto beside = [&](N first, const std::string& others) {
    const auto v = layOut(score({inVoice(first, "1") + others}), plain());
    const NoteBox& box = boxOf(v, 1);
    CHECK(box.x > boxOf(v, 0).x + 1);
    double at = 1e9;
    for (const CurveItem& c : v.curves) at = std::min(at, c.x1);
    CHECK(at > box.x + box.width && at < box.x + box.width + 0.5);
    return v;
  };
  const auto below = [](const std::string& what, const std::string& voice) {
    return backup("1") + inVoice(note(what, "1", "eighth"), voice);
  };
  const N c5 = note("C5", "1", "eighth");
  beside(with(c5, "<falloff/>"), below("B4", "2"));
  beside(with(c5, "<doit/>"), below("B4", "2"));
  // Though it is a third that put it there.
  beside(with(c5, "<falloff/>"), below("G4", "2") + below("E4", "3"));
  // What rings goes on after it.
  N ringing = with(c5, "<falloff/>");
  ringing.notations += "<tied type=\"let-ring\"/>";
  const auto rings = beside(ringing, below("B4", "2"));
  CHECK_EQ(rings.curves.size(), 2u);
  if (rings.curves.size() == 2) {
    const auto& [a, b] = std::pair(rings.curves[0], rings.curves[1]);
    CHECK(std::min(a.x4, b.x4) <= std::max(a.x1, b.x1) + 0.01);
  }
  // On one string the other voice goes past the slide.
  Options tab;
  tab.attributes = clef("TAB", 5);
  N falling = with(fretted("E4", "1", "eighth", onString(2, 5)), "<falloff/>");
  falling.afterType = "<stem>up</stem>";
  N other = fretted("D4", "1", "eighth", onString(2, 3));
  other.afterType = "<stem>down</stem>";
  const auto t = layOut(score({inVoice(falling, "1") + backup("1") +
                               inVoice(other, "2")}, tab),
                        plain());
  CHECK(curveOf(t, 0) && curveOf(t, 0)->x4 < boxOf(t, 1).x);
  // Out of a grace note, but none into it.
  const auto grace = [&](const std::string& mark) {
    return layOut(score({with(note("A4", "", "eighth"), mark) + e}), plain());
  };
  CHECK(curveOf(grace("<falloff/>"), 0));
  CHECK(!curveOf(grace("<scoop/>"), 0));
}

void chordBrackets() {
  const std::string mark = "<non-arpeggiate type=\"bottom\"/>";
  const auto chord = [&](const std::string& c, const std::string& e,
                         const std::string& g) {
    N a = note("C4", "2"), b = chordNote(note("Eb4", "2")),
      d = chordNote(note("G4", "2"));
    a.notations = c;
    b.notations = e;
    b.afterType = "<accidental>flat</accidental>";
    d.notations = g;
    return score({note("C5", "2") + a + b + d});
  };
  const auto upright = [&](const Score& s) {
    const auto l = layOut(s, plain());
    CHECK_EQ(faultOf(s, l, plain()), "");
    std::vector<LineItem> out;
    const double flat = glyphsOf(l, glyphs::accidentalFlat)[0].x;
    const NoteBox& before = boxOf(l, 0);
    for (const LineItem& i : l.lines) {
      if (i.note == 1 && i.x1 == i.x2 && i.x1 < flat &&
          i.x1 > before.x + before.width) {
        out.push_back(i);
      }
    }
    return out;
  };
  // Over the notes that say so, or all.
  const auto two = upright(chord(mark, mark, ""));
  const auto all = upright(chord(mark, "", mark));
  const auto one = upright(chord(mark, "", ""));
  CHECK(two.size() == 1 && all.size() == 1 && one.size() == 1);
  if (two.size() == 1 && all.size() == 1 && one.size() == 1) {
    CHECK_EQ(two[0].y2 - two[0].y1, 2);
    CHECK_EQ(all[0].y2 - all[0].y1, 3);
    CHECK_EQ(one[0].y2 - one[0].y1, 3);
  }
  CHECK_EQ(upright(chord("", "", "")).size(), 0u);
  // On a tablature a note may have no string of its own.
  Options tab;
  tab.attributes = clef("TAB", 5);
  const auto t = layOut(
      score({marked("E3", mark) + chordNote(marked("G3", "")) +
             chordNote(marked("B4", mark + onString(1, 7)))}, tab),
      plain());
  const auto middleOf = [&](NoteId id) {
    return boxOf(t, id).y + boxOf(t, id).height / 2;
  };
  CHECK(middleOf(0) > middleOf(2) + 2);
  CHECK(std::any_of(t.lines.begin(), t.lines.end(), [&](const LineItem& i) {
    return i.note == 0 && i.x1 == i.x2 && i.x1 < boxOf(t, 0).x &&
           i.y1 < middleOf(2) && i.y2 > middleOf(0);
  }));
  // Rolled after all.
  CHECK_EQ(upright(chord(mark + "<arpeggiate/>", "", "")).size(), 0u);
}

void gaps() {
  const std::string gap =
      "<print><measure-layout><measure-distance>80</measure-distance>"
      "</measure-layout></print>";
  const auto with = [&](const std::string& third, const std::string& space) {
    std::vector<std::vector<std::string>> parts(2, measures(5));
    for (auto& p : parts) {
      p[0] = "<attributes>" + key(2) + clef("G", 2) + "</attributes>" + p[0];
      p[2] = space + third + p[2];
    }
    return scoreOfParts(parts);
  };
  const Score s = with("", gap);
  const Layout l = layOut(s, plain(0)), whole = layOut(with("", ""), plain(0));
  CHECK_EQ(faultOf(s, l, plain(0)), "");
  const auto& at = l.systems[0].measures;
  const double from = at[1].x + at[1].width, to = at[2].x;
  CHECK(to - from > 8 && to - from < 8.5);
  CHECK(std::abs(at[1].width - whole.systems[0].measures[1].width) < 1e-6);
  // Nothing in it, but the clef and the key once more after it.
  for (const LineItem& i : l.lines) {
    CHECK(std::max(i.x1, i.x2) <= from + 0.5 || std::min(i.x1, i.x2) >= to - 0.01);
  }
  CHECK_EQ(glyphCount(whole, glyphs::gClef), 2);
  const auto clefs = glyphsOf(l, glyphs::gClef);
  CHECK_EQ(clefs.size(), 4u);
  for (const GlyphItem& c : clefs) {
    CHECK((c.x < at[0].moments[0].x ||
           (c.x > to && c.x < at[2].moments[0].x)) &&
          c.scale == 1);
  }
  CHECK_EQ(glyphCount(l, glyphs::accidentalSharp), 8);
  CHECK_EQ(glyphCount(l, glyphs::timeSig4), 2);
  // A line joins the staves at both beginnings.
  const auto joins = [](const Layout& x, double left) {
    const auto& staves = x.systems[0].staves;
    return std::any_of(x.lines.begin(), x.lines.end(), [&](const LineItem& i) {
      return i.x1 == i.x2 && i.x1 >= left && i.x1 < left + 0.2 &&
             i.y1 <= staves[0].y + 0.01 && i.y2 >= staves[1].y + 3.99;
    });
  };
  CHECK(joins(l, l.systems[0].x));
  CHECK(joins(l, to));
  // In the space is where the music goes on.
  const ScoreTime there = l.timeAt((from + to) / 2, l.systems[0].y);
  CHECK(there.measure == 2 && there.at == 0);
  // The signs are held once more from there.
  CHECK_EQ(l.held.size(), 4u);
  CHECK(l.held[1].from >= to - 0.01 && l.held[1].from < to + 0.01);

  // What changes there is told once, after it.
  const std::string change = "<attributes>" + key(-3) +
                             "<time><beats>3</beats><beat-type>4</beat-type>"
                             "</time>" + clef("F", 4) + "</attributes>";
  const Score changed = with(change, gap);
  const Layout c = layOut(changed, plain(0));
  CHECK_EQ(faultOf(changed, c, plain(0)), "");
  for (const GlyphItem& i : glyphsOf(c, glyphs::accidentalNatural)) {
    CHECK(i.x > c.systems[0].measures[2].moments[0].x);
  }
  CHECK_EQ(glyphCount(c, glyphs::accidentalFlat), 6);
  CHECK_EQ(glyphCount(c, glyphs::timeSig3), 2);
  for (const GlyphItem& i : glyphsOf(c, glyphs::fClef)) {
    CHECK(i.scale == 1 && i.x > c.systems[0].measures[2].x);
  }
  CHECK(std::abs(c.systems[0].measures[1].width - at[1].width) < 1e-6);

  // A repeat from there starts after the signs.
  const Score repeated = with(
      "<barline location=\"left\"><repeat direction=\"forward\"/></barline>",
      gap);
  const Layout r = layOut(repeated, plain(0));
  CHECK_EQ(faultOf(repeated, r, plain(0)), "");
  const auto dots = glyphsOf(r, glyphs::repeatDot);
  CHECK(!dots.empty());
  for (const GlyphItem& d : dots) {
    CHECK(d.x > glyphsOf(r, glyphs::gClef).back().x + 2 &&
          d.x < r.systems[0].measures[2].moments[0].x);
  }

  // At the end of a system there is none, and every width has room for it.
  bool isApart = false, isBroken = false;
  for (double width = 24; width < 120; width += 2) {
    const Layout n = layOut(s, plain(width));
    CHECK_EQ(faultOf(s, n, plain(width)), "");
    for (const SystemBox& system : n.systems) {
      if (system.measures[0].measure == 2) isBroken = true;
      // Nor are the others squeezed for it.
      const auto inner = [](const MeasureBox& m) {
        return m.moments.back().x - m.moments[0].x;
      };
      CHECK(inner(system.measures[0]) >
            0.88 * inner(at[static_cast<size_t>(system.measures[0].measure)]));
      for (size_t m = 1; m < system.measures.size(); ++m) {
        const auto& before = system.measures[m - 1];
        const double space = system.measures[m].x - before.x - before.width;
        CHECK_EQ(space > 0.01, system.measures[m].measure == 2);
        if (space > 0.01) isApart = true;
      }
    }
  }
  CHECK(isApart && isBroken);

  // Not before the first measure, and it breaks a long rest.
  const std::string rest =
      "<note><rest measure=\"yes\"/><duration>4</duration></note>";
  const Score rests = score({gap + rest, rest, gap + rest, rest});
  const Layout p = layOut(rests, plain(0));
  CHECK_EQ(faultOf(rests, p, plain(0)), "");
  CHECK_EQ(p.systems[0].measures[0].x, p.systems[0].x);
  CHECK(p.systems[0].measures[2].x >
        p.systems[0].measures[1].x + p.systems[0].measures[1].width + 8);
  // The lines of a tablature break off too.
  Options tab;
  tab.attributes = clef("TAB", 5);
  auto frets = measures(3);
  frets[1] = gap + frets[1];
  const Layout t = layOut(score(frets, tab), plain(0));
  const auto& boxes = t.systems[0].measures;
  for (const LineItem& i : t.lines) {
    CHECK(std::max(i.x1, i.x2) <= boxes[0].x + boxes[0].width + 0.5 ||
          std::min(i.x1, i.x2) >= boxes[1].x - 0.01);
  }
}

void systems() {
  const Score s = score(measures(40));
  const auto wide = layOut(s, plain(100));
  const auto narrow = layOut(s, plain(50));
  CHECK(wide.systems.size() > 1);
  CHECK(narrow.systems.size() > wide.systems.size());
  // All but the last reach the edge.
  for (size_t i = 0; i + 1 < wide.systems.size(); ++i) {
    const auto& b = wide.systems[i];
    CHECK(std::abs(b.x + b.width - 100) < 0.05);
  }
  const auto endless = layOut(s, plain(0));
  CHECK_EQ(endless.systems.size(), 1u);
  CHECK(endless.width > 200);

  auto m = measures(6);
  m[2] = "<print new-system=\"yes\"/>" + m[2];
  auto o = plain();
  CHECK_EQ(layOut(score(m), o).systems.size(), 1u);
  o.fileBreaks = true;
  const auto broken = layOut(score(m), o);
  CHECK_EQ(broken.systems.size(), 2u);
  CHECK_EQ(broken.systems[1].measures[0].measure, 2);

  // The start of a repeat moves on with its measure, a repeat's end stays.
  m[1] += "<barline location=\"right\"><repeat direction=\"backward\"/>"
          "</barline>";
  m[2] = m[2] + "";
  m[2].insert(m[2].find("/>") + 2,
              "<barline location=\"left\"><repeat direction=\"forward\"/>"
              "</barline>");
  const auto repeats = layOut(score(m), o);
  const auto dots = glyphsOf(repeats, glyphs::repeatDot);
  CHECK_EQ(dots.size(), 4u);
  CHECK_EQ(std::count_if(dots.begin(), dots.end(),
                         [&](const GlyphItem& g) {
                           return g.y > repeats.systems[1].y;
                         }),
           2);

  // A tie over the break is drawn in both systems.
  auto t = measures(2);
  t[0] = tied(note("G4", "4", "half"), "start");
  t[1] = "<print new-system=\"yes\"/>" + tied(note("G4", "4", "half"), "stop");
  CHECK_EQ(layOut(score(t), o).curves.size(), 2u);

  // Into a second ending, only the end of a tie is drawn.
  const auto ending = [](const std::string& n, const std::string& inside) {
    return "<barline location=\"left\"><ending number=\"" + n +
           "\" type=\"start\"/></barline>" + inside +
           "<barline location=\"right\"><ending number=\"" + n +
           "\" type=\"stop\"/>" +
           (n == "1" ? "<repeat direction=\"backward\"/>" : "") + "</barline>";
  };
  const N half = note("G4", "4", "half");
  const auto e = layOut(
      score({tied(half, "start"), ending("1", tied(half, "stop")),
             ending("2", tied(half, "stop"))}),
      plain());
  CHECK_EQ(e.curves.size(), 2u);
  CHECK(e.curves[1].x1 > e.systems[0].measures[2].x);
}

void measureNumbers() {
  const auto numbers = [](const Layout& l) {
    std::vector<std::string> out;
    for (const TextItem& t : l.texts) {
      if (t.style == TextStyle::measureNumber) out.push_back(t.text);
    }
    std::sort(out.begin(), out.end());
    return out;
  };
  using Names = std::vector<std::string>;
  const std::string rest =
      "<note><rest measure=\"yes\"/><duration>4</duration></note>";
  const std::string notes = note("C6", "4", "half");
  const auto s = score(
      {notes, notes,
       "<barline location=\"left\"><ending number=\"1\" type=\"start\"/>"
       "</barline>" + notes,
       rest, rest, rest, notes});
  auto o = plain(0);
  CHECK(numbers(layOut(s, o)).empty());
  o.measureNumbers = MeasureNumbers::ofMeasures;
  const auto l = layOut(s, o);
  CHECK_EQ(faultOf(s, l, o), "");
  // Not of the measures within a long rest.
  CHECK(numbers(l) == Names({"2", "3", "4", "7"}));
  const TextItem* second = textOf(l, "2");
  const auto& measure = l.systems[0].measures[1];
  CHECK(second && std::abs(second->x - measure.x) < 1);
  CHECK(second && second->y < l.systems[0].staves[0].y);
  // Under the bracket of an ending.
  const TextItem* third = textOf(l, "3");
  const TextItem* ending = textOf(l, "1");
  if (!ending) ending = textOf(l, "1.");
  CHECK(third && ending && ending->y < third->y);

  o.width = 30;
  const auto wrapped = layOut(s, o);
  CHECK(wrapped.systems.size() > 1);
  CHECK(numbers(wrapped) == Names({"2", "3", "4", "7"}));
  o.measureNumbers = MeasureNumbers::none;
  CHECK(numbers(layOut(s, o)).empty());
}

void chordNames() {
  const auto name = [](const std::string& rest) {
    const std::string whole = note("C5", "8", "whole");
    const auto l = layOut(score({"<harmony><root><root-step>C</root-step></root>" +
                                 rest + "</harmony>" + whole}),
                          plain());
    for (const auto& t : l.texts) {
      if (t.style == TextStyle::harmony) return t.text;
    }
    return std::string();
  };
  const auto degree = [](const char* value, const char* alter, const char* type,
                         const char* more = "") {
    return std::string("<degree") + more + "><degree-value>" + value +
           "</degree-value><degree-alter>" + alter +
           "</degree-alter><degree-type>" + type + "</degree-type></degree>";
  };
  const auto kind = [](const char* attributes, const char* value) {
    return std::string("<kind ") + attributes + ">" + value + "</kind>";
  };
  CHECK_EQ(name(kind("", "minor-seventh")), "Cm7");
  // The signs come before the text.
  const char* seven = "text='7' use-symbols='yes'";
  CHECK_EQ(name(kind(seven, "minor-seventh")), "C\u22127");
  CHECK_EQ(name(kind(seven, "major-seventh")), "C\u25b37");
  CHECK_EQ(name(kind(seven, "half-diminished")), "C\u00f87");
  CHECK_EQ(name(kind(seven, "dominant")), "C7");
  CHECK_EQ(name(kind("use-symbols='yes'", "major-ninth")), "C\u25b39");
  // Unless it has them.
  CHECK_EQ(name(kind("text='-7b5' use-symbols='yes'", "half-diminished")),
           "C-7b5");
  CHECK_EQ(name(kind("text='^7' use-symbols='yes'", "major-minor")),
           "C\u2212\u25b37");
  CHECK_EQ(name(kind("text='o7'", "diminished-seventh")), "Co7");
  // Texts that say less than there is, or the degrees again.
  CHECK_EQ(name(kind("text='4'", "suspended-fourth")), "Csus4");
  CHECK_EQ(name(kind("text='7sus'", "suspended-fourth") + degree("7", "0", "add")),
           "C7sus");
  CHECK_EQ(name(kind("text='7sus4'", "suspended-fourth") +
                degree("7", "-1", "add")),
           "C7sus4");
  CHECK_EQ(name(kind("text='m7sus4'", "suspended-fourth") +
                degree("7", "-1", "add")),
           "Cm7sus4");
  CHECK_EQ(name(kind("", "suspended-fourth") + degree("7", "0", "add")),
           "C7sus4");
  CHECK_EQ(name(kind("text='add9'", "major") + degree("9", "0", "add")),
           "Cadd9");
  CHECK_EQ(name(kind("text='7'", "dominant") + degree("9", "-1", "add")),
           "C7(b9)");
  CHECK_EQ(name(kind("text='9'", "dominant") + degree("9", "-1", "add")),
           "C7(b9)");
  CHECK_EQ(name(kind("text='13'", "dominant-13th") + degree("3", "0", "subtract")),
           "C13(omit3)");
  // Or more than the kind.
  CHECK_EQ(name(kind("text='7alt'", "dominant")), "C7alt");
  CHECK_EQ(name(kind("text='6/9'", "major-sixth")), "C6/9");
  CHECK_EQ(name(kind("text='7'", "minor-seventh")), "Cm7");
  CHECK_EQ(name(kind("text='m7-5'", "other")), "Cm7-5");
  CHECK_EQ(name(kind("text='7b9'", "dominant") +
                degree("9", "-1", "add", " print-object='no'")),
           "C7b9");
  CHECK_EQ(name(kind("", "dominant") + degree("9", "-1", "add") +
                degree("5", "1", "alter") + degree("3", "0", "subtract")),
           "C7(b9,#5,omit3)");
  CHECK_EQ(name(kind("text='N.C.'", "none")), "N.C.");
}

/// A signature has seven signs at most. What more a key has is at the notes.
void farKeys() {
  const auto l = layOut(
      parsed("<score-partwise><part-list><score-part id='P'><part-name/>"
             "</score-part></part-list><part id='P'><measure><attributes>"
             "<divisions>1</divisions><key><fifths>8</fifths></key></attributes>"
             "<note><pitch><step>F</step><alter>2</alter><octave>4</octave>"
             "</pitch><duration>1</duration></note>"
             "<note><pitch><step>G</step><alter>1</alter><octave>4</octave>"
             "</pitch><duration>1</duration></note></measure></part>"
             "</score-partwise>"),
      plain());
  CHECK_EQ(glyphCount(l, glyphs::accidentalSharp), 7);
  CHECK_EQ(glyphCount(l, glyphs::accidentalDoubleSharp), 1);
}

void signatures() {
  Options o;
  o.attributes = key(-2);
  auto m = measures(3);
  m[1] = "<attributes>" + key(3) + "<time><beats>3</beats><beat-type>4"
         "</beat-type></time></attributes>" + note("G4", "2") +
         note("G4", "2") + note("G4", "2");
  m[2] = note("G4", "2") + note("G4", "2") + note("G4", "2");
  const auto l = layOut(score(m, o), plain());
  CHECK_EQ(glyphCount(l, glyphs::accidentalFlat), 2);
  CHECK_EQ(glyphCount(l, glyphs::accidentalSharp), 3);
  CHECK_EQ(glyphCount(l, glyphs::timeSig4), 2);
  CHECK_EQ(glyphCount(l, glyphs::timeSig3), 1);
  // B flat on the middle line, E flat in the top space.
  const auto flats = glyphsOf(l, glyphs::accidentalFlat);
  CHECK_EQ(flats[0].y - l.systems[0].y, 2.0);
  CHECK_EQ(flats[1].y - l.systems[0].y, 0.5);

  // Drums have none, nor room for them.
  o.attributes = clef("percussion", 0);
  const auto hits = std::vector<std::string>{note("xC5", "2")};
  const auto drums = layOut(score(hits, o), plain());
  o.attributes = key(5) + clef("percussion", 0);
  const auto keyed = layOut(score(hits, o), plain());
  CHECK_EQ(glyphCount(keyed, glyphs::accidentalSharp), 0);
  CHECK_EQ(boxOf(keyed, 0).x, boxOf(drums, 0).x);

  // On a tenor staff the third sharp stays on it.
  o.attributes = key(7) + clef("C", 4);
  const auto tenor = layOut(score(measures(1), o), plain());
  std::string steps;
  for (const GlyphItem& g : glyphsOf(tenor, glyphs::accidentalSharp)) {
    steps += std::to_string(std::lround((g.y - tenor.systems[0].y) * 2)) + " ";
  }
  CHECK_EQ(steps.substr(0, 14), "6 2 5 1 4 0 3 ");

  // Hidden ones still count, but are not drawn.
  o = {};
  o.time = "<time print-object=\"no\"><beats>2</beats><beat-type>4</beat-type>"
           "</time><clef print-object=\"no\"><sign>F</sign><line>4</line>"
           "</clef>";
  o.attributes = "<key print-object=\"no\"><fifths>1</fifths></key>";
  const auto hidden =
      layOut(score({note("F#3", "2") + note("A3", "2")}, o), plain());
  CHECK_EQ(hidden.glyphs.size(), 2u);
  CHECK_EQ(stepOf(hidden, 1), 0);

  // A part that ends before the others keeps its key.
  const std::string rest = note("", "8", "whole");
  const std::string head = "<attributes><divisions>2</divisions>" + key(2) +
                           "</attributes>";
  const auto shorter = layOut(parsed(
      "<score-partwise><part-list><score-part id=\"P1\"><part-name/>"
      "</score-part><score-part id=\"P2\"><part-name/></score-part>"
      "</part-list><part id=\"P1\"><measure number=\"1\">" + head + rest +
      "</measure><measure number=\"2\">" + rest +
      "</measure></part><part id=\"P2\"><measure number=\"1\">" + head + rest +
      "</measure></part></score-partwise>"));
  CHECK_EQ(glyphCount(shorter, glyphs::accidentalNatural), 0);
}

void lyrics() {
  const auto syllable = [](const std::string& text, const std::string& how,
                           bool extend = false) {
    N n = note("G4", "2");
    std::string x = n;
    x.insert(x.rfind("</note>"),
             "<lyric><syllabic>" + how + "</syllabic><text>" + text +
                 "</text>" + (extend ? "<extend/>" : "") + "</lyric>");
    return x;
  };
  auto l = layOut(score({syllable("La", "begin") + syllable("la", "end"),
                         syllable("oh", "single", true) + note("G4", "2"),
                         note("", "4", "half"), note("G4", "4", "half")}),
                  plain());
  const TextItem* a = textOf(l, "La");
  const TextItem* b = textOf(l, "la");
  CHECK(a && b);
  CHECK_EQ(a->y, b->y);
  CHECK(a->y - 0.5 > l.systems[0].y + 4);
  CHECK(a->x + a->width < b->x);
  // A hyphen, and a line to the last note before the rest.
  std::vector<LineItem> under;
  for (const LineItem& i : l.lines) {
    if (i.note != kNoNote && i.y1 == i.y2 && i.y1 > l.systems[0].y + 4.5) {
      under.push_back(i);
    }
  }
  CHECK_EQ(under.size(), 2u);
  CHECK(under[0].x1 > a->x + a->width && under[0].x2 < b->x);
  CHECK(under[1].x2 > boxOf(l, 3).x && under[1].x2 < boxOf(l, 4).x);

  // Two voices with a syllable each at one time do not push anything away.
  l = layOut(score({syllable("la", "single") + backup("2") +
                    syllable("ah", "single") + syllable("oh", "single")}),
             plain(0));
  CHECK(l.width < 30);

  // A word that is never finished gets no hyphens.
  l = layOut(score({syllable("La", "begin") + note("G4", "2"),
                    note("", "4", "half"), note("", "4", "half")}),
             plain());
  CHECK(std::none_of(l.lines.begin(), l.lines.end(), [&](const LineItem& i) {
    return i.note != kNoNote && i.y1 == i.y2;
  }));

  // Two of one label are two lines.
  N twice = note("G4", "4", "half");
  twice.lyric = "one</text></lyric><lyric><text>two";
  l = layOut(score({twice}), plain());
  CHECK(textOf(l, "two")->y > textOf(l, "one")->y + 2);

  // Words longer than the notes need push them apart.
  l = layOut(score({syllable("Wunderschoenen", "single") +
                    syllable("Monatsnamen", "single")}),
             plain(0));
  a = textOf(l, "Wunderschoenen");
  b = textOf(l, "Monatsnamen");
  CHECK(a->x + a->width < b->x);
}

/// Degree and alteration: "1-" to "7+".
LayoutOptions sung(double width = 0) {
  LayoutOptions o = plain(width);
  for (int degree = 1; degree <= 7; ++degree) {
    for (const char* alter : {"--", "-", "", "+", "++"}) {
      o.solfege.push_back(std::to_string(degree) + alter);
    }
  }
  return o;
}

/// The syllables, from the left, each with a letter for its line.
std::string solfegeOf(const Layout& l) {
  std::vector<TextItem> found;
  std::set<double> lines;
  for (const TextItem& t : l.texts) {
    if (t.style != TextStyle::solfege) continue;
    found.push_back(t);
    lines.insert(t.y);
  }
  std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) {
    return a.x + a.width / 2 < b.x + b.width / 2 - 0.01;
  });
  std::string out;
  for (const TextItem& t : found) {
    out += (out.empty() ? "" : " ") + t.text;
    if (lines.size() > 1) {
      out += static_cast<char>(
          'a' + std::distance(lines.begin(), lines.find(t.y)));
    }
  }
  return out;
}

void solfege() {
  const auto of = [](const std::string& attributes,
                     const std::vector<std::string>& measures) {
    Options o;
    o.attributes = attributes;
    return solfegeOf(layOut(score(measures, o), sung()));
  };
  const auto two = [](const std::string& a, const std::string& b) {
    return note(a, "2") + note(b, "2");
  };
  CHECK_EQ(of("", {two("C4", "D4"), two("E4", "F4"), two("G4", "A4"),
                   two("B4", "C#5")}),
           "1 2 3 4 5 6 7 1+");
  // Against the key: F sharp is as it should be in D, and F is lowered.
  CHECK_EQ(of(key(2), {two("D4", "F#4"), two("F4", "B4")}), "1 3 3- 6");
  CHECK_EQ(of(key(-3), {two("Eb4", "Bb4"), two("B4", "C4")}), "1 5 5+ 6");
  CHECK_EQ(of(key(7), {two("C#4", "B#4")}), "1 7");
  CHECK_EQ(of(key(-7), {two("Cb4", "Bbb4")}), "1 7-");
  CHECK_EQ(of("", {two("F##4", "C4"),
                   "<attributes>" + key(1) + "</attributes>" + two("C4", "G4")}),
           "4++ 1 4 1");

  // Not what is tied to, rests, graces, cues, hidden notes.
  N hidden = note("C4", "2");
  hidden.attributes = "print-object=\"no\"";
  std::string cue = note("C4", "2");
  cue.insert(cue.find("<pitch>"), "<cue/>");
  CHECK_EQ(of("", {tied(note("C4", "2"), "start") + tied(note("C4", "2"), "stop"),
                   note("E4", "") + note("D4", "2") + note("", "2"),
                   hidden + cue}),
           "1 2");
  // Of a chord, the highest that is struck.
  CHECK_EQ(of("", {note("C4", "2") + chordNote(note("G4", "2")) +
                       chordNote(note("E4", "2")) +
                       tied(note("G4", "2"), "stop") +
                       chordNote(note("E4", "2"))}),
           "5 3");
  // Each voice has its line, in the order of their numbers.
  CHECK_EQ(of("", {inVoice(note("C4", "2"), "2") + inVoice(note("D4", "2"), "2") +
                       backup("4") + inVoice(note("G4", "2"), "1") +
                       inVoice(note("A4", "2"), "1")}),
           "1b 5a 2b 6a");
  // None for percussion, tablature and keys without a tonic.
  CHECK_EQ(of("<clef><sign>percussion</sign></clef>", {two("C4", "D4")}), "");
  CHECK_EQ(of("<clef><sign>TAB</sign></clef>", {two("C4", "D4")}), "");
  CHECK_EQ(of("<key><key-step>B</key-step><key-alter>-1</key-alter></key>",
              {two("C4", "D4")}),
           "");
  // Nor for a quarter tone.
  std::string between = note("B4", "2");
  between.replace(between.find("<octave>"), 0, "<alter>-0.5</alter>");
  CHECK_EQ(of("", {between + note("C5", "2")}), "1");

  // Each staff and part by its own key.
  const auto on = [](int staff, const std::string& what) {
    return inVoice(note(what, "4", "half"), std::to_string(staff), staff);
  };
  const std::string staves = on(1, "C4") + backup("4") + on(2, "D4");
  CHECK_EQ(of("<key number=\"1\"><fifths>0</fifths></key>"
              "<key number=\"2\"><fifths>2</fifths></key><staves>2</staves>",
              {staves}),
           "1a 1b");
  const std::string c = note("C4", "4", "half"), d = note("D4", "4", "half");
  const auto parts = [](const std::string& a, const std::string& b) {
    return solfegeOf(layOut(scoreOfParts({{a}, {b}}), sung()));
  };
  CHECK_EQ(parts(attributes(key(0)) + c, attributes(key(2)) + d), "1a 1b");
  // One without names leaves the others theirs.
  CHECK_EQ(of("<staves>2</staves><clef number=\"2\"><sign>percussion</sign>"
              "</clef>",
              {staves}),
           "1");
  CHECK_EQ(parts(attributes("<clef><sign>percussion</sign></clef>") + c, d),
           "2");
  CHECK_EQ(parts(attributes("<key><key-step>B</key-step><key-alter>-1"
                            "</key-alter></key>") + c, d),
           "2");

  // Under the lyrics, whose lines go on as they are.
  N held = note("G4", "2");
  held.lyric = "ah</text><extend/><text>";
  const Score s = score({held + note("G4", "2")});
  const auto l = layOut(s, sung());
  const TextItem* lyric = textOf(l, "ah");
  const TextItem* below = textOf(l, "5");
  CHECK(lyric && below);
  CHECK(below->y > lyric->y + 2);
  CHECK(lyric->style == TextStyle::lyric);
  CHECK(std::any_of(l.lines.begin(), l.lines.end(), [&](const LineItem& i) {
    return i.y1 == lyric->y && i.x2 > boxOf(l, 1).x;
  }));
  CHECK_EQ(textOf(layOut(s, plain()), "5"), nullptr);
  CHECK_EQ(solfegeOf(l), "5 5");

  // Larger, both.
  auto o = sung();
  o.lyricScale = 1.5;
  const auto large = layOut(s, o);
  CHECK_EQ(textOf(large, "ah")->size, lyric->size * 1.5);
  CHECK_EQ(textOf(large, "5")->size, below->size * 1.5);
  CHECK(textOf(large, "ah")->width > lyric->width * 1.4);
  CHECK(textOf(large, "5")->y - textOf(large, "ah")->y >
        (below->y - lyric->y) * 1.4);
}

void marks() {
  // The space of the staff is kept free, and so are the marks of each other.
  const auto l = layOut(
      score({"<direction><direction-type><rehearsal>A</rehearsal>"
             "</direction-type></direction><direction><direction-type>"
             "<metronome><beat-unit>quarter</beat-unit><per-minute>96"
             "</per-minute></metronome></direction-type></direction>" +
             marked(note("F5", "2"), "<fermata/><articulations><accent/>"
                                     "</articulations>") +
             note("C4", "2")}),
      plain());
  const TextItem* tempo = textOf(l, "= 96");
  const TextItem* rehearsal = textOf(l, "A");
  CHECK(tempo && rehearsal);
  const double accent = glyphsOf(l, glyphs::articAccentAbove).at(0).y;
  const double fermata = glyphsOf(l, glyphs::fermataAbove).at(0).y;
  CHECK(rehearsal->y < tempo->y - 1.5);
  CHECK(tempo->y < fermata);
  CHECK(fermata < accent);
  CHECK(accent < l.systems[0].y);
  CHECK(l.systems[0].top < rehearsal->y);
  CHECK(l.systems[0].top >= -0.01);
}

void spans() {
  const auto direction = [](const std::string& what, int offset = 0) {
    return "<direction><direction-type>" + what + "</direction-type>" +
           (offset ? "<offset>" + std::to_string(offset) + "</offset>" : "") +
           "</direction>";
  };
  const std::string half = note("G4", "4", "half");
  const auto hairpin = [](const Layout& l) {
    std::vector<LineItem> out;
    for (const LineItem& i : l.lines) {
      if (i.y1 != i.y2 && i.x1 != i.x2) out.push_back(i);
    }
    return out;
  };
  // Under one note, up to the bar line, whether it stops before or after it.
  const std::string open = direction("<wedge type=\"crescendo\"/>");
  const std::string stop = direction("<wedge type=\"stop\"/>");
  for (const auto& m : {std::vector<std::string>{open + half + stop, half},
                        std::vector<std::string>{open + half, stop + half}}) {
    const auto l = layOut(score(m), plain());
    CHECK_EQ(hairpin(l).size(), 2u);
    CHECK_EQ(hairpin(l)[0].x2, l.systems[0].measures[1].x);
  }
  auto o = plain();
  o.fileBreaks = true;
  CHECK_EQ(hairpin(layOut(score({open + half, "<print new-system=\"yes\"/>" +
                                                  stop + half}),
                          o))
               .size(),
           2u);

  // An octave line goes on after its sign.
  const auto up = layOut(
      score({direction("<octave-shift type=\"down\"/>") + half +
             direction("<octave-shift type=\"stop\"/>") + half}),
      plain());
  const double sign = glyphsOf(up, glyphs::ottavaAlta).at(0).x;
  CHECK_EQ(std::count_if(up.lines.begin(), up.lines.end(),
                         [&](const LineItem& i) {
                           return i.dash > 0 && i.x1 > sign && i.x2 > i.x1;
                         }),
           1);

  // The stop may be written on the other staff.
  const auto on = [](int staff, const std::string& what) {
    return "<direction><direction-type>" + what + "</direction-type><staff>" +
           std::to_string(staff) + "</staff></direction>";
  };
  Options two;
  two.attributes = "<staves>2</staves>";
  const auto across = [&](const std::string& start, const std::string& end) {
    const std::string low =
        backup("4") + inVoice(note("G4", "4", "half"), "5", 2);
    return layOut(
        score({on(1, start) + inVoice(note("G4", "4", "half"), "1", 1) + low,
               on(2, end) + inVoice(note("G4", "4", "half"), "1", 1) + low},
              two),
        plain());
  };
  CHECK_EQ(hairpin(across("<wedge type=\"crescendo\"/>",
                          "<wedge type=\"stop\"/>"))
               .size(),
           2u);
  const auto eighth = across("<octave-shift type=\"down\"/>",
                             "<octave-shift type=\"stop\"/>");
  CHECK_EQ(stepOf(eighth, 0), stepOf(eighth, 2) + 7);

  // Between the notes by their time, or by their offset.
  const std::string words = "<words>here</words>";
  const auto l =
      layOut(score({direction(words, 2) + half, direction("<words>there</words>") +
                                                    half}),
             plain());
  const auto& m = l.systems[0].measures;
  CHECK(textOf(l, "here")->x > boxOf(l, 0).x + 1.5);
  CHECK(textOf(l, "here")->x < m[1].x);
  const auto before = layOut(
      score({half + direction("<words>back</words>", -4)}), plain());
  CHECK(std::abs(textOf(before, "back")->x - boxOf(before, 0).x) < 0.1);
}

void parts() {
  const std::string two =
      "<score-partwise><part-list><score-part id=\"P1\"><part-name>Alto"
      "</part-name></score-part><score-part id=\"P2\"><part-name>Bass"
      "</part-name></score-part></part-list><part id=\"P1\"><measure "
      "number=\"1\"><attributes><divisions>2</divisions></attributes>" +
      std::string(note("C5", "8", "whole")) +
      "</measure></part><part id=\"P2\"><measure number=\"1\"><attributes>"
      "<divisions>2</divisions></attributes>" +
      std::string(note("C4", "8", "whole")) +
      "</measure></part></score-partwise>";
  const Score s = parsed(two);
  auto l = layOut(s);
  CHECK_EQ(l.systems[0].staves.size(), 2u);
  CHECK(textOf(l, "Alto") && textOf(l, "Bass"));
  CHECK_EQ(glyphCount(l, glyphs::bracketTop), 1);
  LayoutOptions o;
  o.parts = {false, true};
  l = layOut(s, o);
  CHECK_EQ(l.systems[0].staves.size(), 1u);
  CHECK_EQ(l.systems[0].staves[0].part, 1);
  CHECK_EQ(l.notes.size(), 1u);
  CHECK_EQ(glyphCount(l, glyphs::bracketTop), 0);
  o.parts = {false, false};
  CHECK(layOut(s, o).systems.empty());

  // The notes of a hidden part have no say in where a time is, not even where
  // the part that is shown has none.
  const std::string whole = note("C5", "8", "whole");
  std::string quarters;
  for (int i = 0; i < 4; ++i) quarters += note("C5", "2");
  const std::string start = "<attributes><divisions>2</divisions></attributes>";
  const Score busy = parsed(
      "<score-partwise><part-list><score-part id='P'><part-name/></score-part>"
      "<score-part id='Q'><part-name/></score-part></part-list><part id='P'>"
      "<measure>" + start + whole + "</measure><measure/><measure>" + whole +
      "</measure></part><part id='Q'><measure>" + start + quarters +
      "</measure><measure>" + quarters + "</measure><measure>" + quarters +
      "</measure></part></score-partwise>");
  o.parts = {true, false};
  l = layOut(busy, o);
  double last = 0;
  for (int m = 0; m < 3; ++m) {
    for (int k = 0; k < 4; ++k) {
      const auto at = l.placeOf(m, k * 0.25);
      CHECK_EQ(at.system, 0);
      CHECK(at.x > last);
      last = at.x;
    }
  }

  // Where one name is too long, all are short.
  std::string names = two;
  const auto put = [&](const std::string& from, const std::string& to) {
    names.replace(names.find(from), from.size(), to);
  };
  put("Alto</part-name>", "Alto</part-name><part-abbreviation>A"
                          "</part-abbreviation>");
  put("Bass</part-name>", "Bass of the second choir</part-name>"
                          "<part-abbreviation>B</part-abbreviation>");
  l = layOut(parsed(names), LayoutOptions{});
  CHECK(textOf(l, "A") && textOf(l, "B") && !textOf(l, "Alto"));

  // The lines of a name end together, around the middle of the staff. It is as
  // wide as the widest, which may be all a line has room for.
  names = two;
  put("Alto</part-name>", "Alto\n (second one) </part-name>"
                          "<part-abbreviation>A</part-abbreviation>");
  l = layOut(parsed(names), LayoutOptions{});
  const auto *upper = textOf(l, "Alto"), *lower = textOf(l, "(second one)"),
             *single = textOf(l, "Bass");
  CHECK(upper && lower && single);
  if (upper && lower && single) {
    const auto isNear = [](double a, double b) { return std::abs(a - b) < 1e-6; };
    CHECK(isNear(upper->x + upper->width, lower->x + lower->width));
    CHECK(isNear(single->x + single->width, lower->x + lower->width));
    CHECK(isNear(lower->y - upper->y, 1.2 * upper->size));
    const auto& staves = l.systems[0].staves;
    CHECK(isNear((upper->y + lower->y) / 2 - staves[0].y,
                 single->y - staves[1].y));
  }
}

/// Signs for the whole score that the first part does not have.
void fromOtherParts() {
  const std::string half = note("G4", "4", "half");
  const auto sign = [](const std::string& what, const std::string& sound = "") {
    return "<direction><direction-type>" + what + "</direction-type>" + sound +
           "</direction>";
  };
  const std::string mark = sign("<rehearsal>A</rehearsal>");
  const std::string lento =
      sign("<words>Lento</words>", "<sound tempo=\"50\"/>");
  const std::string back =
      "<barline location=\"right\"><bar-style>light-heavy</bar-style>"
      "<repeat direction=\"backward\"/></barline>";
  const std::string line =
      "<barline location=\"right\"><bar-style>light-heavy</bar-style>"
      "</barline>";
  const auto l = layOut(scoreOfParts({{half, mark + half + line},
                                      {lento + half, mark + half + back},
                                      {lento + half, half + line}}),
                        plain());
  const auto times = [&](const std::string& text) {
    return std::count_if(l.texts.begin(), l.texts.end(),
                         [&](const TextItem& t) { return t.text == text; });
  };
  CHECK_EQ(times("A"), 1);
  // As a tempo above all, and where the third part has it, as words.
  CHECK_EQ(times("Lento"), 2);
  CHECK(textOf(l, "Lento")->y < l.systems[0].staves[0].y);
  // Dots on each staff, though the last part has none written.
  CHECK_EQ(glyphCount(l, glyphs::repeatDot), 6);
}

/// Notes with something more in them.
std::string with(N n, const std::string& more) {
  std::string x = n;
  return x.insert(x.rfind("</note>"), more);
}

/// Signs of a kind that few programs write, or write in a way of their own.
void asWritten() {
  const std::string half = note("G4", "4", "half");
  const auto direction = [](const std::string& what,
                            const std::string& sound = "") {
    return "<direction><direction-type>" + what + "</direction-type>" + sound +
           "</direction>";
  };
  const auto broken = [](const std::vector<std::string>& m) {
    auto o = plain();
    o.fileBreaks = true;
    return layOut(score(m), o);
  };
  const std::string next = "<print new-system=\"yes\"/>";

  // The line of a syllable ends where the file says, with that note.
  const auto lyric = [](const std::string& text, const std::string& extend,
                        const std::string& number = "1") {
    return "<lyric number=\"" + number + "\">" +
           (text.empty() ? "" : "<text>" + text + "</text>") +
           (extend.empty() ? "" : "<extend type=\"" + extend + "\"/>") +
           "</lyric>";
  };
  auto l = layOut(score({with(note("G4", "1"), lyric("ah", "start")) +
                         with(note("G4", "1"), lyric("", "stop")) +
                         note("G4", "2")}),
                  plain());
  std::vector<LineItem> held;
  for (const LineItem& i : l.lines) {
    if (i.note != kNoNote && i.y1 == i.y2) held.push_back(i);
  }
  CHECK_EQ(held.size(), 1u);
  CHECK(held.at(0).x2 > boxOf(l, 1).x && held.at(0).x2 < boxOf(l, 2).x);

  // Else it goes on to the next syllable of the verse, whatever the others
  // sing in between: `heldTo` is the last note it is under.
  const auto heldTo = [&](const std::vector<std::string>& measures,
                          LayoutOptions o) {
    const auto l = layOut(score(measures), o);
    double end = 0;
    for (const LineItem& i : l.lines) {
      if (i.note == 0 && i.y1 == i.y2) end = std::max(end, i.x2);
    }
    int last = 0;
    for (int id = 0; id < 2 * static_cast<int>(measures.size()); ++id) {
      if (boxOf(l, id).x < end) last = id;
    }
    return last;
  };
  const auto verses = [&](const std::string& numbers) {
    std::string all;
    for (const char v : numbers) {
      all += lyric("la", "", std::string(1, v));
    }
    return with(note("G4", "2"), all);
  };
  const std::string first =
      with(note("G4", "2"), lyric("ah", "start") + lyric("oh", "", "2"));
  const std::string bare = note("G4", "2");
  CHECK_EQ(heldTo({first + verses("2"), verses("2") + verses("12")}, plain()), 2);
  // One that the verse is not heard after ends where the others go on.
  CHECK_EQ(heldTo({first + bare, verses("2") + bare}, plain()), 1);
  CHECK_EQ(heldTo({first + bare, bare + bare}, plain()), 3);
  // Nor is it held in a measure that is only for the others.
  CHECK_EQ(heldTo({first + bare, verses("2") + bare, verses("1") + bare},
                  plain()),
           1);
  // The file knows better.
  CHECK_EQ(heldTo({first + bare, verses("2") + bare,
                   with(note("G4", "2"), lyric("", "stop")) + bare},
                  plain()),
           4);
  // What the notes are called is not sung.
  const auto degrees = sung();
  CHECK_EQ(heldTo({with(note("G4", "2"), lyric("ah", "start")) + bare,
                   bare + bare},
                  degrees),
           3);

  // Verses by number, and a line for each of two voices.
  l = layOut(score({with(note("G4", "2"), lyric("both", "", "2")) +
                    with(note("G4", "2"),
                         lyric("two", "", "2") + lyric("one", "", "1"))}),
             plain());
  CHECK(textOf(l, "one")->y < textOf(l, "two")->y);
  CHECK_EQ(textOf(l, "both")->y, textOf(l, "two")->y);
  const auto voices = [&](const std::string& a, const std::string& b) {
    return score({inVoice(note("C5", "4", "half"), "1"),
                  with(inVoice(note("C5", "4", "half"), "1"), lyric(a, "")) +
                      backup("4") +
                      with(inVoice(note("E4", "4", "half"), "2"), lyric(b, ""))});
  };
  l = layOut(voices("up", "low"), plain());
  CHECK(textOf(l, "low")->y > textOf(l, "up")->y + 1);
  // It goes by what is drawn, and each is asked for once.
  auto replaced = plain();
  int asked = 0;
  replaced.lyricText = [&](NoteId, int, std::string_view text) {
    ++asked;
    return std::optional<std::string>(text == "up" ? "la" : "lo");
  };
  l = layOut(voices("up", "same"), replaced);
  CHECK(textOf(l, "lo")->y > textOf(l, "la")->y + 1);
  CHECK_EQ(asked, 2);
  replaced.lyricText = [](NoteId note, int, std::string_view) {
    return std::optional<std::string>(note == 1 ? "la" : "lo");
  };
  l = layOut(voices("same", "same"), replaced);
  CHECK(textOf(l, "lo")->y > textOf(l, "la")->y + 1);
  // One that is not drawn keeps the others where they are.
  replaced.lyricText = [](NoteId note, int, std::string_view text) {
    return note == 2 ? std::optional<std::string>("")
                     : std::optional<std::string>(text);
  };
  const auto two = [&](const std::string& voice) {
    return with(inVoice(note("C5", "2"), voice), lyric("la", "")) +
           with(inVoice(note("C5", "2"), voice), lyric("lo", ""));
  };
  l = layOut(score({two("1") + backup("4") + two("2")}), replaced);
  double lowest = 0;
  for (const TextItem& t : l.texts) lowest = std::max(lowest, t.y);
  CHECK_EQ(lowest, textOf(l, "la")->y);
  auto endless = plain();
  endless.title = true;
  endless.titleSize = std::numeric_limits<double>::infinity();
  l = layOut(parsed("<score-partwise><work><work-title>T</work-title></work>"
                    "<part-list><score-part id=\"P1\"/></part-list>"
                    "<part id=\"P1\"><measure>" + half +
                    "</measure></part></score-partwise>"),
             endless);
  CHECK(textOf(l, "T") && std::isfinite(l.height));

  // Words in pieces are one text, a tempo is one line, and lines stay lines.
  l = layOut(score({direction("<words>molto</words><words> dolce</words>") + half,
                    direction("<words>one\ntwo</words>") + half}),
             plain());
  CHECK(textOf(l, "molto dolce"));
  CHECK(textOf(l, "two")->y > textOf(l, "one")->y + 1);
  CHECK_EQ(textOf(l, "two")->x, textOf(l, "one")->x);
  l = layOut(
      score({direction("<words>Lento</words></direction-type><direction-type>"
                       "<metronome parentheses=\"yes\"><beat-unit>64th</beat-unit>"
                       "<per-minute>60</per-minute></metronome>") +
             half}),
      plain());
  CHECK_EQ(textOf(l, "Lento")->y, textOf(l, "= 60)")->y);
  CHECK(textOf(l, "Lento")->x < textOf(l, "(")->x);
  CHECK_EQ(glyphCount(l, glyphs::metNote64thUp), 1);
  l = layOut(score({direction("<metronome><beat-unit>quarter</beat-unit>"
                              "<beat-unit>half</beat-unit><beat-unit-dot/>"
                              "</metronome>") +
                    half}),
             plain());
  CHECK_EQ(glyphCount(l, glyphs::metNoteQuarterUp), 1);
  CHECK_EQ(glyphCount(l, glyphs::metNoteHalfUp), 1);
  CHECK_EQ(glyphCount(l, glyphs::metAugmentationDot), 1);

  // An octave line that starts again ends there, and one without an end shows.
  const std::string up = "<octave-shift type=\"down\"/>";
  const std::string stop = "<octave-shift type=\"stop\"/>";
  l = layOut(score({direction(up) + half, direction(up) + direction(stop) + half,
                    direction(stop) + half}),
             plain());
  CHECK_EQ(glyphCount(l, glyphs::ottavaAlta), 2);
  CHECK_EQ(stepOf(l, 1), stepOf(l, 0));
  CHECK_EQ(stepOf(l, 2), stepOf(l, 0) - 7);
  l = layOut(score({half, direction(up) + half}), plain());
  CHECK_EQ(glyphCount(l, glyphs::ottavaAlta), 1);

  // Tuplets: the number of the inner one, and a bracket alone.
  const auto tuplet = [&](const std::string& attributes) {
    const std::string third = "<time-modification><actual-notes>9</actual-notes>"
                              "<normal-notes>4</normal-notes></time-modification>";
    return layOut(
        score({with(note("G4", "2"),
                    third + "<notations><tuplet type=\"start\" " + attributes +
                        "><tuplet-actual><tuplet-number>3</tuplet-number>"
                        "</tuplet-actual></tuplet></notations>") +
               with(note("G4", "2"),
                    third + "<notations><tuplet type=\"stop\"/></notations>")}),
        plain());
  };
  l = tuplet("");
  CHECK_EQ(glyphCount(l, glyphs::tuplet3), 1);
  CHECK_EQ(glyphCount(l, glyphs::tuplet9), 0);
  const size_t lines = tuplet("show-number=\"none\"").lines.size();
  l = tuplet("show-number=\"none\" bracket=\"yes\"");
  CHECK_EQ(l.lines.size(), lines + 3);

  // A slide goes on in the next system.
  const auto slide = [](const std::string& type) {
    return "<notations><slide type=\"" + type + "\"/></notations>";
  };
  l = broken({with(note("C4", "4", "half"), slide("start")),
              next + with(note("C5", "4", "half"), slide("stop"))});
  std::vector<LineItem> slides;
  for (const LineItem& i : l.lines) {
    if (i.x1 != i.x2 && i.y1 != i.y2) slides.push_back(i);
  }
  CHECK_EQ(slides.size(), 2u);
  CHECK(slides.at(0).y2 < slides.at(0).y1 && slides.at(1).y2 < slides.at(1).y1);
  CHECK(slides.at(1).x2 < boxOf(l, 1).x);

  // A line before the start of a repeat, and one that another part tells of.
  const auto bar = [](const std::string& side, const std::string& what) {
    return "<barline location=\"" + side + "\">" + what + "</barline>";
  };
  const std::string repeat = "<repeat direction=\"forward\"/>";
  const std::string final = "<bar-style>light-heavy</bar-style>";
  const auto thick = [](const Layout& x) {
    return std::count_if(x.lines.begin(), x.lines.end(), [](const LineItem& i) {
      return i.x1 == i.x2 && i.width > 0.4;
    });
  };
  CHECK_EQ(thick(broken({half + bar("right", final),
                         next + bar("left", repeat) + half})),
           2);
  CHECK_EQ(thick(layOut(score({half + bar("right", final),
                               bar("left", repeat) + half}),
                        plain())),
           1);
  const std::string regular = bar("right", "<bar-style>regular</bar-style>");
  CHECK(thick(layOut(scoreOfParts({{half + bar("right", final)},
                                   {half + regular}}),
                     plain())) > 0);

  // Signs on a bar line, and where there is no room after them.
  l = layOut(score({half + bar("right", "<fermata/>"),
                    bar("left", "<segno/>") + half + direction("<coda/>")}),
             plain(0));
  const double middle = l.systems[0].measures[1].x;
  CHECK(std::abs(glyphsOf(l, glyphs::fermataAbove).at(0).x +
                 (glyphs::fermataAbove.left + glyphs::fermataAbove.right) / 2 -
                 middle) < 0.01);
  CHECK(glyphsOf(l, glyphs::segno).at(0).x > middle);
  CHECK(glyphsOf(l, glyphs::coda).at(0).x + glyphs::coda.right < l.width + 0.01);

  // The words of a hidden first part that send the reader elsewhere.
  auto second = plain();
  second.parts = {false, true};
  l = layOut(scoreOfParts({{direction("<words>dolce</words>") + half +
                            direction("<words>D.C. al Fine</words>",
                                      "<sound dacapo=\"yes\"/>")},
                           {half}}),
             second);
  CHECK(textOf(l, "D.C. al Fine"));
  CHECK(!textOf(l, "dolce"));

  // On notes and rests.
  const auto noted = [&](const std::string& notations) {
    return "<notations>" + notations + "</notations>";
  };
  N rest = note("", "2");
  l = layOut(
      score({with(rest, noted("<articulations><caesura/></articulations>")) +
             with(note("G4", "2"), noted("<dynamics><mf/></dynamics>"
                                         "<tied type=\"let-ring\"/>"))}),
      plain());
  CHECK_EQ(glyphCount(l, glyphs::caesura), 1);
  CHECK_EQ(glyphCount(l, glyphs::dynamicMezzo), 1);
  CHECK_EQ(l.curves.size(), 1u);
  CHECK(l.curves.at(0).x1 > boxOf(l, 1).x + 1);

  // The fermata of a chord stays over it, whatever is after the chord.
  const std::string turn = noted("<ornaments><delayed-turn/></ornaments>");
  l = layOut(score({with(note("C4", "2"), turn) +
                    with(chordNote(note("E4", "2")), noted("<fermata/>")) +
                    with(chordNote(note("G4", "2")), turn) + note("C4", "2")}),
             plain());
  CHECK(glyphsOf(l, glyphs::fermataAbove).at(0).x < boxOf(l, 0).x + 0.5);
  CHECK(glyphsOf(l, glyphs::ornamentTurn).at(0).x > boxOf(l, 0).x + 1);

  // Heads.
  const auto head = [&](const std::string& attributes, const char* shape) {
    return with(note("G4", "2"),
                "<notehead " + attributes + ">" + shape + "</notehead>");
  };
  l = layOut(score({head("", "none") + head("parentheses=\"yes\"", "normal"),
                    head("filled=\"no\"", "normal") + note("G4", "2")}),
             plain());
  CHECK_EQ(glyphCount(l, glyphs::noteheadBlack), 2);
  CHECK_EQ(glyphCount(l, glyphs::noteheadHalf), 1);
  CHECK_EQ(l.notes.size(), 4u);
  const double open = glyphsOf(l, glyphs::noteheadParenthesisLeft).at(0).x;
  CHECK(open + glyphs::noteheadParenthesisLeft.right < boxOf(l, 1).x + 0.01);

  // Nothing of a hidden head shows, and the dots of a chord are beside it.
  l = layOut(score({with(note("C#6", "2"), "<notehead>none</notehead>") +
                    note("G4", "2")}),
             plain());
  CHECK_EQ(glyphCount(l, glyphs::accidentalSharp), 0);
  CHECK(std::none_of(l.lines.begin(), l.lines.end(), [&](const LineItem& i) {
    return i.note == 0 && i.y1 == i.y2;
  }));
  const std::string dotted = "<dot/><notehead parentheses=\"yes\">normal</notehead>";
  l = layOut(score({with(note("E4", "3"), dotted) +
                    with(chordNote(note("G4", "3")), dotted) +
                    with(chordNote(note("B4", "3")), dotted) + note("G4", "1")}),
             plain());
  CHECK(glyphsOf(l, glyphs::augmentationDot).at(0).x < boxOf(l, 0).x + 2.2);

  // A tie to nothing ends before the next head, and before the bar line.
  std::string ringing;
  for (int i = 0; i < 4; ++i) {
    ringing += with(note("G4", "1"), noted("<tied type=\"let-ring\"/>"));
  }
  l = layOut(score({ringing}), plain(0));
  CHECK_EQ(l.curves.size(), 4u);
  CHECK(l.curves.at(0).x4 < boxOf(l, 1).x);
  CHECK(l.curves.at(3).x4 < l.width);

  // Signs of both kinds on one bar line, and one written twice.
  l = layOut(score({half + bar("right", "<fermata/><fermata type=\"inverted\"/>"),
                    direction(up) + direction(up) + half}),
             plain());
  CHECK_EQ(glyphCount(l, glyphs::fermataAbove), 1);
  CHECK_EQ(glyphCount(l, glyphs::fermataBelow), 1);
  CHECK_EQ(glyphCount(l, glyphs::ottavaAlta), 1);

  // A bar line written before a measure, at a break.
  const auto barsOf = [&](const std::string& style) {
    return broken({half, next + bar("left", style) + half}).lines.size();
  };
  CHECK_EQ(barsOf("<bar-style>light-light</bar-style>"), barsOf("") + 1);

  // Without room beside each other, the words of a tempo go over the mark.
  l = layOut(score({direction("<words>Allegro moderato ma non troppo e con brio"
                              "</words></direction-type><direction-type>"
                              "<metronome><beat-unit>quarter</beat-unit>"
                              "<per-minute>70</per-minute></metronome>") +
                    half}),
             plain(45));
  CHECK(textOf(l, "= 70")->x < 20);
  CHECK(textOf(l, "= 70")->y >
        textOf(l, "Allegro moderato ma non troppo e con brio")->y + 1);
  l = layOut(score({direction("<words>molto</words><words>dolce</words>") + half}),
             plain());
  CHECK(textOf(l, "molto dolce"));
  l = layOut(score({direction("<words>D</words><words>olce</words>") + half,
                    direction("<words>1</words><words>st time</words>") + half}),
             plain());
  CHECK(textOf(l, "Dolce") && textOf(l, "1st time"));

  // The words of a second voice alone in a system are next to the staff.
  l = broken({with(inVoice(note("C5", "4", "half"), "1"), lyric("up", "")) +
                  backup("4") +
                  with(inVoice(note("E4", "4", "half"), "2"), lyric("low", "")),
              next + inVoice(note("E4", "4", "half"), "1") + backup("4") +
                  with(inVoice(note("E4", "4", "half"), "2"), lyric("alone", ""))});
  CHECK(textOf(l, "low")->y > textOf(l, "up")->y + 1);
  CHECK(textOf(l, "alone")->y - l.systems[1].y <
        textOf(l, "low")->y - l.systems[0].y - 1);

  // Lines that nobody would write, each on every system.
  std::string starts, stops;
  for (int i = 0; i < 300; ++i) {
    const std::string number = " number=\"" + std::to_string(i) + "\"/>";
    starts += direction("<wedge type=\"crescendo\"" + number);
    stops += direction("<wedge type=\"stop\"" + number);
  }
  l = broken({starts + half, next + half, next + half + stops});
  CHECK(l.lines.size() < 600);

  // Names and numbers that are not to be shown.
  auto named = plain();
  named.partNames = true;
  const auto parts = [&](const std::string& more) {
    return layOut(parsed("<score-partwise><part-list><score-part id=\"P1\">"
                         "<part-name" + more + ">Alto</part-name></score-part>"
                         "<score-part id=\"P2\"/></part-list><part id=\"P1\">"
                         "<measure/></part><part id=\"P2\"><measure/></part>"
                         "</score-partwise>"),
                  named);
  };
  CHECK(textOf(parts(""), "Alto"));
  CHECK(!textOf(parts(" print-object=\"no\""), "Alto"));

  // Without room for even the clef and a note, the layout is wider.
  l = layOut(score({half}), plain(3));
  CHECK(l.width > 3);
  CHECK_EQ(l.width, l.systems[0].x + l.systems[0].width);
}

/// The page that a layout asked for `p` has, for a system higher than that.
PageSize grown(const PageSize& p, const Layout& l) {
  const double by = l.width / p.width;
  return {p.width * by, p.height * by, p.left * by,
          p.top * by,   p.right * by,  p.bottom * by};
}

void pages() {
  LayoutOptions o = plain();
  o.title = true;
  o.page = PageSize{80, 100, 5, 6, 7, 8};
  o.fileBreaks = true;
  auto m = measures(120);
  m[60] = "<print new-page=\"yes\"/>" + m[60];
  const Score s = score(m);
  Layout l = layOut(s, o);
  CHECK_EQ(faultOf(s, l, o), "");
  CHECK(l.pages.size() >= 3);
  CHECK_EQ(l.width, 80);
  CHECK_EQ(l.height, 100 * static_cast<double>(l.pages.size()));
  CHECK_EQ(l.systems[0].x, 5);
  bool turned = false;
  for (size_t i = 0; i < l.pages.size(); ++i) {
    CHECK_EQ(l.pages[i].y, 100 * static_cast<double>(i));
    const auto& first = l.systems[static_cast<size_t>(l.pages[i].system)];
    if (first.measures[0].measure == 60) turned = true;
    // Full ones to their end.
    if (i + 1 < l.pages.size()) {
      const auto next = static_cast<size_t>(l.pages[i + 1].system);
      if (l.systems[next].measures[0].measure != 60) {
        CHECK(std::abs(l.systems[next - 1].bottom - (l.pages[i].y + 92)) < 0.01);
      }
    }
    const TextItem* number = textOf(l, std::to_string(i + 1));
    CHECK(number && number->style == TextStyle::pageNumber);
    CHECK(number->y > l.pages[i].y + 92 && number->y < l.pages[i].y + 100);
    CHECK(std::abs(number->x + number->width / 2 - 39) < 0.01);
  }
  CHECK(turned);
  o.fileBreaks = o.pageNumbers = false;
  l = layOut(s, o);
  CHECK_EQ(textOf(l, "1"), nullptr);
  CHECK(std::none_of(l.pages.begin(), l.pages.end(), [&](const PageBox& p) {
    return l.systems[static_cast<size_t>(p.system)].measures[0].measure == 60;
  }));

  // The one the file has.
  CHECK(!pageSizeOf(s));
  std::string xml = s.toXml();
  xml.insert(xml.find("<part-list>"),
             "<defaults><page-layout><page-height>1700</page-height>"
             "<page-width>1200</page-width><page-margins type=\"both\">"
             "<left-margin>50</left-margin><right-margin>60</right-margin>"
             "<top-margin>70</top-margin><bottom-margin>80</bottom-margin>"
             "</page-margins></page-layout></defaults>");
  const auto own = pageSizeOf(parsed(xml));
  CHECK(own && own->width == 120 && own->height == 170 && own->left == 5 &&
        own->right == 6 && own->top == 7 && own->bottom == 8);

  // A system that is higher than a page has a larger one.
  o.page = PageSize{40, 30, 2, 3, 2, 3};
  Options many;
  many.attributes = "<staves>8</staves>";
  const Score high = score(measures(12), many);
  l = layOut(high, o);
  CHECK(l.width > 40);
  o.page = grown(*o.page, l);
  CHECK_EQ(faultOf(high, l, o), "");
  const double page = l.height / static_cast<double>(l.pages.size());
  CHECK(std::abs(page / l.width - 30.0 / 40) < 1e-9);
  for (size_t i = 0; i < l.systems.size(); ++i) {
    size_t on = 0;
    while (on + 1 < l.pages.size() &&
           l.pages[on + 1].system <= static_cast<int>(i)) {
      ++on;
    }
    CHECK(l.systems[i].top >= l.pages[on].y);
    CHECK(l.systems[i].bottom <= l.pages[on].y + page * 27 / 30 + 0.01);
  }

  // But no larger than there is any.
  o.page = PageSize{10000, 20, 2000, 2, 2000, 2};
  l = layOut(high, o);
  CHECK(l.systems[0].x >= 2000 && l.systems[0].x < 2010);
  CHECK_EQ(l.width, 10000);

  // Sizes that are none.
  for (const double size : {0.0, -5.0, std::nan(""), 1e300}) {
    o.page = PageSize{size, size, size, size, size, size};
    l = layOut(s, o);
    CHECK(!l.pages.empty() && std::isfinite(l.height + l.width));
  }
}

void heldSigns() {
  Options in;
  in.attributes = key(2) + "<staves>2</staves><clef number=\"1\"><sign>G</sign>"
                           "<line>2</line></clef><clef number=\"2\"><sign>F"
                           "</sign><line>4</line></clef>";
  auto m = measures(12);
  m[4] = "<attributes>" + key(-3) + "</attributes>" + m[4];
  m[8] = "<attributes><clef number=\"2\"><sign>G</sign><line>2</line></clef>"
         "</attributes>" + m[8];
  const Score s = score(m, in);
  const Layout l = layOut(s, plain(0));
  std::vector<std::vector<HeldSigns>> held(2);
  for (const HeldSigns& h : l.held) held[static_cast<size_t>(h.staff)].push_back(h);
  const auto glyphs = [&](const HeldSigns& h) {
    const size_t i = h.glyphs;
    size_t end = l.heldGlyphs.size();
    for (const HeldSigns& x : l.held) {
      if (x.glyphs > h.glyphs) end = std::min(end, x.glyphs);
    }
    return end - i;
  };
  // The key and the clef of the start stand there together.
  CHECK_EQ(held[0].size(), 2u);
  CHECK_EQ(held[1].size(), 3u);
  CHECK_EQ(glyphs(held[0][0]), 3u);
  CHECK_EQ(glyphs(held[0][1]), 4u);
  CHECK(held[0][1].width > held[0][0].width);
  const auto& measure = l.systems[0].measures;
  CHECK(held[0][1].from > measure[4].x && held[0][1].to < boxOf(l, 8).x);
  // The clef before the bar line.
  CHECK(held[1][2].to <= measure[8].x + 0.01);
  CHECK(held[1][2].from > boxOf(l, 15).x);
  CHECK_EQ(l.heldGlyphs[held[1][2].glyphs].code, glyphs::gClef.code);
  CHECK_EQ(layOut(s, plain(60)).held.size(), 0u);

  Options drums;
  drums.attributes = "<clef><sign>percussion</sign></clef>";
  const Layout drum = layOut(score(measures(4), drums), plain(0));
  CHECK_EQ(drum.held.size(), 1u);
  CHECK_EQ(drum.heldGlyphs.size(), 1u);
}

void hostile() {
  // Times too close to tell apart, and a host that measures nonsense.
  const auto divisions = [](const std::string& n) {
    return "<attributes><divisions>" + n + "</divisions></attributes>";
  };
  const std::string m = divisions("999999999999999") + note("C4", "1") +
                        note("C4", "0") + divisions("999999999999998") +
                        backup("1") + note("D4", "1") + note("D4", "0");
  auto o = plain();
  CHECK_EQ(faultOf(score({m}), layOut(score({m}), o), o), "");
  for (const double width : {std::nan(""), HUGE_VAL, -5.0}) {
    o.measureText = [=](std::string_view, TextStyle, double) { return width; };
    o.title = o.partNames = true;
    const Score s = score({"<direction><direction-type><words>x</words>"
                           "</direction-type></direction>" +
                           note("C4", "4", "half")});
    CHECK_EQ(layOut(s, o).notes.size(), 1u);
  }

  // More staves and measures than there is memory for.
  std::string big = "<score-partwise><part-list>";
  for (int i = 0; i < 100; ++i) {
    big += "<score-part id=\"P" + std::to_string(i) + "\"/>";
  }
  big += "</part-list>";
  for (int i = 0; i < 100; ++i) {
    big += "<part id=\"P" + std::to_string(i) +
           "\"><measure><attributes><staves>16</staves></attributes></measure>";
    for (int k = 0; i == 0 && k < 700; ++k) big += "<measure/>";
    big += "</part>";
  }
  bool refused = false;
  try {
    layOut(parsed(big + "</score-partwise>"));
  } catch (const std::length_error&) {
    refused = true;
  }
  CHECK(refused);
}

/// All that is drawn, one item to a line.
/// A note of a line of music that goes from staff to staff.
std::string noteAt(const char* pitch, int staff, const std::string& type,
                   int duration, const std::string& more = "",
                   const std::string& notations = "") {
  return "<note><pitch><step>" + std::string(1, pitch[0]) + "</step><octave>" +
         pitch[1] + "</octave></pitch><duration>" + std::to_string(duration) +
         "</duration><voice>1</voice><type>" + type + "</type><staff>" +
         std::to_string(staff) + "</staff>" + more + "<notations>" + notations +
         "</notations></note>";
}

void acrossStaves() {
  const auto of = [](const std::string& notes) {
    return parsed(
        "<score-partwise><part-list><score-part id=\"P1\"><part-name/>"
        "</score-part></part-list><part id=\"P1\"><measure number=\"1\">"
        "<attributes><divisions>4</divisions><staves>2</staves>"
        "<clef number=\"1\"><sign>G</sign><line>2</line></clef>"
        "<clef number=\"2\"><sign>F</sign><line>4</line></clef></attributes>" +
        notes + "</measure></part></score-partwise>");
  };
  const auto beam = [](const char* part, const char* stem = "") {
    return (*stem ? "<stem>" + std::string(stem) + "</stem>" : "") +
           "<beam number=\"1\">" + part + "</beam>";
  };
  const auto pair = [&](const char* stem) {
    return of(noteAt("C3", 2, "eighth", 2, beam("begin", stem)) +
              noteAt("E4", 1, "eighth", 2, beam("end", stem)));
  };
  // Each stem ends within the beam.
  const auto stemsMeet = [](const Layout& l) {
    const BeamItem& b = l.beams.at(0);
    int met = 0;
    for (const LineItem& line : l.lines) {
      if (line.note == kNoNote || line.x1 != line.x2) continue;
      if (std::abs(line.y2 - b.y1) <= b.height / 2 + 0.01) ++met;
    }
    return met;
  };
  LayoutOptions o;
  {
    const auto l = layOut(pair(""), o);
    const auto& staves = l.systems[0].staves;
    CHECK_EQ(l.beams.size(), 1u);
    CHECK_EQ(stemsMeet(l), 2);
    // Between the heads.
    CHECK(l.beams[0].y1 > l.notes[0].y + 2 || l.beams[0].y1 > l.notes[1].y + 2);
    CHECK(l.beams[0].y1 > staves[0].y && l.beams[0].y1 < staves[1].y + 2);
    // Half way too where the stems could end inside the staves.
    const auto far = layOut(of(noteAt("G5", 1, "eighth", 2, beam("begin")) +
                               noteAt("G2", 2, "eighth", 2, beam("end"))), o);
    CHECK(far.beams[0].y1 > far.systems[0].staves[0].y + 4 &&
          far.beams[0].y1 < far.systems[0].staves[1].y);
  }
  {
    const auto up = layOut(pair("up"), o), down = layOut(pair("down"), o);
    CHECK_EQ(stemsMeet(up), 2);
    CHECK_EQ(stemsMeet(down), 2);
    CHECK(up.beams[0].y1 < up.systems[0].staves[0].y + 1.5);
    CHECK(down.beams[0].y1 > down.systems[0].staves[1].y + 4);
  }
  {
    // The strokes of a tremolo are between the two.
    const auto tremolo = [](const char* type) {
      return "<ornaments><tremolo type=\"" + std::string(type) +
             "\">3</tremolo></ornaments>";
    };
    for (const char* type : {"half", "whole"}) {
      const auto l =
          layOut(of(noteAt("E4", 1, type, 4, "", tremolo("start")) +
                    noteAt("C3", 2, type, 4, "", tremolo("stop"))), o);
      CHECK_EQ(l.beams.size(), 3u);
      for (const BeamItem& b : l.beams) {
        CHECK(b.y1 > l.notes[0].y + 0.5 && b.y1 < l.notes[1].y + 0.5);
        CHECK(std::abs(b.y2 - b.y1) <= 1.01);
      }
    }
  }
  {
    // A tie, a slur and a slide end at the other staff's heads.
    const auto l = layOut(
        of(noteAt("C4", 1, "quarter", 4, "<tie type=\"start\"/>",
                  "<tied type=\"start\"/><slur type=\"start\"/>") +
           noteAt("C4", 2, "quarter", 4, "<tie type=\"stop\"/>",
                  "<tied type=\"stop\"/>") +
           noteAt("G2", 2, "quarter", 4, "",
                  "<slur type=\"stop\"/><glissando type=\"start\"/>") +
           noteAt("G4", 1, "quarter", 4, "", "<glissando type=\"stop\"/>")),
        o);
    CHECK_EQ(l.curves.size(), 2u);
    const auto middleOf = [&](size_t i) { return l.notes[i].y + 0.5; };
    std::map<NoteId, size_t> box;
    for (size_t i = 0; i < l.notes.size(); ++i) box[l.notes[i].note] = i;
    for (const CurveItem& c : l.curves) {
      const bool isTie = std::abs(c.x4 - l.notes[box[1]].x) < 1;
      const double end = middleOf(box[isTie ? 1 : 2]);
      // The slur ends over the stem.
      CHECK(std::abs(c.y4 - end) < (isTie ? 1.0 : 4.5));
    }
    CHECK(std::any_of(l.lines.begin(), l.lines.end(), [&](const LineItem& i) {
      return i.note == 2 && i.x1 != i.x2 &&
             std::abs(i.y1 - middleOf(box[2])) < 0.5 &&
             std::abs(i.y2 - middleOf(box[3])) < 0.5;
    }));
  }
}

std::string dump(const Layout& l) {
  std::ostringstream out;
  out << std::fixed << std::setprecision(2);
  out << "page " << l.width << " " << l.height << "\n";
  for (const auto& i : l.pages) out << "sheet " << i.y << " " << i.system << "\n";
  for (const auto& i : l.held) {
    out << "held " << i.staff << " " << i.from << " " << i.to << " " << i.width
        << " " << i.glyphs << "\n";
  }
  for (const auto& i : l.systems) {
    out << "system " << i.x << " " << i.y << " " << i.width << " " << i.height
        << " " << i.top << " " << i.bottom << "\n";
  }
  for (const auto& i : l.glyphs) {
    out << "glyph " << std::hex << static_cast<uint32_t>(i.code) << std::dec
        << " " << i.x << " " << i.y << " " << i.scale << " " << i.note << "\n";
  }
  for (const auto& i : l.lines) {
    out << "line " << i.x1 << " " << i.y1 << " " << i.x2 << " " << i.y2 << " "
        << i.width << " " << i.dash << " " << i.note << "\n";
  }
  for (const auto& i : l.beams) {
    out << "beam " << i.x1 << " " << i.y1 << " " << i.x2 << " " << i.y2 << " "
        << i.height << " " << i.note << "\n";
  }
  for (const auto& i : l.curves) {
    out << "curve " << i.x1 << " " << i.y1 << " " << i.x2 << " " << i.y2 << " "
        << i.x3 << " " << i.y3 << " " << i.x4 << " " << i.y4 << " " << i.note
        << "\n";
  }
  for (const auto& i : l.texts) {
    out << "text " << i.x << " " << i.y << " " << i.width << " " << i.size
        << " " << i.note << " " << i.text << "\n";
  }
  return out.str();
}

/// Whether two dumps are the same but for the last digits, which compilers do
/// not agree on.
bool same(const std::string& a, const std::string& b) {
  std::istringstream x(a), y(b);
  std::string p, q;
  while (x >> p) {
    if (!(y >> q)) return false;
    if (p == q) continue;
    char *pEnd, *qEnd;
    const double u = std::strtod(p.c_str(), &pEnd);
    const double v = std::strtod(q.c_str(), &qEnd);
    if (*pEnd || *qEnd || std::abs(u - v) > 0.021) return false;
  }
  return !(y >> q);
}

/// Compares with what was looked at and found good. After a change that is
/// meant to move things, look at the score again (tools/render_svg) and write
/// it with `test_layout --write`.
void golden(const std::string& score, const std::string& kind,
            const LayoutOptions& o, bool write) {
  const std::string name = score + kind;
  const std::string base = ISMEL_FIXTURES "/../layouts/" + name;
  const Score s = parsed(readFile(ISMEL_FIXTURES "/" + score + ".musicxml"));
  const std::string now = dump(layOut(s, o));
  if (write) {
    std::ofstream(base + ".layout.txt", std::ios::binary) << now;
    return;
  }
  std::istringstream is(now), expected(readFile(base + ".layout.txt"));
  std::string a, b;
  int line = 0, wrong = 0;
  while (true) {
    const bool more = static_cast<bool>(std::getline(is, a));
    if (more != static_cast<bool>(std::getline(expected, b))) {
      CHECK(!"as many items as expected");
      return;
    }
    if (!more) return;
    ++line;
    if (same(a, b)) continue;
    ++failures();
    std::cerr << name << " line " << line << "\n  is       " << a << "\n  expected "
              << b << "\n";
    if (++wrong == 5) return;
  }
}

void goldens(bool write) {
  LayoutOptions systems, endless, pages;
  systems.width = 70;
  endless.width = 0;
  pages.page = PageSize{80, 60, 6, 6, 6, 6};
  for (const char* score : {"everything", "tab"}) {
    golden(score, "", systems, write);
    golden(score, ".endless", endless, write);
  }
  golden("everything", ".pages", pages, write);
}

/// Where `areOurs`, nothing in the scores may lie over something else. Of others
/// it is only told.
void folder(const std::string& path, bool areOurs) {
  const int count = forEachScore(path, [&](const std::filesystem::path& f) {
    const Score s = parsed(readFile(f.string()));
    for (const double width : {100.0, 45.0, 0.0}) {
      LayoutOptions o;
      o.width = width;
      const Layout l = layOut(s, o);
      const std::string over = overlapOf(l);
      if (!over.empty()) {
        if (areOurs) ++failures();
        std::cerr << f.filename().string() << " at " << width << ": " << over
                  << "\n";
      }
      const std::string fault = faultOf(s, l, o);
      if (fault.empty()) continue;
      ++failures();
      std::cerr << f.filename().string() << " at " << width << ": "
                << fault << "\n";
    }
    LayoutOptions large = sung(60);
    large.lyricScale = 1.5;
    const std::string sungFault = faultOf(s, layOut(s, large), large);
    if (!sungFault.empty()) {
      ++failures();
      std::cerr << f.filename().string()
                << ", solfège: " << sungFault << "\n";
    }
    LayoutOptions paper;
    paper.page = pageSizeOf(s).value_or(PageSize{});
    paper.fileBreaks = true;
    const Layout onPaper = layOut(s, paper);
    paper.page = grown(*paper.page, onPaper);
    const std::string pageFault = faultOf(s, onPaper, paper);
    if (!pageFault.empty()) {
      ++failures();
      std::cerr << f.filename().string() << ", pages: " << pageFault
                << "\n";
    }
    LayoutOptions one;
    one.parts.assign(s.parts().size(), false);
    one.parts.back() = true;
    const std::string fault = faultOf(s, layOut(s, one), one);
    if (!fault.empty()) {
      ++failures();
      std::cerr << f.filename().string() << ", one part: " << fault
                << "\n";
    }
  });
  std::cout << count << " scores laid out\n";
  CHECK(count > 0);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]) == "--write") {
    goldens(true);
    return 0;
  }
  heads();
  chords();
  rests();
  tremolos();
  notesInAnyOrder();
  accidentals();
  signs();
  edges();
  cursor();
  beamsAndStems();
  spreadChord();
  slidesOfOneNote();
  chordBrackets();
  gaps();
  tablature();
  signsOnNotes();
  pedals();
  longRests();
  groups();
  acrossStaves();
  systems();
  signatures();
  farKeys();
  measureNumbers();
  chordNames();
  lyrics();
  solfege();
  marks();
  spans();
  parts();
  fromOtherParts();
  asWritten();
  pages();
  heldSigns();
  hostile();
  goldens(false);
  folder(argc > 1 ? argv[1] : ISMEL_FIXTURES, argc <= 1);
  return report();
}
