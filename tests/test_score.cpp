#include <filesystem>

#include "scores.h"

namespace {

const std::string kTime = "<time><beats>2</beats><beat-type>4</beat-type></time>";

void chordsAndBackup() {
  const auto s = score({note("C4", "2") + chordNote(note("E4", "2")) +
                        note("D4", "2") + backup("4") +
                        inVoice(note("G4", "4", "half"), "2")});
  CHECK_EQ(onsets(s), "0 0 1/4 0");
  CHECK_EQ(lengths(s), "1/2");
  CHECK_EQ(s.parts()[0].name, "Soprano");
  CHECK_EQ(s.chordOf(1).size(), 2u);
  CHECK_EQ(s.chordOf(1)[0], 0);
  CHECK_EQ(s.chordOf(2).size(), 1u);
  CHECK(s.chordOf(99).empty());

  // A longer chord note sets the measure's length.
  CHECK_EQ(lengths(score({note("C4", "2") + chordNote(note("E4", "4"))})),
           "1/2");
}

void notatedLengths() {
  N dotted = note("C4", "3");
  dotted.afterType = "<dot/>";
  N triplet = note("D4", "1", "eighth");
  triplet.afterType =
      "<time-modification><actual-notes>3</actual-notes>"
      "<normal-notes>2</normal-notes></time-modification>";
  N twoDots = note("E4", "1", "32nd");
  twoDots.afterType = "<dot/><dot/>";
  const auto s = score({dotted + triplet + twoDots + note("F4", "1", "")});
  CHECK_EQ(list(s, [](const Note& n) {
             return n.notatedLength ? n.notatedLength->toString() : "none";
           }),
           "3/8 1/12 7/128 none");
}

std::string afterGraces(const Score& s) {
  return list(s, [](const Note& n) { return n.isAfterGrace; });
}

void graces() {
  const N grace = note("E4", "", "16th");
  auto s = score({note("C4", "2") + note("D4", "2") + grace});
  CHECK_EQ(afterGraces(s), "0 0 1");
  CHECK_EQ(onsets(s), "0 1/4 1/4");

  s = score({note("C4", "2") + grace + note("D4", "2")});
  CHECK_EQ(afterGraces(s), "0 0 0");
  CHECK_EQ(onsets(s), "0 1/4 1/4");

  // Without <voice>, a <backup> ends the run before it.
  s = score({inVoice(note("C4", "4"), "") + inVoice(grace, "") + backup("4") +
             inVoice(note("E3", "4"), "")});
  CHECK_EQ(afterGraces(s), "0 1 0");
  CHECK_EQ(onsets(s), "0 0 0");

  // A <backup> that only places a direction does not.
  s = score({note("C4", "2") + grace + backup("1") + "<direction/>" +
             forward("1") + note("E4", "2")});
  CHECK_EQ(afterGraces(s), "0 0 0");

  // A voice may cross staves.
  s = score({inVoice(note("C4", "1"), "1", 1) +
             inVoice(note("D4", "1"), "1", 2) + inVoice(grace, "1", 2) +
             inVoice(note("F4", "2"), "1", 1)});
  CHECK_EQ(afterGraces(s), "0 0 0 0");
  CHECK_EQ(list(s, [](const Note& n) { return n.layer; }), "0 0 0 0");

  // Also past a direction placed by backing up.
  s = score({inVoice(note("C4", "2"), "1", 1) +
             inVoice(note("D4", "1"), "1", 2) + backup("1") + "<direction/>" +
             forward("1") + inVoice(note("E4", "1"), "1", 1)});
  CHECK_EQ(list(s, [](const Note& n) { return n.layer; }), "0 0 0");

  // The voice number again, on the next staff: another layer.
  s = score({note("C4", "4") + grace + backup("4") +
             inVoice(note("E4", "4"), "1", 2)});
  CHECK_EQ(afterGraces(s), "0 1 0");
  CHECK_EQ(list(s, [](const Note& n) { return n.layer; }), "0 0 1");
}

void attributesInForce() {
  auto s = score({note("C4", "2") +
                  "<attributes><divisions>4</divisions></attributes>" +
                  note("D4", "4")});
  CHECK_EQ(durations(s), "1/4 1/4");

  // Written at time 0 after a <backup> is in force at the start; after the
  // notes, from the next measure.
  s = score({note("C4", "4") + backup("4") +
                 "<attributes><clef number=\"2\"><sign>F</sign><line>4</line>"
                 "</clef></attributes>" +
                 inVoice(note("D4", "4"), "2", 2) +
                 "<attributes><clef><sign>C</sign><line>3</line></clef>"
                 "</attributes>",
             note("C4", "4")});
  const auto& m = s.parts()[0].measures;
  CHECK_EQ(m[0].attributes.clefs.at(2).sign, "F");
  CHECK_EQ(m[0].attributes.staves, 1);
  CHECK_EQ(score({""}, {kTime, "<staves>2</staves>"})
               .parts()[0].measures[0].attributes.staves,
           2);
  CHECK_EQ(m[0].attributes.clefs.count(1), 0u);
  CHECK_EQ(m[1].attributes.clefs.at(1).sign, "C");
  CHECK_EQ(*m[1].attributes.clefs.at(2).line, 4);

  const auto key = [](const std::string& keys) {
    return score({note("C4", "4")}, {kTime, keys})
        .parts()[0].measures[0].attributes.key;
  };
  const auto minor =
      key("<key><fifths>-3</fifths><mode>minor</mode></key>");
  CHECK_EQ(minor->fifths, -3);
  CHECK_EQ(minor->mode, "minor");
  CHECK(!key("<key><fifths>2</fifths></key></attributes><attributes>"
             "<key><key-step>F</key-step><key-alter>1</key-alter></key>"));
}

std::string sounding(const Score& s) {
  return list(s, [](const Note& n) { return n.soundingKey.value_or(-1); });
}

void transposes() {
  auto s = score({note("C4", "4")},
                 {kTime, "<transpose><chromatic>-2</chromatic>"
                         "<octave-change>-1</octave-change></transpose>"});
  CHECK_EQ(sounding(s), "46");
  CHECK_EQ(keys(s), "60");

  const std::string two = inVoice(note("C4", "4"), "1", 1) + backup("4") +
                          inVoice(note("C4", "4"), "2", 2);
  const std::string second =
      "<transpose number=\"2\"><octave-change>-1</octave-change></transpose>";
  CHECK_EQ(sounding(score({two}, {kTime, second})), "60 48");
  // One without a number is for every staff.
  CHECK_EQ(sounding(score({two}, {kTime, second + "<transpose><chromatic>1"
                                                  "</chromatic></transpose>"})),
           "61 61");
}

void signatures() {
  const auto length = [](const std::string& time) {
    return lengths(score({""}, {time, ""}));
  };
  CHECK_EQ(length("<time><beats>3</beats><beat-type>8</beat-type>"
                  "<beats>2</beats><beat-type>4</beat-type></time>"),
           "7/8");
  CHECK_EQ(length("<time><beats>3+2</beats><beat-type>8</beat-type></time>"),
           "5/8");
  const auto s = score({note("C4", "2")}, {"<time><senza-misura/></time>", ""});
  const auto& time = s.parts()[0].measures[0].attributes.time;
  CHECK(time && time->groups.empty() && !time->length());
  CHECK_EQ(lengths(s), "1/4");
  // Beats that do not fit into one another are counted in what they all are.
  ismel::TimeSignature odd;
  odd.groups = {{"1", 3}, {"1", 4}};
  CHECK(odd.beats() && odd.beats()->count == 7 && odd.beats()->type == 12);
  CHECK(!ismel::TimeSignature{}.beats());
  ismel::TimeSignature huge;
  huge.groups = {{"1000000", 1}, {"1", 1000000}};
  CHECK(!huge.beats());
  ismel::TimeSignature primes;
  primes.groups = {{"3000", 1}, {"1", 999983}};
  CHECK(!primes.beats());
  CHECK_EQ(length("<time><beats>-4</beats><beat-type>4</beat-type></time>"),
           "0");
}

void forwards() {
  const auto length = [](const std::string& m) { return lengths(score({m})); };
  CHECK_EQ(length(note("C4", "4") + forward("2")), "1/2");
  CHECK_EQ(length(note("C4", "2") + forward("1")), "3/8");
  CHECK_EQ(length(forward("4")), "1/2");
  // Backed up over: it only placed the chord symbol.
  CHECK_EQ(length(note("C4", "1") + forward("2") + "<harmony/>" + backup("2")),
           "1/8");
  CHECK_EQ(length(note("C4", "1") + forward("1") + "<harmony/>" + forward("1") +
                  backup("2")),
           "3/8");
  // A <backup> past the start stops there.
  CHECK_EQ(onsets(score({note("C4", "2") + backup("4") + note("E4", "2")})),
           "0 0");
  // A hidden rest ending voice 1, then a shorter voice 2.
  CHECK_EQ(length(note("C4", "1") + forward("1") + backup("2") +
                  inVoice(note("E4", "1"), "2")),
           "1/4");
}

/// The children of a note in no order, and the first of two counts.
void anyOrder() {
  const auto s = score({
      "<note><staff>2</staff><lyric><text>a</text></lyric><dot/>"
      "<type>quarter</type><voice>3</voice><duration>3</duration>"
      "<notations><tied type=\"start\"/></notations>"
      "<pitch><step>D</step><octave>5</octave></pitch>"
      "<duration>1</duration><voice>4</voice><dot/>"
      "<lyric number=\"2\"><text>b</text></lyric></note>"});
  const Note& n = s.notes()[0];
  CHECK_EQ(n.staff, 2);
  CHECK_EQ(n.voice, "3");
  CHECK_EQ(n.duration.toString(), "3/8");
  CHECK(n.notatedLength && n.notatedLength->toString() == "7/16");
  CHECK(n.pitch && n.pitch->midi() == 74);
  CHECK(n.tieStart && !n.tieStop);
  CHECK_EQ(n.lyrics.size(), 2u);
  CHECK_EQ(n.lyrics[1].text, "b");
}

void addedBeats() {
  const auto lengthOf = [](const std::string& beats) {
    ismel::TimeSignature t;
    t.groups.push_back({beats, 8});
    const auto length = t.length();
    return length ? length->toString() : "none";
  };
  CHECK_EQ(lengthOf(" 2 + 2 + 3 "), "7/8");
  CHECK_EQ(lengthOf("3+"), "3/8");
  CHECK_EQ(lengthOf("+3"), "none");
  CHECK_EQ(lengthOf("3++2"), "none");
  CHECK_EQ(lengthOf("3+x"), "none");
}

void decimals() {
  const auto read = [](std::initializer_list<const char*> values,
                       const std::string& before = "") {
    std::string m = before;
    for (const char* v : values) m += note("C4", v);
    return score({m});
  };
  CHECK_EQ(durations(read({"0.3", "0.7", "0.667", "0.6667"})),
           "3/80 7/80 667/8000 1/12");
  CHECK_EQ(durations(read({"0.6666666666666666", "0.1666666666666666",
                           "0.1428571428"})),
           "1/12 1/48 1/56");
  CHECK_EQ(durations(read({"0.00001", "12345678901234567890.5", "-1", "1e3",
                           " 2 ", "+1", ".5", "2."})),
           "1/800000 0 0 0 1/4 1/8 1/16 1/4");
  CHECK_EQ(durations(read({"2.5"}, "<attributes><divisions>2.5</divisions>"
                                   "</attributes>")),
           "1/4");
  // Not read below what is written.
  const Rational divisions =
      read({"0.8308397299876"}).notes()[0].duration * Rational(8);
  CHECK(divisions >= Rational(830839729, 1000000000));
  CHECK(divisions < Rational(830839730, 1000000000));

  // Too coarse for 4/3: the measure is still as long as its signature.
  CHECK_EQ(lengths(read({"1.3333", "1.3333", "1.3333"})), "1/2");
  CHECK_EQ(lengths(read({"10080.000001", "10079.999999"},
                        "<attributes><divisions>10080</divisions>"
                        "</attributes>")),
           "1/2");

  // MIDI ticks to 6 places add up exactly.
  std::string m = "<attributes><divisions>1</divisions></attributes>";
  for (const int ticks : {421, 233, 97, 151, 59, 211, 37, 89, 173, 67, 131,
                          107, 144}) {
    std::string v = std::to_string((ticks * 2000000 / 480 + 1) / 2);
    v.insert(0, 7 - std::min<size_t>(v.size(), 7), '0');
    m += note("C4", v.insert(v.size() - 6, "."));
  }
  const auto s = score({m}, {"<time><beats>4</beats><beat-type>4</beat-type>"
                             "</time>", ""});
  CHECK_EQ(lengths(s), "1");
  CHECK_EQ(s.notes()[0].duration, Rational(421, 1920));
}

void lyrics() {
  std::string n = note("C4", "4");
  n.insert(n.rfind("</note>"),
           "<lyric number=\"2\"><syllabic>single</syllabic><text>a</text>"
           "<elision/><text>mi</text><extend/></lyric>");
  const auto s = score({n});
  const auto& l = s.notes()[0].lyrics[0];
  CHECK_EQ(l.text, "a\xE2\x80\xBFmi");
  CHECK_EQ(l.number, "2");
  CHECK_EQ(l.syllabic, "single");
  CHECK(l.extend);
}

void tiesLink() {
  const N whole = note("C4", "4", "half");
  CHECK_EQ(ties(score({tied(whole, "start"), tied(whole, "stop start"),
                       tied(whole, "stop")})),
           "1 2 -1");
  // Only <tied>.
  CHECK_EQ(ties(score({marked(whole, "<tied type=\"start\"/>"),
                       marked(whole, "<tied type=\"stop\"/>")})),
           "1 -1");

  // Two voices on one key.
  const std::string first = tied(whole, "start") + backup("4") +
                            inVoice(tied(whole, "start"), "2");
  const std::string second = tied(whole, "stop") + backup("4") +
                             inVoice(tied(whole, "stop"), "2");
  CHECK_EQ(ties(score({first, second})), "2 3 -1 -1");

  // Written the other way around, and across staves.
  CHECK_EQ(ties(score({inVoice(note("E4", "2"), "1", 1) +
                       inVoice(tied(note("C4", "2"), "stop"), "1", 1) +
                       backup("4") +
                       inVoice(tied(note("C4", "2"), "start"), "5", 2)})),
           "-1 -1 1");
  CHECK_EQ(ties(score({inVoice(tied(whole, "start"), "1", 1),
                       inVoice(tied(whole, "stop"), "1", 2)})),
           "1 -1");
  // The voice counts before the staff, and the staff before nothing.
  const auto at = [&](const std::string& tie, const std::string& voice,
                      int staff) {
    return inVoice(tied(whole, tie), voice, staff);
  };
  CHECK_EQ(ties(score({at("start", "1", 2) + backup("4") + at("start", "2", 1),
                       at("stop", "1", 1)})),
           "2 -1 -1");
  CHECK_EQ(ties(score({at("start", "3", 2) + backup("4") + at("start", "2", 1),
                       at("stop", "1", 1)})),
           "-1 2 -1");
  // A stop does not take the start that another's voice asks for.
  CHECK_EQ(ties(score({tied(whole, "start"),
                       inVoice(tied(whole, "stop"), "2") + backup("4") +
                           tied(whole, "stop")})),
           "2 -1 -1");

  // Not to a start that ends later, nor past another note of the line.
  const N half = note("C4", "2");
  CHECK_EQ(ties(score({note("", "2") + tied(half, "start") + backup("4") +
                           inVoice(tied(half, "stop"), "2"),
                       tied(whole, "stop")})),
           "-1 3 -1 -1");
  CHECK_EQ(ties(score({tied(whole, "start"), note("D4", "4"),
                       tied(whole, "stop")})),
           "-1 -1 -1");
  // Over a gap that another part's measure leaves.
  CHECK_EQ(ties(score({tied(half, "start") + backup("2") +
                           inVoice(note("E4", "4"), "2"),
                       tied(whole, "stop")})),
           "2 -1 -1");
  // Durations rounded to 3 places do not quite meet.
  CHECK_EQ(ties(score({tied(note("C4", "1.333"), "start") + backup("1.333") +
                       forward("1.334") +
                       inVoice(tied(note("C4", "1"), "stop"), "2")})),
           "1 -1");

  // Into each of two endings, written in the first part only or in all.
  const auto ending = [](const char* type) {
    return "<barline><ending number=\"1\" type=\"" + std::string(type) +
           "\"/></barline>";
  };
  auto volta = score({tied(whole, "start"),
                      ending("start") + tied(whole, "stop") + ending("stop"),
                      ending("start") + tied(whole, "stop") + ending("stop"),
                      ending("start") + tied(whole, "stop")});
  CHECK_EQ(ties(volta), "1 -1 -1 -1");
  CHECK_EQ(list(volta, [](const Note& n) { return n.tiedFrom; }), "-1 0 0 0");
  // Endings apart are not a run.
  volta = score({tied(whole, "start"),
                 ending("start") + tied(whole, "stop") + ending("stop"), whole,
                 ending("start") + tied(whole, "stop")});
  CHECK_EQ(list(volta, [](const Note& n) { return n.tiedFrom; }), "-1 0 -1 -1");

  // Never in a loop: a note shorter than the tolerance, and one written
  // before the one it follows in time.
  const auto tick = score({"<attributes><divisions>960</divisions>"
                           "</attributes>" + note("D4", "1919") +
                               tied(note("C4", "1"), "stop start"),
                           tied(note("C4", "1920"), "stop")});
  CHECK_EQ(ties(tick), "-1 2 -1");
  CHECK_EQ(ties(score({forward("2") + tied(half, "stop start") + backup("4") +
                       tied(half, "stop start")})),
           "-1 0");

  // From a grace note, before its principal and after.
  const N g = note("C4", "");
  CHECK_EQ(ties(score({tied(g, "start") + tied(g, "stop start") +
                       tied(whole, "stop")})),
           "1 2 -1");
  CHECK_EQ(ties(score({tied(g, "stop start") + tied(whole, "stop")})), "1 -1");
  CHECK_EQ(ties(score({note("D4", "4") + tied(g, "start"),
                       tied(whole, "stop")})),
           "-1 2 -1");
  CHECK_EQ(ties(score({tied(note("xF4", "4"), "start"),
                       tied(note("xF4", "4"), "stop")})),
           "1 -1");
  // An unpitched note is no pitched one's tie.
  CHECK_EQ(ties(score({tied(note("xF4", "4"), "start"),
                       tied(note("F4", "4"), "stop")})),
           "-1 -1");
}

void refusals() {
  const auto error = [](const std::string& xml) {
    std::string e;
    CHECK(!Score::parse(xml, &e));
    return e;
  };
  CHECK_EQ(error("<score-timewise/>"), "not partwise MusicXML: <score-timewise>");
  CHECK(!error("").empty());
  CHECK(!error("<score-partwise><part>").empty());
  std::string deep = "<score-partwise>";
  for (int i = 0; i < 100000; ++i) deep += "<a>";
  for (int i = 0; i < 100000; ++i) deep += "</a>";
  CHECK_EQ(error(deep + "</score-partwise>"), "nested too deeply");

  CHECK_EQ(error("<?xml version=\"1.0\" encoding=\"Shift_JIS\"?>"
                 "<score-partwise><a>\x82\xa0</a></score-partwise>"),
           "unsupported encoding");
  CHECK_EQ(error("<score-partwise><a>\xe3\x81</a></score-partwise>"),
           "unsupported encoding");

  // What is in force is copied into each measure, so it stays small.
  std::string clefs = "<transpose number=\"101\"/><key><fifths>1</fifths>"
                      "<mode>" + std::string(1000, 'x') + "</mode></key>";
  for (int i = 0; i < 1000; ++i) {
    clefs += "<clef number=\"" + std::to_string(i) +
             "\"><sign>G</sign></clef>";
  }
  const auto huge = score({""}, {kTime, clefs});
  const auto& in = huge.parts()[0].measures[0].attributes;
  CHECK_EQ(in.clefs.size(), 100u);
  CHECK_EQ(in.transpose.size(), 0u);
  CHECK_EQ(in.key->mode, "");

  // Nonsense values are read past.
  const auto s = score({"<note><pitch><step>H</step><octave>4</octave></pitch>"
                        "</note><note><pitch><step>C</step>"
                        "<alter>99999999999</alter><octave>4</octave></pitch>"
                        "</note><note/>"});
  CHECK_EQ(keys(s), "- - -");
}

void writing() {
  CHECK_EQ(score({note("C4", "4")}).noteXml(0), std::string(note("C4", "4")));
  CHECK_EQ(score({note("C4", "4")}).noteXml(1), "");

  const std::string text =
      "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\"?>"
      "<!DOCTYPE score-partwise PUBLIC \"-//Recordare//DTD MusicXML 4.0 "
      "Partwise//EN\" \"http://www.musicxml.org/dtds/partwise.dtd\">"
      "<score-partwise version=\"4.0\"><!-- c --><?x y?>\n  <credit>"
      "<credit-words> a &amp; b\t</credit-words></credit>\n"
      "<unknown a=\"1&#10;2\"><![CDATA[<x>]]></unknown></score-partwise>";
  CHECK_EQ(parsed(text).toXml(), text);

  // Written as UTF-8, and labelled so.
  const auto latin = parsed(
      "<?xml version=\"1.0\" encoding=\"ISO-8859-1\"?><score-partwise>"
      "<part-list><score-part id=\"P1\"><part-name>Fl\xF6te</part-name>"
      "</score-part></part-list><part id=\"P1\"/></score-partwise>");
  CHECK_EQ(latin.parts()[0].name, "Fl\xC3\xB6te");
  CHECK_EQ(count(latin, "encoding=\"UTF-8\""), 1);
  CHECK_EQ(parsed(latin.toXml()).parts()[0].name, "Fl\xC3\xB6te");

  int files = 0;
  for (const auto& f :
       std::filesystem::directory_iterator(ISMEL_FIXTURES)) {
    if (f.path().extension() != ".musicxml") continue;
    ++files;
    const std::string once = parsed(readFile(f.path().string())).toXml();
    CHECK(parsed(once).toXml() == once);
  }
  CHECK(files > 0);
}

/// What is not text is found wherever it stands, and mended or refused.
void brokenText() {
  const auto named = [](const std::string& attribute, const std::string& name) {
    return "<score-partwise><part-list><score-part id=\"P1\"" + attribute +
           "><part-name>" + name +
           "</part-name></score-part></part-list><part id=\"P1\"/>"
           "</score-partwise>";
  };
  // One for each byte of it.
  const std::string broken = "\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD";
  CHECK_EQ(count(parsed(named(" x=\"&#xD800;\"", "a")), "x=\"" + broken + "\""), 1);
  CHECK_EQ(parsed(named("", "&#xD800;")).parts()[0].name, broken);

  // Without a reference, in UTF-32.
  std::string wide("\xFF\xFE\0\0", 4);
  for (const char c : named("", "?")) {
    wide += c == '?' ? std::string("\0\xD8\0\0", 4)
                     : std::string{c, '\0', '\0', '\0'};
  }
  CHECK_EQ(parsed(wide).parts()[0].name, broken);

  for (int before = 0; before < 17; ++before) {
    const std::string text(static_cast<size_t>(before), 'a');
    CHECK_EQ(parsed(named("", text + "\xC3\xA9")).parts()[0].name,
             text + "\xC3\xA9");
    std::string error;
    CHECK(!Score::parse(named("", text + "\xFF"), &error));
    CHECK_EQ(error, "unsupported encoding");
  }
}

/// A part with nothing in a pickup does not make it a whole measure.
void emptyBeside() {
  CHECK_EQ(lengths(scoreOfParts({{note("C4", "2"), note("C4", "4", "half")},
                                 {"", note("C4", "4", "half")}})),
           "1/4 1/2");
  CHECK_EQ(lengths(scoreOfParts({{"", note("C4", "2")}, {"", ""}})),
           "1/2 1/4");
}

}  // namespace

int main() {
  emptyBeside();
  chordsAndBackup();
  notatedLengths();
  graces();
  attributesInForce();
  transposes();
  signatures();
  forwards();
  decimals();
  lyrics();
  anyOrder();
  addedBeats();
  tiesLink();
  refusals();
  writing();
  brokenText();
  return report();
}
