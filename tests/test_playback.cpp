// Facts for playback that the scores of test_osmd do not have.

#include "ismel/playback.h"
#include "scores.h"

using ismel::Playback;
using ismel::playbackOf;

namespace {

std::string direction(const std::string& inside, const std::string& after = "") {
  return "<direction><direction-type>" + inside + "</direction-type>" + after +
         "</direction>";
}

std::string sung(const std::string& verse, const std::string& text) {
  return "<lyric number=\"" + verse + "\"><text>" + text + "</text></lyric>";
}

/// A half note with `lyrics`.
std::string singing(const std::string& lyrics) {
  std::string n = note("C5", "4", "half");
  return n.insert(n.rfind("</note>"), lyrics);
}

Playback of(const std::vector<std::string>& measures) {
  return playbackOf(score(measures));
}

void instruments() {
  const std::string open = "<score-partwise><part-list>";
  const auto part = [](const std::string& id, const std::string& inside) {
    return "<score-part id=\"" + id + "\"><part-name/>" + inside +
           "</score-part>";
  };
  const auto midi = [](const std::string& id, const std::string& inside) {
    return "<midi-instrument id=\"" + id + "\">" + inside +
           "</midi-instrument>";
  };
  const auto play = [](const std::string& id, const std::string& inside) {
    return "<part id=\"" + id + "\"><measure><attributes><divisions>2"
           "</divisions></attributes>" + inside + "</measure></part>";
  };
  N drum = note("xC5", "8", "whole");
  // Not that of its place on the staff.
  drum.afterDuration = "<instrument id=\"D-I1\"/>";
  const auto p = playbackOf(parsed(
      open +
      part("A", midi("A-I1", "<midi-bank>3</midi-bank>"
                             "<midi-program>41</midi-program>"
                             "<volume>50</volume>")) +
      part("B", "") +
      part("D", midi("D-I1", "<midi-unpitched>37</midi-unpitched>") +
                    midi("D-I2", "<midi-unpitched>43</midi-unpitched>")) +
      "</part-list>" + play("A", note("C5", "8", "whole")) +
      play("B", note("C5", "8", "whole")) + play("D", drum) +
      "</score-partwise>"));
  CHECK_EQ(p.instruments.size(), 3u);
  CHECK_EQ(p.instruments[0].program.value_or(-1), 40);
  CHECK_EQ(p.instruments[0].bank, 2);
  CHECK_EQ(p.instruments[0].volume.value_or(-1), 0.5);
  CHECK(!p.instruments[0].percussion);
  CHECK(!p.instruments[1].program && !p.instruments[1].volume);
  CHECK_EQ(p.instruments[1].bank, 0);
  CHECK(p.instruments[2].percussion);
  CHECK_EQ(p.tones.size(), 3u);
  CHECK_EQ(p.tones[2].key, 36);

  // Of a part with one drum only it need not be said.
  const auto only = playbackOf(parsed(
      open + part("D", midi("D-I1", "<midi-unpitched>77</midi-unpitched>")) +
      "</part-list>" + play("D", note("xE4", "8", "whole")) +
      "</score-partwise>"));
  CHECK_EQ(only.tones.at(0).key, 76);
}

void tones() {
  // Those that make no sound are not there.
  N silent = note("C5", "2");
  silent.attributes = "dynamics=\"0\"";
  const auto p =
      of({silent + tied(note("D5", "2"), "start"),
          tied(note("D5", "2"), "stop") + marked(note("E5", "2"),
              "<articulations><accent/><staccato/></articulations><fermata/>")});
  CHECK_EQ(p.tones.size(), 2u);
  CHECK_EQ(p.tones[0].note, 1);
  CHECK_EQ(p.tones[0].length, Rational(1, 4));
  CHECK_EQ(p.tones[0].tied, Rational(1, 2));
  CHECK_EQ(p.tones[1].articulations,
           unsigned{Playback::accent | Playback::staccato | Playback::fermata});

  // Two chords in turn.
  const auto a = of(
      {marked(note("C5", "2", "half"),
              "<ornaments><tremolo type=\"start\">3</tremolo></ornaments>") +
       chordNote(note("E5", "2", "half")) +
       marked(note("G5", "2", "half"),
              "<ornaments><tremolo type=\"stop\">3</tremolo></ornaments>")});
  CHECK_EQ(a.alternations.size(), 1u);
  if (!a.alternations.empty()) {
    CHECK(a.alternations[0].first == (std::vector<int>{0, 1}));
    CHECK(a.alternations[0].second == std::vector<int>{2});
  }
  CHECK(!a.tones[0].stroke.isZero());
}

void lyrics() {
  // By their labels as numbers, not in the order they are written.
  const auto p = of({singing(sung("10", "ten") + sung("2", "two"))});
  CHECK_EQ(p.firstVerse[0], "2");
  CHECK_EQ(p.syllables.size(), 2u);
  // Spaces around a syllable are not sung, and one of nothing else is none.
  const std::string wide = "\xE3\x80\x80", hard = "\xC2\xA0";
  const auto s = of({singing(sung("1", wide + "a" + hard + "b" + wide)),
                     singing(sung("1", wide))});
  CHECK_EQ(s.syllables.size(), 1u);
  CHECK_EQ(s.syllables[0].text, "a b");
  // Letters of any language come after numbers.
  const auto k = of({singing(sung("\xE7\x95\xAA", "a") + sung("1", "b"))});
  CHECK_EQ(k.firstVerse[0], "1");
  // Half of a surrogate pair is no text.
  const auto h = of({singing(sung("&#xD800;", "a&#xDC00;b"))});
  CHECK_EQ(h.syllables[0].verse, "\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD");
  CHECK_EQ(count(h.toJson(), "\xED"), 0);
  // Written twice.
  const auto t = of({singing(sung("1", "la") + sung("2", "lo") + sung("1", "la")),
                     singing(sung("1", "li"))});
  CHECK_EQ(t.syllables.size(), 3u);
}

void directions() {
  const std::string half = note("C5", "4", "half"), quarter = note("C5", "2");
  const auto wedge = [](const std::string& type, const std::string& after = "") {
    return direction("<wedge type=\"" + type + "\"/>", after);
  };
  // The offset counts, and one written twice is one.
  const auto p = of({wedge("crescendo") + wedge("crescendo") + half,
                     wedge("stop", "<offset>2</offset>") + half,
                     quarter + wedge("diminuendo") + quarter + wedge("stop"),
                     wedge("crescendo") + half});
  CHECK_EQ(p.wedges.size(), 3u);
  if (p.wedges.size() == 3) {
    CHECK(p.wedges[0].louder && p.wedges[0].closed);
    CHECK_EQ(p.wedges[0].toMeasure, 1u);
    CHECK_EQ(p.wedges[0].to, Rational(1, 4));
    CHECK(!p.wedges[1].louder && p.wedges[1].closed);
    CHECK_EQ(p.wedges[1].at, Rational(1, 4));
    CHECK_EQ(p.wedges[1].to, Rational(1, 2));
    CHECK(!p.wedges[2].closed);
    CHECK(!p.wedges[2].words);
  }

  const auto words = [](const std::string& s) {
    return direction("<words>" + s + "</words>");
  };
  const auto together = of({direction("<dynamics><sfz/><p/></dynamics>") + half});
  CHECK_EQ(together.dynamics.size(), 1u);
  CHECK_EQ(together.dynamics.at(0).text, "sfzp");
  // Said twice: by words and by a wedge.
  for (const std::string& both :
       {std::string("<words>cresc.</words><wedge type=\"crescendo\"/>"),
        std::string("<wedge type=\"crescendo\"/><words>cresc.</words>")}) {
    const auto twice = of({direction(both) + half + wedge("stop") + words("dim.") +
                           half});
    CHECK_EQ(twice.wedges.size(), 2u);
    CHECK(!twice.wedges.at(0).words && twice.wedges.at(0).closed);
    CHECK(twice.wedges.at(1).words);
  }
  const auto w = of({words(" Cresc. ") + half + words("dim.") + words("dimly") +
                     wedge("stop")});
  CHECK_EQ(w.wedges.size(), 2u);
  if (w.wedges.size() == 2) {
    CHECK(w.wedges[0].words && w.wedges[0].louder);
    CHECK(w.wedges[1].words && !w.wedges[1].louder && !w.wedges[1].closed);
    CHECK_EQ(w.wedges[1].at, Rational(1, 2));
  }
  const auto f = of({direction("<segno/>") + half, words("To Coda") + half,
                     words("Fine") + half, words("D.S. al Coda") + half,
                     direction("<coda/>") + half + words("D.C. al Fine"),
                     half + "<sound dacapo=\"yes\"/>",
                     words("Together") + half});
  CHECK(f.flow[0].segno && f.flow[1].toCoda && f.flow[2].fine);
  CHECK_EQ(f.flow[3].jump, Playback::Flow::dalSegno);
  CHECK_EQ(f.flow[3].until, Playback::Flow::theCoda);
  CHECK(f.flow[4].coda);
  CHECK_EQ(f.flow[4].jump, Playback::Flow::daCapo);
  CHECK_EQ(f.flow[4].until, Playback::Flow::theFine);
  CHECK_EQ(f.flow[5].jump, Playback::Flow::daCapo);
  CHECK(!f.flow[6].toCoda && !f.flow[6].fine);

  const auto r = of(
      {"<barline location=\"left\"><ending number=\"1, 3\" type=\"start\"/>"
       "</barline>" + half + "<barline location=\"right\"><ending number=\"1, 3\""
       " type=\"stop\"/><repeat direction=\"backward\" times=\"4\"/></barline>"});
  CHECK(r.flow[0].endings == (std::vector<int>{1, 3}));
  CHECK_EQ(r.flow[0].endsRepeat, 4);
  CHECK(r.flow[0].stopsEnding);

  // One that is no number at all.
  CHECK(of({direction("<metronome><beat-unit>maxima</beat-unit><per-minute>" +
                      std::string(400, '9') + "</per-minute></metronome>") +
            half})
            .tempos.empty());
  // A <sound> on its own.
  const auto t = of({half, quarter + "<sound tempo=\"90\"/>" + quarter});
  CHECK_EQ(t.tempos.size(), 1u);
  if (!t.tempos.empty()) {
    CHECK_EQ(t.tempos[0].measure, 1u);
    CHECK_EQ(t.tempos[0].at, Rational(1, 4));
    CHECK_EQ(t.tempos[0].bpm, 90.0);
  }
}

void tempos() {
  const std::string half = note("C5", "4", "half");
  const auto metronome = [](const std::string& unit, const std::string& number,
                            const std::string& after = "",
                            const std::string& dot = "") {
    return direction("<metronome><beat-unit>" + unit + "</beat-unit>" + dot +
                         "<per-minute>" + number + "</per-minute></metronome>",
                     after);
  };
  const auto bpm = [](const Playback& p) {
    std::string out;
    for (const auto& t : p.tempos) {
      out += std::to_string(static_cast<int>(t.bpm)) + " ";
    }
    return out;
  };
  // In quarters, whatever is counted.
  CHECK_EQ(bpm(of({metronome("quarter", "100") + half})), "100 ");
  CHECK_EQ(bpm(of({metronome("half", "60") + half})), "120 ");
  CHECK_EQ(bpm(of({metronome("eighth", "200") + half})), "100 ");
  CHECK_EQ(bpm(of({metronome("quarter", "80", "", "<beat-unit-dot/>") + half})),
           "120 ");
  // What is to sound goes before what is written with it.
  CHECK_EQ(bpm(of({metronome("quarter", "60", "<sound tempo=\"96\"/>") + half})),
           "96 ");
  // Of several at one time, the last.
  const auto sound = [](const std::string& tempo) {
    return "<sound tempo=\"" + tempo + "\"/>";
  };
  CHECK_EQ(bpm(of({sound("96") + metronome("half", "72") + half})), "144 ");
  CHECK_EQ(bpm(playbackOf(scoreOfParts(
               {{sound("96") + half}, {sound("144") + half}}))),
           "144 ");
}

void swings() {
  const auto swing = [](const std::string& inside) {
    const auto p = of({"<sound><swing>" + inside + "</swing></sound>" +
                       note("C5", "4", "half")});
    if (p.swings.size() != 1) return std::string("none");
    std::ostringstream out;
    out << p.swings[0].unit << " " << p.swings[0].first << ":"
        << p.swings[0].second;
    return out.str();
  };
  const std::string two = "<first>2</first><second>1</second>";
  CHECK_EQ(swing(two), "eighth 2:1");
  CHECK_EQ(swing(two + "<swing-type>16th</swing-type>"), "16th 2:1");
  // Of no other notes.
  CHECK_EQ(swing(two + "<swing-type>quarter</swing-type>"), "eighth 2:1");
  CHECK_EQ(swing("<first>1</first><second>1</second>"), "eighth 1:1");
  CHECK_EQ(swing("<straight/>"), "eighth 1:1");
}

/// How long each stroke of a tremolo is.
void strokes() {
  const std::string divisions =
      "<attributes><divisions>18</divisions></attributes>";
  const auto tremolo = [](const std::string& type, int marks) {
    return "<ornaments><tremolo type=\"" + type + "\">" +
           std::to_string(marks) + "</tremolo></ornaments>";
  };
  const auto stroke = [&](int marks, const std::string& type,
                          const std::string& duration,
                          const std::string& dots = "") {
    N n = marked(note("C5", duration, type), tremolo("single", marks));
    n.afterType = dots;
    return of({divisions + n}).tones.at(0).stroke;
  };
  CHECK_EQ(stroke(1, "quarter", "18"), Rational(1, 8));
  CHECK_EQ(stroke(2, "half", "36"), Rational(1, 16));
  CHECK_EQ(stroke(2, "whole", "72"), Rational(1, 16));
  // They add to the flags of the note.
  CHECK_EQ(stroke(1, "eighth", "9"), Rational(1, 16));
  CHECK_EQ(stroke(1, "16th", "4.5"), Rational(1, 32));
  // A dot adds strokes, and does not slow them.
  CHECK_EQ(stroke(2, "quarter", "27", "<dot/>"), Rational(1, 16));
  CHECK_EQ(stroke(1, "quarter", "31.5", "<dot/><dot/>"), Rational(1, 8));
  // In a tuplet, and in one within it.
  CHECK_EQ(stroke(1, "eighth", "6"), Rational(1, 24));
  CHECK_EQ(stroke(1, "eighth", "4"), Rational(1, 36));
  // Without a type by the length, as a quarter at most.
  CHECK_EQ(stroke(2, "", "72"), Rational(1, 16));
  CHECK_EQ(stroke(1, "", "9"), Rational(1, 16));

  // Each of a pair is written as long as both.
  const auto pair = [&](int marks, const std::string& type,
                        const std::string& duration, const std::string& dots) {
    N a = marked(note("C5", duration, type), tremolo("start", marks));
    N b = marked(note("E5", duration, type), tremolo("stop", marks));
    a.afterType = b.afterType = dots;
    const auto p = of({divisions + a + b});
    CHECK_EQ(p.alternations.size(), 1u);
    CHECK_EQ(p.tones.at(0).stroke, p.tones.at(1).stroke);
    return p.tones.at(0).stroke;
  };
  CHECK_EQ(pair(2, "half", "18", ""), Rational(1, 16));
  CHECK_EQ(pair(1, "quarter", "13.5", "<dot/>"), Rational(1, 8));
}

/// Grace notes that make no sound.
void silentGraces() {
  const auto grace = [](const std::string& what, bool isSilent) {
    N n = note(what, "", "16th");
    if (isSilent) n.attributes = "dynamics=\"0\"";
    return n;
  };
  std::string slashed = grace("E5", true);
  slashed.replace(slashed.find("<grace/>"), 8, "<grace slash=\"yes\"/>");
  const std::string half = note("C5", "4", "half");
  // The first keeps its place, and its slash.
  const auto p = of({slashed + grace("D5", false) + half});
  CHECK_EQ(p.graces.size(), 1u);
  if (!p.graces.empty()) {
    CHECK(p.graces[0].chords == (std::vector<std::vector<int>>{{}, {0}}));
    CHECK(p.graces[0].slash);
    CHECK(p.graces[0].principal == std::vector<int>{1});
  }
  CHECK(of({slashed + grace("D5", true) + half}).graces.empty());
}

/// The words and signs that lead elsewhere, as programs write them.
void jumps() {
  const std::string half = note("C5", "4", "half");
  const auto sound = [](const std::string& s) { return "<sound " + s + "/>"; };
  const auto words = [](const std::string& s) {
    return "<words>" + s + "</words>";
  };
  const auto played = [](const std::vector<std::string>& measures) {
    std::string out;
    for (const size_t m : of(measures).order) out += std::to_string(m);
    return out;
  };
  const std::string fine = half + direction(words("Fine"));
  for (const char* w :
       {"D.C. al Fine", "D. C. al Fine", "DC al Fine", "D.C al Fine",
        "Da Capo al Fine", "Da\nCapo al Fine", "D.C.</words><words> al Fine",
        "D.C. al</words><words>Fine"}) {
    CHECK_EQ(played({half, fine, half + direction(words(w))}), "01201");
    CHECK_EQ(played({half, fine,
                     half + direction(words(w), sound("dacapo=\"yes\""))}),
             "01201");
  }
  // Not every word that begins so.
  CHECK_EQ(played({half, fine, half + direction(words("dcresc."))}), "012");

  // The coda sign itself in "To Coda" and "D.S. al Coda".
  const std::string segno = direction("<segno/>"), coda = direction("<coda/>");
  const std::string back = half + direction(words("Dal Segno al Coda"));
  CHECK_EQ(played({segno + half,
                   half + direction(words("To") + "<coda/>"), back,
                   coda + half}),
           "012013");
  CHECK_EQ(played({segno + half,
                   half + direction(words("To Coda ") + "<coda/>",
                                    sound("tocoda=\"c\"")),
                   half + direction(words("D.S. al") + "<coda/>"),
                   coda + half}),
           "012013");
  CHECK_EQ(played({segno + half,
                   half + direction("<coda/>", sound("tocoda=\"c\"")), back,
                   direction(words("Coda") + "<coda/>") + half}),
           "012013");

  // Words in one direction that do not belong together.
  CHECK_EQ(played({segno + half, half + direction(words("To Coda")), back,
                   direction(words("Presto") + "<coda/>" + words("Coda")) +
                       half}),
           "012013");
  CHECK_EQ(played({half,
                   half + direction(words("To Coda") + words("D.S. al Coda")),
                   half}),
           played({half,
                   half + direction(words("To Coda")) +
                       direction(words("D.S. al Coda")),
                   half}));

  for (const auto& w :
       {words("D.S.") + words("al\nCoda"), words("D.S. e poi") + words("Coda"),
        words("D.S.") + words("senza rep.") + words("(al Coda)")}) {
    CHECK_EQ(played({segno + half, half + direction(words("To Coda")),
                     half + direction(w), coda + half}),
             "012013");
  }

  // A segno without a sign, or on a bar line.
  const std::string dal = half + direction(words("D.S."));
  CHECK_EQ(played({half, sound("segno=\"s\"") + half, dal}), "01212");
  CHECK_EQ(played({half, "<barline location=\"left\"><segno/></barline>" + half,
                   dal}),
           "01212");
  CHECK_EQ(played({half + "<barline location=\"right\"><segno/></barline>",
                   half, dal}),
           "01212");
  CHECK_EQ(played({half, sound("dacapo=\"no\"") + half}), "01");
}

/// What is not on the note that begins to sound, or not in its usual place.
void elsewhere() {
  const auto p = of(
      {tied(note("C5", "2"), "start") +
           marked(tied(note("C5", "2"), "stop"),
                  "<fermata/><tied type=\"stop\"/>"
                  "<slide type=\"start\"/>"),
       marked(note("E5", "2"), "<slide type=\"stop\"/>") +
           marked(note("E5", "2"), "<dynamics><ff/></dynamics>")});
  CHECK_EQ(p.tones.size(), 3u);
  CHECK_EQ(p.tones[0].articulations, unsigned{Playback::fermata});
  CHECK_EQ(p.tones[0].slide, 0);
  CHECK_EQ(p.slides[0].from, 1);  // The end of the tie.
  CHECK_EQ(p.dynamics.size(), 1u);
  if (!p.dynamics.empty()) {
    CHECK_EQ(p.dynamics[0].text, "ff");
    CHECK_EQ(p.dynamics[0].measure, 1u);
    CHECK_EQ(p.dynamics[0].at, Rational(1, 4));
  }
  // On a chord it is for all the notes that end there, and is said once.
  const auto chord = of(
      {direction("<dynamics><p/></dynamics>") +
           tied(note("C5", "4", "half"), "start") +
           chordNote(tied(note("E5", "4", "half"), "start")),
       marked(tied(note("C5", "4", "half"), "stop"),
              "<fermata/><tied type=\"stop\"/><dynamics><f/></dynamics>") +
           marked(chordNote(tied(note("E5", "4", "half"), "stop")),
                  "<tied type=\"stop\"/><dynamics><f/></dynamics>"),
       direction("<dynamics><mp/></dynamics>") + note("C5", "4", "half")});
  CHECK_EQ(chord.tones.at(0).articulations, unsigned{Playback::fermata});
  CHECK_EQ(chord.tones.at(1).articulations, unsigned{Playback::fermata});
  std::string loudness;
  for (const auto& d : chord.dynamics) loudness += d.text + " ";
  CHECK_EQ(loudness, "p f mp ");

  // A tempo that is not just a number.
  const auto about = of({direction("<metronome><beat-unit>quarter</beat-unit>"
                                   "<per-minute>ca. 120-132</per-minute>"
                                   "</metronome>") +
                         note("C5", "4", "half")});
  CHECK_EQ(about.tempos.size(), 1u);
  CHECK(about.tempos.empty() || about.tempos[0].bpm == 120);

  const auto louder = of({direction("<words>piu forte</words>",
                                    "<sound dynamics=\"100\"/>") +
                          note("C5", "4", "half")});
  CHECK_EQ(louder.dynamics.size(), 1u);
  CHECK(louder.dynamics.empty() || louder.dynamics[0].text.empty());

  std::string cue = note("C5", "4", "half");
  cue.insert(cue.find("<pitch>"), "<cue/>");
  CHECK(of({cue}).tones.empty());

  const std::string pair =
      "<time-modification><actual-notes>2</actual-notes><normal-notes>1"
      "</normal-notes></time-modification>";
  const auto half = [&](const char* what, const char* type) {
    N n = marked(note(what, "2", "half"),
                 "<ornaments><tremolo type=\"" + std::string(type) +
                     "\">3</tremolo></ornaments>");
    n.afterType = pair;
    return n;
  };
  const auto tremolo = of({half("C5", "start") + half("E5", "stop")});
  CHECK_EQ(tremolo.alternations.size(), 1u);
  CHECK(!tremolo.tones.at(0).tuplet);
  // One without the other is repeated on its own.
  const auto alone = of({half("C5", "start") + note("E5", "2")});
  CHECK(alone.alternations.empty());
  CHECK(!alone.tones.at(0).stroke.isZero());
  CHECK(alone.tones.at(1).stroke.isZero());

  std::string slurred = note("C5", "4", "half");
  slurred.insert(slurred.rfind("</note>"),
                 "<lyric><syllabic>end</syllabic><text>a</text><elision/>"
                 "<syllabic>begin</syllabic><text>b</text></lyric>");
  CHECK_EQ(of({slurred}).syllables.at(0).place, Playback::Syllable::middle);
}

/// The signs for the whole score, in whatever part they are written.
void anyPart() {
  const std::string half = note("C5", "4", "half");
  const std::string end =
      "<barline location=\"right\"><ending number=\"1\" type=\"stop\"/>"
      "<repeat direction=\"backward\"/></barline>";
  const std::string first =
      "<barline location=\"left\"><ending number=\"1\" type=\"start\"/>"
      "</barline>";
  const std::string mark = direction("<rehearsal>A</rehearsal>");
  const auto p = playbackOf(scoreOfParts(
      {{half, half, mark + half},
       {mark + half, first + half + end, mark + half + direction("<words>D.C."
                                                                 "</words>")},
       {half, first + half + end, half}}));
  CHECK(p.flow[1].endings == std::vector<int>{1});
  CHECK(p.flow[1].stopsEnding);
  CHECK_EQ(p.flow[1].endsRepeat, 2);
  CHECK_EQ(p.flow[2].jump, Playback::Flow::daCapo);
  CHECK_EQ(p.sections.size(), 2u);
  if (p.sections.size() == 2) {
    CHECK_EQ(p.sections[0].measure, 0u);
    CHECK_EQ(p.sections[1].measure, 2u);
  }
}

void json() {
  const auto p = of({direction("<rehearsal>A \"\\ &#9;b</rehearsal>") +
                     note("C5", "4", "half")});
  const auto j = p.toJson();
  CHECK_EQ(count(j, "\"label\":\"A \\\"\\\\ \\u0009b\""), 1);
  CHECK_EQ(count(j, "\"tones\":[0,72,0.5,0.5,0,0,0,-1]"), 1);
  CHECK_EQ(count(j, "\"program\":null"), 1);
  CHECK_EQ(count(j, "\"flow\":[{}]"), 1);

  // Numbers, as short as they can be and no shorter.
  const auto bpm = [](double value) {
    Playback one;
    one.tempos.push_back({0, Rational(0), value});
    const auto text = one.toJson();
    const auto from = text.find("\"bpm\":") + 6;
    return text.substr(from, text.find('}', from) - from);
  };
  CHECK_EQ(bpm(120), "120");
  CHECK_EQ(bpm(0.1), "0.1");
  CHECK_EQ(bpm(-0.375), "-0.375");
  CHECK_EQ(bpm(66.05), "66.05");
  CHECK_EQ(bpm(1e-9), "0.000000001");
  for (const double v : {1 / 3.0, 1e-10, 0.9999999999, 1234567.25}) {
    CHECK_EQ(std::stod(bpm(v)), v);
  }
}

}  // namespace

int main() {
  instruments();
  tones();
  lyrics();
  directions();
  tempos();
  swings();
  strokes();
  silentGraces();
  jumps();
  elsewhere();
  anyPart();
  json();
  return report();
}
