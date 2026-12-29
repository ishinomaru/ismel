#include <cmath>

#include "scores.h"

namespace {

const Pitch kC5{'C', 0, 5};
const Pitch kF4{'F', 0, 4};
const Pitch kFs4{'F', 1, 4};

std::string slur(const std::string& type) {
  return "<slur type=\"" + type + "\" number=\"1\"/>";
}

/// The edit went through, and the model is what its written XML reads as.
NoteId done(const Score& s, const ismel::EditResult& r) {
  CHECK_EQ(r.error, EditError::none);
  const Score again = parsed(s.toXml());
  CHECK_EQ(keys(again), keys(s));
  CHECK_EQ(onsets(again), onsets(s));
  CHECK_EQ(ties(again), ties(s));
  return r.note;
}

/// The edit was refused and changed nothing.
template <typename F>
void refused(Score s, EditError why, F&& edit) {
  const std::string before = s.toXml();
  CHECK_EQ(edit(s).error, why);
  CHECK_EQ(s.toXml(), before);
}

void setPitch() {
  N first = tied(note("G4", "4", "half"), "start");
  first.afterType = "<accidental>natural</accidental>";
  auto s = score({first, tied(note("G4", "4", "half"), "stop start"),
                  tied(note("G4", "4", "half"), "stop")});
  CHECK_EQ(done(s, s.setPitch(1, kFs4)), 1);
  CHECK_EQ(keys(s), "66 66 66");
  CHECK_EQ(ties(s), "1 2 -1");
  CHECK_EQ(count(s, "<accidental>"), 0);
  CHECK_EQ(count(s, "<alter>1</alter>"), 3);

  // The same pitch keeps its accidental.
  s = score({first});
  done(s, s.setPitch(0, {'G', 0, 4}));
  CHECK_EQ(count(s, "<accidental>"), 1);

  s = score({note("C4", "4")});
  done(s, s.setPitch(0, {'B', -0.5, 3}));
  CHECK_EQ(count(s, "<alter>-0.5</alter>"), 1);
  done(s, s.setPitch(0, {'E', -1.25, 4}));
  CHECK_EQ(count(s, "<alter>-1.25</alter>"), 1);

  // Its place on the strings does not fit any more; its fingering may.
  s = score({marked(note("C4", "4"),
                    "<technical><string>5</string><fret>3</fret></technical>") +
             backup("4") +
             marked(note("D4", "4"),
                    "<technical><fingering>1</fingering><string>5</string>"
                    "</technical>")});
  done(s, s.setPitch(0, kF4));
  done(s, s.setPitch(1, kF4));
  CHECK_EQ(count(s, "<string>") + count(s, "<fret>"), 0);
  CHECK_EQ(count(s, "<notations>"), 1);
  CHECK_EQ(count(s, "<fingering>"), 1);
}

void setPitchFollowsItsOwnTie() {
  const N whole = note("C4", "4", "half");
  const std::string first = tied(whole, "start") + backup("4") +
                            inVoice(tied(whole, "start"), "2");
  const std::string second = tied(whole, "stop") + backup("4") +
                             inVoice(tied(whole, "stop"), "2");
  auto s = score({first, second});
  done(s, s.setPitch(0, kF4));
  CHECK_EQ(keys(s), "65 60 65 60");
  s = score({first, second});
  done(s, s.setPitch(3, kF4));
  CHECK_EQ(keys(s), "60 65 60 65");

  // Across staves, and from a grace note.
  s = score({inVoice(tied(whole, "start"), "1", 1),
             inVoice(tied(whole, "stop"), "1", 2)});
  done(s, s.setPitch(0, kF4));
  CHECK_EQ(keys(s), "65 65");
  s = score({tied(note("C4", ""), "start") + tied(whole, "stop")});
  done(s, s.setPitch(1, kF4));
  CHECK_EQ(keys(s), "65 65");
}

void setPitchRefusals() {
  const auto to = [](NoteId id, Pitch p) {
    return [=](Score& s) { return s.setPitch(id, p); };
  };
  const Score one = score({note("C4", "2") + note("", "2") + note("xF4", "2")});
  const std::string xml = one.toXml();
  refused(parsed(xml), EditError::noSuchNote, to(3, kC5));
  refused(parsed(xml), EditError::noSuchNote, to(-1, kC5));
  refused(parsed(xml), EditError::isRest, to(1, kC5));
  refused(parsed(xml), EditError::notPitched, to(2, kC5));
  for (const Pitch p : {Pitch{'H', 0, 4}, Pitch{'c', 0, 4}, Pitch{'C', -3, 10},
                        Pitch{'C', -1, -1}, Pitch{'A', 0, 9}, Pitch{'C', 4, 4},
                        Pitch{'C', std::nan(""), 4}}) {
    refused(parsed(xml), EditError::badPitch, to(0, p));
    refused(parsed(xml), EditError::badPitch,
            [&](Score& s) { return s.restToNote(1, p); });
    refused(parsed(xml), EditError::badPitch,
            [&](Score& s) { return s.addToChord(0, p); });
  }
  // Taken in the chord, here or where the tie leads.
  refused(score({note("C4", "2") + chordNote(note("F4", "2"))}),
          EditError::pitchInChord, to(0, kF4));
  refused(score({tied(note("C4", "4"), "start"),
                 note("F4", "4") + chordNote(tied(note("C4", "4"), "stop"))}),
          EditError::pitchInChord, to(0, kF4));
}

void deleteFromChord() {
  N head = beamed(note("C4", "2"), "begin");
  head.lyric = "la";
  head.notations = slur("start") + "<articulations><accent/></articulations>" +
                   "<technical><fret>3</fret></technical><arpeggiate/>";
  head.afterType = "<stem>up</stem>";
  N low = chordNote(tied(inVoice(note("E4", "2"), "1", 2), "start"));
  low.notations = "<technical><fret>2</fret></technical><arpeggiate/>";
  low.afterType = "<accidental>natural</accidental>";
  const N last = marked(beamed(tied(inVoice(note("E4", "2"), "1", 2), "stop"),
                               "end"),
                        slur("stop"));
  const Score original = score({head + low + last});

  // The first note: the next takes its place, with what is the chord's.
  auto s = parsed(original.toXml());
  CHECK_EQ(done(s, s.deleteNote(0)), 0);
  CHECK_EQ(keys(s), "64 64");
  CHECK_EQ(onsets(s), "0 1/4");
  CHECK_EQ(ties(s), "1 -1");
  const std::string xml = s.noteXml(0);
  CHECK_EQ(count(xml, "<chord/>"), 0);
  CHECK_EQ(count(xml, "<text>la</text>"), 1);
  CHECK_EQ(count(xml, "<beam number=\"1\">begin</beam>"), 1);
  CHECK_EQ(count(xml, "<slur"), 1);
  CHECK_EQ(count(xml, "<articulations><accent/></articulations>"), 1);
  CHECK_EQ(count(xml, "<stem>up</stem>"), 1);
  CHECK_EQ(count(xml, "<staff>2</staff>"), 1);
  CHECK_EQ(count(xml, "<fret>2</fret>"), 1);
  CHECK_EQ(count(xml, "<fret>3</fret>"), 0);
  CHECK_EQ(count(xml, "<accidental>natural</accidental>"), 1);
  CHECK_EQ(count(xml, "<notations>"), 1);
  // One note is no chord to roll.
  CHECK_EQ(count(xml, "<arpeggiate/>"), 0);

  // Another: the first stays as it is, and the tie is cut at both ends.
  s = parsed(original.toXml());
  CHECK_EQ(done(s, s.deleteNote(1)), 0);
  CHECK_EQ(keys(s), "60 64");
  CHECK_EQ(count(s, "<tie") + count(s, "<tied"), 0);
  CHECK_EQ(count(s, "<slur"), 2);
  CHECK_EQ(count(s, "<beam"), 2);

  // What the next note has of its own stays, and is not doubled.
  head.notations = "<slur type=\"start\" number=\"1\" default-x=\"3\"/>"
                   "<articulations><accent/></articulations>"
                   "<technical><fingering>4</fingering></technical>";
  N own = chordNote(beamed(note("E4", "2"), "begin"));
  own.lyric = "li";
  own.afterType = "<stem>down</stem>";
  own.notations = "<articulations><accent/></articulations>";
  s = score({head + own + last});
  done(s, s.deleteNote(0));
  const std::string kept = s.noteXml(0);
  CHECK_EQ(count(kept, "<stem>") + count(kept, "<stem>down"), 2);
  CHECK_EQ(count(kept, "<text>") + count(kept, "<text>li"), 2);
  CHECK_EQ(count(kept, "<beam"), 1);
  CHECK_EQ(count(kept, "<accent/>"), 1);
  CHECK_EQ(count(kept, "<slur"), 1);
  CHECK_EQ(count(kept, "default-x"), 0);
  CHECK_EQ(count(kept, "<fingering>"), 0);

  // The stroke through a grace chord.
  std::string slashed = note("C4", "");
  slashed.replace(slashed.find("<grace/>"), 8, "<grace slash=\"yes\"/>");
  s = score({slashed + chordNote(note("E4", "")) + note("C4", "4")});
  done(s, s.deleteNote(0));
  CHECK_EQ(count(s, "<grace slash=\"yes\"/>"), 1);

  // A drum's own instrument and head.
  N kick = note("xF4", "2");
  kick.afterDuration = "<instrument id=\"kick\"/>";
  N hat = chordNote(note("xG5", "2"));
  hat.afterDuration = "<instrument id=\"hat\"/>";
  hat.afterType = "<notehead>x</notehead>";
  s = score({kick + hat});
  done(s, s.deleteNote(0));
  CHECK_EQ(count(s, "\"kick\""), 0);
  CHECK_EQ(count(s, "\"hat\"") + count(s, "<notehead>x"), 2);

  // Three notes: the arpeggio stays, and so does the chord.
  const N rolled = marked(note("C4", "2"), "<arpeggiate/>");
  N e = rolled, g = rolled;
  e.what = "E4";
  g.what = "G4";
  s = score({rolled + chordNote(e) + chordNote(g) + note("D4", "2")});
  done(s, s.deleteNote(0));
  CHECK_EQ(keys(s), "64 67 62");
  CHECK_EQ(onsets(s), "0 0 1/4");
  CHECK_EQ(count(s, "<arpeggiate/>"), 2);
  s = score({rolled + chordNote(note("E4", "2")) + chordNote(note("G4", "2"))});
  done(s, s.deleteNote(0));
  CHECK_EQ(count(s.noteXml(0), "<arpeggiate/>"), 1);

  // A bracket goes to the ends of what is left.
  const std::string bottom = "<non-arpeggiate type=\"bottom\"/>";
  const std::string top = "<non-arpeggiate type=\"top\"/>";
  const Score bracket =
      score({marked(note("C4", "2"), bottom) + chordNote(note("E4", "2")) +
             chordNote(note("G4", "2")) +
             chordNote(marked(note("C5", "2"), top))});
  s = parsed(bracket.toXml());
  done(s, s.deleteNote(0));
  CHECK_EQ(count(s.noteXml(0), bottom) + count(s.noteXml(2), top), 2);
  s = parsed(bracket.toXml());
  done(s, s.deleteNote(3));
  CHECK_EQ(count(s.noteXml(0), bottom) + count(s.noteXml(2), top), 2);

  // Its tremolo, trill line and tuplet stay with the chord; a slide and an
  // accidental over the one note do not.
  const std::string marks =
      "<tuplet type=\"start\"/><ornaments><tremolo type=\"start\">2</tremolo>"
      "<wavy-line type=\"start\"/><accidental-mark>flat</accidental-mark>"
      "</ornaments><slide type=\"start\"/>";
  std::string stops = marks;
  for (size_t i; (i = stops.find("start")) != std::string::npos;) {
    stops.replace(i, 5, "stop");
  }
  s = score({marked(note("C4", "2"), marks) + chordNote(note("E4", "2")) +
             marked(note("D4", "2"), stops)});
  done(s, s.deleteNote(0));
  const std::string left = s.noteXml(0);
  CHECK_EQ(count(left, "<tuplet") + count(left, "<tremolo") +
               count(left, "<wavy-line"),
           3);
  CHECK_EQ(count(left, "<accidental-mark"), 0);
  CHECK_EQ(count(s, "<slide"), 0);
}

void deleteFromUnevenChord() {
  // The first note's length sets where the next one starts.
  auto s = score({note("C4", "3") + chordNote(note("E4", "1")) +
                  note("D4", "1")});
  done(s, s.deleteNote(0));
  // A hidden rest makes up the difference.
  CHECK_EQ(onsets(s), "0 1/8 3/8");
  CHECK_EQ(durations(s), "1/8 1/4 1/8");
  CHECK(s.notes()[1].isRest && !s.notes()[1].printed);
  CHECK_EQ(s.notes()[1].layer, 0);
  // One that is as long is the first instead.
  s = score({note("C4", "3") + chordNote(note("E4", "1")) +
             chordNote(note("G4", "3")) + note("D4", "1")});
  CHECK_EQ(done(s, s.deleteNote(0)), 0);
  CHECK_EQ(keys(s), "67 64 62");
  CHECK_EQ(onsets(s), "0 0 3/8");
  // The measure stays as long.
  s = score({note("C4", "6") + chordNote(note("E4", "2")), note("D4", "4")});
  done(s, s.deleteNote(0));
  CHECK_EQ(lengths(s), "3/4 1/2");
  s = score({note("C4", "0.6667") + chordNote(note("E4", "2")) +
             chordNote(note("G4", "1")) + note("D4", "1")});
  done(s, s.deleteNote(0));
  CHECK_EQ(onsets(s), "0 0 1/12");
}

void deleteGlissando() {
  const std::string stop = "<glissando type=\"stop\" number=\"1\"/>";
  const Score original =
      score({note("C4", "2") +
             chordNote(marked(note("E4", "2"),
                              "<glissando type=\"start\" number=\"1\"/>")) +
             marked(note("G4", "2"), stop)});
  for (const NoteId id : {1, 2}) {
    auto s = parsed(original.toXml());
    done(s, s.deleteNote(id));
    CHECK_EQ(count(s, "<glissando"), 0);
    CHECK_EQ(count(s, "<notations"), 0);
  }
}

void deleteToRest() {
  N middle = beamed(tied(note("C4", "1", "eighth"), "stop start"), "continue");
  middle.lyric = "a";
  middle.notations =
      "<tuplet type=\"start\"/><articulations><staccato/></articulations>"
      "<fermata/>";
  middle.afterDuration = "<instrument id=\"i\"/>";
  middle.afterType =
      "<accidental>natural</accidental><stem>up</stem><notehead>x</notehead>";
  auto s = score(
      {beamed(tied(note("C4", "1", "eighth"), "start"), "begin") + middle +
       beamed(tied(note("C4", "1", "eighth"), "stop"), "end") +
       note("D4", "1")});
  CHECK_EQ(done(s, s.deleteNote(1)), 1);
  CHECK_EQ(keys(s), "60 - 60 62");
  CHECK_EQ(onsets(s), "0 1/8 1/4 3/8");
  CHECK_EQ(count(s, "<tie") + count(s, "<beam"), 0);
  CHECK_EQ(s.noteXml(1),
           "<note><rest/><duration>1</duration><voice>1</voice>"
           "<type>eighth</type><notations><tuplet type=\"start\"/><fermata/>"
           "</notations></note>");

  // A tuplet keeps its bracket.
  s = score({marked(note("C4", "2"), "<tuplet type=\"start\"/>") +
             marked(note("D4", "2"), "<tuplet type=\"stop\"/>")});
  done(s, s.deleteNote(1));
  CHECK_EQ(count(s, "<tuplet"), 2);

  // A tie into two endings: all of it, or one end.
  const N whole = note("C4", "4", "half");
  const std::string end = "<barline><ending type=\"stop\"/></barline>";
  const std::string begin = "<barline><ending type=\"start\"/></barline>";
  const Score volta = score({tied(whole, "start"),
                             begin + tied(whole, "stop") + end,
                             begin + tied(whole, "stop") + end});
  s = parsed(volta.toXml());
  done(s, s.setPitch(2, kF4));
  CHECK_EQ(keys(s), "65 65 65");
  s = parsed(volta.toXml());
  done(s, s.deleteNote(0));
  CHECK_EQ(count(s, "<tie"), 0);
  s = parsed(volta.toXml());
  done(s, s.deleteNote(1));
  CHECK_EQ(ties(s), "2 -1 -1");
  done(s, s.deleteNote(2));
  CHECK_EQ(count(s, "<tie"), 0);

  // An unpitched note's tie.
  s = score({tied(note("xF4", "2"), "start") + tied(note("xF4", "2"), "stop")});
  done(s, s.deleteNote(0));
  CHECK_EQ(count(s, "<tie"), 0);

  refused(score({note("", "4")}), EditError::isRest,
          [](Score& x) { return x.deleteNote(0); });
  refused(score({note("", "4")}), EditError::noSuchNote,
          [](Score& x) { return x.deleteNote(1); });
}

void beamGroups() {
  const auto beams = [](const Score& s) {
    return list(s, [&](const Note& n) {
      return count(s.noteXml(n.id), "<beam");
    });
  };
  const auto e = [](const std::string& beam, int staff = 0) {
    return inVoice(beamed(note("C4", "1", "eighth"), beam), "1", staff);
  };
  const auto g = [](const std::string& beam) {
    return beamed(note("D4", "", "16th"), beam);
  };
  // Only its own group.
  auto s = score({e("begin") + e("end") + e("begin") + e("end")});
  done(s, s.deleteNote(2));
  CHECK_EQ(beams(s), "1 1 0 0");
  s = score({e("begin") + e("end") + e("begin") + e("end")});
  done(s, s.deleteNote(1));
  CHECK_EQ(beams(s), "0 0 1 1");

  // Groups that never end or begin take no others with them.
  s = score({e("begin") + e("continue") + e("begin") + e("end")});
  done(s, s.deleteNote(1));
  CHECK_EQ(beams(s), "0 0 1 1");
  s = score({e("begin") + e("begin") + e("end")});
  done(s, s.deleteNote(1));
  CHECK_EQ(beams(s), "1 0 0");

  // Graces beamed inside the group, and graces of their own.
  const std::string around =
      e("begin") + g("begin") + g("end") + e("continue") + e("end");
  s = score({around});
  done(s, s.deleteNote(0));
  CHECK_EQ(beams(s), "0 1 1 0 0");
  s = score({around});
  done(s, s.deleteNote(1));
  CHECK_EQ(beams(s), "1 0 1 1");

  // Across staves, with another voice in between and a rest under the beam.
  s = score({e("begin", 1) + e("continue", 2) + inVoice(note("", "1"), "1", 1) +
             e("end", 1) + backup("4") + inVoice(e("begin"), "2", 1) +
             inVoice(e("end"), "2", 1)});
  done(s, s.deleteNote(3));
  CHECK_EQ(beams(s), "0 0 0 0 1 1");

  // Past a note made of a rest under the beam.
  s = score({e("begin") + note("", "1", "eighth") + e("end")});
  done(s, s.restToNote(1, kC5));
  done(s, s.deleteNote(0));
  CHECK_EQ(beams(s), "0 0 0");

  // Every note of a chord under it.
  s = score({e("begin") + e("continue") + chordNote(e("continue")) + e("end")});
  done(s, s.deleteNote(0));
  CHECK_EQ(beams(s), "0 0 0 0");
}

/// Which notes hold a slur's start or stop: "s", "e", "." for neither.
std::string slurs(const Score& s) {
  std::string out;
  for (const Note& n : s.notes()) {
    const std::string xml = s.noteXml(n.id);
    const bool start = count(xml, slur("start"));
    const bool stop = count(xml, slur("stop"));
    out += start && stop ? "b" : start ? "s" : stop ? "e" : ".";
  }
  return out;
}

void slursCloseIn() {
  const N s1 = marked(note("C4", "1"), slur("start"));
  const N s2 = marked(note("C4", "1"), slur("stop"));
  const N n = note("D4", "1");
  const auto after = [](const std::vector<std::string>& m, NoteId id) {
    auto s = score(m);
    const auto r = s.deleteNote(id);
    CHECK_EQ(r.error, EditError::none);
    return slurs(s);
  };
  CHECK_EQ(after({s1 + n + n + s2}, 0), ".s.e");
  CHECK_EQ(after({s1 + n + n + s2}, 3), "s.e.");
  // Past a rest and over the bar line.
  CHECK_EQ(after({n + n + n + s1, note("", "1") + n + s2}, 3), ".....se");
  // Nothing left to slur.
  CHECK_EQ(after({n + s1 + s2 + n}, 1), "....");
  CHECK_EQ(after({s1 + note("", "2") + s2}, 2), "...");
  // Not onto a note of another voice.
  CHECK_EQ(after({s1 + s2 + backup("2") + inVoice(n, "2") + inVoice(n, "2")},
                 0),
           "....");
  const std::string other = inVoice(note("D4", "4"), "2");
  CHECK_EQ(after({s1 + note("", "3") + backup("4") + other, s2}, 0), "....");
  CHECK_EQ(after({s1, other + backup("4") + n + s2}, 0), "..se");
  // A start without a stop is none of this one's.
  CHECK_EQ(after({s1 + n + s1 + s2, n + s2}, 5), "s.se..");
  // One ends where another starts.
  const N both = marked(note("C4", "1"), slur("stop") + slur("start"));
  CHECK_EQ(after({s1 + n + both + n, s2}, 2), "se.se");
  CHECK_EQ(after({s1 + both + s2}, 1), "...");
  // From a grace note to its principal.
  const N grace = marked(note("D4", ""), slur("start"));
  CHECK_EQ(after({grace + s2 + n}, 0), "..");
  CHECK_EQ(after({grace + note("E4", "") + s2 + n}, 0), "se.");
  // A tuplet of graces closes in as well.
  auto tuplet = score({marked(note("C4", ""), "<tuplet type=\"start\"/>") +
                       note("D4", "") + note("E4", "") +
                       marked(note("F4", ""), "<tuplet type=\"stop\"/>") + n});
  done(tuplet, tuplet.deleteNote(3));
  CHECK_EQ(count(tuplet.noteXml(2), "<tuplet type=\"stop\"/>"), 1);
  // Two voices each with slur 1.
  CHECK_EQ(after({s1 + s2 + backup("2") + inVoice(s1, "2") + inVoice(s2, "2")},
                 0),
           "..se");

  // Voices numbered per staff, or not at all.
  const std::string low = inVoice(s1, "1", 2) + inVoice(n, "1", 2) +
                          inVoice(s2, "1", 2);
  CHECK_EQ(after({s1 + n + s2 + backup("3") + low}, 0), ".ses.e");
  CHECK_EQ(after({s1 + n + s2 + backup("3") + low}, 5), "s.ese.");
  const std::string bare = inVoice(s1, "") + inVoice(n, "") + inVoice(s2, "");
  CHECK_EQ(after({bare + backup("3") + bare}, 0), ".ses.e");
  // Its own voice's on the next staff before another voice's.
  CHECK_EQ(after({inVoice(s1, "1", 1) + backup("1") + inVoice(s1, "2", 1),
                  inVoice(n, "1", 2) + inVoice(s2, "1", 2)},
                 0),
           ".s..");
  // One ends where the next starts, across staves.
  const std::vector<std::string> crossing = {
      inVoice(s1, "1", 1),
      inVoice(marked(note("E3", "2"), slur("stop") + slur("start")), "1", 2) +
          inVoice(s2, "1", 2)};
  CHECK_EQ(after(crossing, 0), ".se");
  CHECK_EQ(after(crossing, 1), "...");
  CHECK_EQ(after(crossing, 2), "se.");
  // Into another voice, written before it.
  CHECK_EQ(after({forward("1") + n + s2 + backup("3") + inVoice(s1, "2") +
                  inVoice(n, "2")},
                 1),
           "e.s.");
  // One slur ends and one starts on different notes of a chord.
  CHECK_EQ(after({s1 + n + s1 + chordNote(s2) + s2}, 0), ".ssee");

  const auto pair = [](const std::string& type) {
    return "<ornaments><tremolo type=\"" + type + "\">2</tremolo></ornaments>";
  };
  auto s = score({marked(n, pair("start")) + marked(n, pair("stop"))});
  done(s, s.deleteNote(1));
  CHECK_EQ(count(s, "tremolo") + count(s, "notations"), 0);
  s = score({marked(n, "<ornaments><wavy-line type=\"start\"/></ornaments>") +
             marked(n, "<ornaments><wavy-line type=\"continue\"/></ornaments>") +
             marked(n, "<ornaments><wavy-line type=\"stop\"/></ornaments>")});
  done(s, s.deleteNote(2));
  CHECK_EQ(count(s, "wavy-line"), 0);
  // One over each note.
  const N trill = marked(n, "<ornaments><wavy-line type=\"start\"/>"
                            "<wavy-line type=\"stop\"/></ornaments>");
  for (const NoteId id : {0, 1}) {
    s = score({trill + trill});
    done(s, s.deleteNote(id));
    CHECK_EQ(count(s, "wavy-line type=\"start\""), 1);
    CHECK_EQ(count(s, "wavy-line type=\"stop\""), 1);
    CHECK_EQ(count(s.noteXml(id), "wavy-line"), 0);
  }

  // The notes of a tremolo are written twice as long as they are.
  const auto half = [&](const char* duration, const char* mark, int actual,
                        int normal) {
    N x = marked(note("D4", duration, "half"), pair(mark));
    x.afterType = "<time-modification><actual-notes>" + std::to_string(actual) +
                  "</actual-notes><normal-notes>" + std::to_string(normal) +
                  "</normal-notes></time-modification>";
    return x;
  };
  s = score({half("2", "start", 2, 1) + half("2", "stop", 2, 1)});
  done(s, s.deleteNote(1));
  CHECK_EQ(count(s, "<type>quarter</type>"), 2);
  CHECK_EQ(count(s, "<time-modification>"), 0);
  s = score({half("1.333333", "start", 3, 1) + half("1.333333", "stop", 3, 1)});
  done(s, s.deleteNote(0));
  CHECK_EQ(count(s, "<type>quarter</type>"), 2);
  CHECK_EQ(count(s, "<normal-notes>2</normal-notes>"), 2);
}

/// The measure stays as long when the note goes that alone was.
void deleteLongest() {
  auto s = score({note("C4", "2") + chordNote(note("E4", "4", "half")),
                  note("C4", "4", "half")},
                 {"<time><beats>3</beats><beat-type>4</beat-type></time>", ""});
  const std::string before = lengths(s);
  CHECK_EQ(done(s, s.deleteNote(1)), 0);
  CHECK_EQ(lengths(s), before);
  CHECK_EQ(s.notes()[0].duration, Rational(1, 4));
}

void deleteGrace() {
  auto s = score({tied(note("C4", "", "16th"), "start") +
                  tied(note("C4", "4", "half"), "stop")});
  const auto r = s.deleteNote(0);
  CHECK(r);
  CHECK_EQ(r.note, ismel::kNoNote);
  CHECK_EQ(keys(s), "60");
  CHECK_EQ(count(s, "<tie"), 0);
}

void restToNote() {
  const auto value = [](const Score& s, NoteId id) {
    const std::string x = s.noteXml(id);
    const auto at = x.find("<type>") + 6;
    return x.substr(at, x.find("</type>") - at) +
           std::string(static_cast<size_t>(count(x, "<dot/>")), '.');
  };
  const auto bar = [](const std::string& beats, const std::string& duration,
                      const std::string& type, bool whole = true) {
    std::string r = note("", duration, type);
    if (whole) r.replace(r.find("<rest/>"), 7, "<rest measure=\"yes\"/>");
    return score({r}, {"<time><beats>" + beats +
                           "</beats><beat-type>4</beat-type></time>", ""});
  };
  auto s = bar("2", "4", "");
  CHECK_EQ(done(s, s.restToNote(0, kC5)), 0);
  CHECK_EQ(keys(s), "72");
  CHECK_EQ(value(s, 0), "half");
  // Drawn as a whole rest in any signature.
  for (const bool marked : {true, false}) {
    s = bar("3", "6", "whole", marked);
    done(s, s.restToNote(0, kC5));
    CHECK_EQ(value(s, 0), "half.");
    refused(bar("5", "10", "whole", marked), EditError::noNoteValue,
            [](Score& x) { return x.restToNote(0, kC5); });
  }
  refused(bar("5", "10", ""), EditError::noNoteValue,
          [](Score& x) { return x.restToNote(0, kC5); });

  // Within the measure: the length it has, or the value it is written with.
  s = score({note("", "3", "") + note("", "0.1", "16th") + note("C4", "1")});
  done(s, s.restToNote(0, kC5));
  done(s, s.restToNote(1, kC5));
  CHECK_EQ(value(s, 0), "quarter.");
  CHECK_EQ(value(s, 1), "16th");

  N triplet = note("", "0.666667", "");
  triplet.afterType =
      "<time-modification><actual-notes>3</actual-notes>"
      "<normal-notes>2</normal-notes></time-modification>";
  s = score({triplet + note("C4", "1")});
  done(s, s.restToNote(0, kC5));
  CHECK_EQ(value(s, 0), "eighth");

  N hidden = note("", "2");
  hidden.attributes = "print-object=\"no\"";
  s = score({hidden + note("C4", "2")});
  done(s, s.restToNote(0, kC5));
  CHECK(s.notes()[0].printed);

  refused(score({note("C4", "2")}), EditError::notRest,
          [](Score& x) { return x.restToNote(0, kC5); });
}

void addToChord() {
  N first = beamed(tied(note("C4", "2"), "start"), "begin");
  first.lyric = "la";
  first.attributes = "id=\"n1\" print-object=\"no\"";
  first.afterType = "<accidental>natural</accidental><stem>up</stem>";
  first.notations = slur("start");
  auto s = score({first + chordNote(note("E4", "2")) + note("D4", "2")});
  CHECK_EQ(done(s, s.addToChord(0, kC5)), 2);
  CHECK_EQ(keys(s), "60 64 72 62");
  CHECK_EQ(onsets(s), "0 0 0 1/4");
  CHECK_EQ(s.noteXml(2),
           "<note><chord/><pitch><step>C</step><octave>5</octave></pitch>"
           "<duration>2</duration><voice>1</voice><type>quarter</type>"
           "<stem>up</stem></note>");
  refused(parsed(s.toXml()), EditError::pitchInChord,
          [](Score& x) { return x.addToChord(1, kC5); });
  refused(score({note("", "2") + note("xF4", "2")}), EditError::isRest,
          [](Score& x) { return x.addToChord(0, kC5); });
  refused(score({note("", "2") + note("xF4", "2")}), EditError::notPitched,
          [](Score& x) { return x.addToChord(1, kC5); });

  s = score({marked(note("C4", "4"), "<arpeggiate/>")});
  done(s, s.addToChord(0, kC5));
  CHECK_EQ(count(s, "<arpeggiate/>"), 2);
  // A grace note's chord is made of grace notes.
  s = score({note("C4", "") + note("C4", "4")});
  done(s, s.addToChord(0, kC5));
  CHECK_EQ(count(s, "<grace/><chord/>"), 1);
}

}  // namespace

int main() {
  deleteLongest();
  setPitch();
  setPitchFollowsItsOwnTie();
  setPitchRefusals();
  deleteFromChord();
  deleteFromUnevenChord();
  deleteGlissando();
  deleteToRest();
  beamGroups();
  slursCloseIn();
  deleteGrace();
  restToNote();
  addToChord();
  return report();
}
