// The order a score is played in, and the score written out in it. With two
// arguments, `test_unroll <folder of *.musicxml> <folder>`, compares with
// scores of the same names that something else has written out.

#include "ismel/unroll.h"

#include <algorithm>
#include <filesystem>

#include "ismel/playback.h"
#include "marks.h"
#include "scores.h"

using ismel::Playback;
using ismel::playbackOf;
using ismel::unroll;
using ismel::Unrolled;

namespace {

// ---- The order --------------------------------------------------------------

Playback::Flow flowOf(const std::string& signs) {
  Playback::Flow f;
  std::istringstream in(signs);
  for (std::string w; in >> w;) {
    if (w == "|:") f.startsRepeat = true;
    if (w[0] == ':') f.endsRepeat = std::stoi(w.substr(2));
    if (w == "]") f.stopsEnding = true;
    if (w[0] == '[') {
      f.startsEnding = true;
      std::istringstream numbers(w.substr(1));
      for (std::string n; std::getline(numbers, n, ',');) {
        f.endings.push_back(std::stoi(n));
      }
    }
    if (w == "segno") f.segno = true;
    if (w == "coda") f.coda = true;
    if (w == "fine") f.fine = true;
    if (w == "toCoda") f.toCoda = true;
    if (w.rfind("dc", 0) == 0) f.jump = Playback::Flow::daCapo;
    if (w.rfind("ds", 0) == 0) f.jump = Playback::Flow::dalSegno;
    if (w.find("-fine") != std::string::npos) f.until = Playback::Flow::theFine;
    if (w.find("-coda") != std::string::npos) f.until = Playback::Flow::theCoda;
  }
  return f;
}

void orders() {
  std::ifstream in(std::string(ISMEL_FIXTURES) + "/orders.txt");
  std::string name, signs, expected;
  std::getline(in, name);  // What the file is.
  int cases = 0;
  while (std::getline(in, name) && std::getline(in, signs) &&
         std::getline(in, expected)) {
    ++cases;
    std::vector<Playback::Flow> flow;
    if (signs != "-") {
      std::istringstream measures(signs + "/");
      for (std::string m; std::getline(measures, m, '/');) {
        flow.push_back(flowOf(m));
      }
    }
    std::string order;
    for (const size_t m : ismel::playingOrder(flow)) {
      order += (order.empty() ? "" : " ") + std::to_string(m);
    }
    CHECK_EQ(name + ": " + (order.empty() ? "-" : order),
             name + ": " + expected);
  }
  CHECK(cases > 40);
}

// ---- Written out ------------------------------------------------------------

const std::string kForward =
    "<barline location=\"left\"><bar-style>heavy-light</bar-style>"
    "<repeat direction=\"forward\"/></barline>";
const std::string kBackward =
    "<barline location=\"right\"><bar-style>light-heavy</bar-style>"
    "<repeat direction=\"backward\"/></barline>";

std::string direction(const std::string& inside,
                      const std::string& after = "") {
  return "<direction><direction-type>" + inside + "</direction-type>" + after +
         "</direction>";
}
std::string words(const std::string& text) {
  return direction("<words>" + text + "</words>");
}
std::string ending(const std::string& number, const std::string& type) {
  return "<barline location=\"" +
         std::string(type == "start" ? "left" : "right") +
         "\"><ending number=\"" + number + "\" type=\"" + type +
         "\"/></barline>";
}
std::string half(const std::string& what) { return note(what, "4", "half"); }

Unrolled out(const std::vector<std::string>& measures) {
  auto u = unroll(score(measures));
  if (!u) {
    std::cerr << "nothing is written out\n";
    std::exit(1);
  }
  // It is a score like any other.
  CHECK_EQ(keys(parsed(u->score.toXml())), keys(u->score));
  CHECK(!unroll(u->score));
  return std::move(*u);
}

/// The XML of one measure of the first part.
std::string measureOf(const Unrolled& u, size_t m) {
  const std::string xml = u.score.toXml();
  size_t at = 0;
  for (size_t i = 0; i <= m; ++i) at = xml.find("<measure ", at) + 1;
  return xml.substr(at, xml.find("</measure>", at) - at);
}

void signs() {
  CHECK(!unroll(score({half("C4"), half("D4")})));
  const auto u = out({kForward + half("C4"), half("D4") + kBackward,
                      "<print new-system=\"yes\"/>" + half("E4")});
  CHECK_EQ(keys(u.score), "60 62 60 62 64");
  CHECK(u.measures == (std::vector<size_t>{0, 1, 0, 1, 2}));
  CHECK(u.passes == (std::vector<int>{1, 1, 2, 2, 1}));
  CHECK(u.notes == (std::vector<NoteId>{0, 1, 0, 1, 2}));
  CHECK_EQ(u.score.parts()[0].measures[2].number, "1");
  CHECK_EQ(count(u.score, "<repeat"), 0);
  CHECK_EQ(count(u.score, "<print"), 0);
  // Space stays before what still comes after the same measure.
  const std::string space =
      "<print new-system=\"yes\"><measure-layout><measure-distance>80"
      "</measure-distance></measure-layout></print>";
  const auto apart = out({half("C4"), space + kForward + half("D4") + kBackward,
                          space + half("E4")});
  CHECK(apart.measures == (std::vector<size_t>{0, 1, 1, 2}));
  for (const size_t m : {1, 2, 3}) {
    CHECK_EQ(count(measureOf(apart, m), "<measure-distance>"), m == 2 ? 0 : 1);
  }
  CHECK_EQ(count(apart.score, "new-system"), 0);
  // A tempo with a jump stays where it is.
  const auto at = out({half("C4") + direction("<words>D.C.</words>",
                                              "<offset>-2</offset>"
                                              "<sound tempo=\"90\"/>")});
  CHECK_EQ(playbackOf(at.score).tempos.at(0).at, Rational(1, 4));
  // Far too much is not written out.
  std::string many;
  for (int i = 0; i < 9000; ++i) many += words("a");
  CHECK(!unroll(score({many + half("C4") +
                       "<barline><repeat direction=\"backward\" times=\"1000\"/>"
                       "</barline>"})));
  // Nor what is little to write, but much to have in force.
  std::string all;
  for (int i = 1; i <= 100; ++i) {
    all += "<key number=\"" + std::to_string(i) + "\"><fifths>1</fifths></key>";
  }
  std::vector<std::string> empty(100, "");
  empty[0] = "<attributes>" + all + "</attributes>";
  empty[99] = "<barline><repeat direction=\"backward\" times=\"1000\"/></barline>";
  CHECK(!unroll(score(empty)));
  // Only the end has a thick line.
  CHECK_EQ(count(u.score, "<bar-style"), 1);
  CHECK_EQ(count(measureOf(u, 4), "light-heavy"), 1);
  // The signature is not said again.
  CHECK_EQ(count(u.score, "<time>"), 1);

  const auto v = out({kForward + half("C4"),
                      ending("1", "start") + half("D4") + ending("1", "stop") +
                          kBackward,
                      ending("2", "start") + half("E4") + ending("2", "stop")});
  CHECK_EQ(keys(v.score), "60 62 60 64");
  CHECK_EQ(count(v.score, "<ending"), 0);

  // What is beside a jump stays.
  const auto j =
      out({half("C4") + direction("<words>Fine</words>", "<sound fine=\"1\"/>"),
           words("dolce") + half("D4") +
               direction("<words>D.C. al Fine</words>",
                         "<sound dacapo=\"yes\" tempo=\"90\"/>") +
               "<barline><bar-style>light-heavy</bar-style></barline>"});
  CHECK_EQ(keys(j.score), "60 62 60");
  CHECK_EQ(count(j.score, "<words>"), 1);
  CHECK_EQ(count(j.score, "fine"), 0);
  CHECK_EQ(count(j.score, "dacapo"), 0);
  CHECK_EQ(count(measureOf(j, 1), "<sound tempo=\"90\"/>"), 1);
  CHECK_EQ(count(measureOf(j, 1), "bar-style"), 0);
}

void whatHolds() {
  const std::string flats = "<key><fifths>-2</fifths></key>";
  const std::string none = "<key><fifths>0</fifths></key>";
  const std::string bass = "<clef><sign>F</sign><line>4</line></clef>";
  const std::string treble = "<clef><sign>G</sign><line>2</line></clef>";
  const std::string three =
      "<time><beats>3</beats><beat-type>4</beat-type></time>";
  const auto u = out(
      {attributes(none + treble) + half("C4"), kForward + half("D4"),
       attributes("<divisions>4</divisions>" + flats + three + bass) +
           note("E4", "12", "half") + kBackward,
       note("F4", "12", "half")});
  CHECK_EQ(u.score.measureLengths()[3], Rational(1, 2));
  const auto& back = u.score.parts()[0].measures[3].attributes;
  CHECK_EQ(back.divisions, Rational(2));
  CHECK_EQ(back.key->fifths, 0);
  CHECK_EQ(back.clefs.at(1).sign, "G");
  CHECK_EQ(u.score.measureLengths()[4], Rational(3, 4));
  CHECK_EQ(u.score.parts()[0].measures[5].attributes.key->fifths, -2);
  const std::string restated = measureOf(u, 3);
  CHECK(restated.find("<divisions>") < restated.find("<key>"));
  CHECK(restated.find("<time>") < restated.find("<clef>"));

  // One staff's own key goes when all have one again.
  const auto k = out({attributes(none) + kForward + half("C4"),
                      attributes("<key number=\"2\"><fifths>3</fifths></key>") +
                          half("D4") + kBackward});
  CHECK_EQ(count(measureOf(k, 2), "<fifths>0</fifths>"), 1);
  // What the measure says itself is not said twice.
  const auto t = out({kForward + attributes(flats) + half("C4"),
                      attributes(none) + half("D4") + kBackward});
  CHECK_EQ(count(measureOf(t, 2), "<key>"), 1);

  // Tempo and swing.
  const std::string swing =
      "<sound><swing><first>2</first><second>1</second></swing></sound>";
  const auto s = out({"<sound tempo=\"100\"/>" + half("C4"),
                      kForward + half("D4"),
                      "<sound tempo=\"60\"/>" + swing + half("E4") + kBackward});
  const auto p = playbackOf(s.score);
  CHECK_EQ(p.tempos.size(), 4u);
  CHECK(p.tempos.size() == 4 && p.tempos[2].measure == 3 &&
        p.tempos[2].bpm == 100);
  CHECK_EQ(p.swings.size(), 3u);
  CHECK(p.swings.size() == 3 && p.swings[1].measure == 3 &&
        p.swings[1].first == p.swings[1].second);

  // The sign for measures like the last ends with them.
  const auto style = [](const std::string& type) {
    return attributes("<measure-style><measure-repeat type=\"" + type +
                      "\">1</measure-repeat></measure-style>");
  };
  // A jump to the first measure after them, or back to one of them.
  const std::string coda = direction("<coda/>");
  const auto c = out(
      {half("C4") + words("To Coda"), half("D4"), style("start") + half("D4"),
       words("D.C. al Coda") + half("D4"),
       style("stop") + coda + half("E4"), half("F4")});
  const auto signsOf = [&](const Unrolled& x, size_t m) {
    std::string all;
    const std::string xml = measureOf(x, m);
    for (size_t at = 0;
         (at = xml.find("<measure-repeat type=\"", at)) != std::string::npos;) {
      at = xml.find('"', at) + 1;
      all += xml.substr(at, xml.find('"', at) - at) + " ";
    }
    return all;
  };
  CHECK_EQ(signsOf(c, 4), "stop ");
  CHECK_EQ(signsOf(c, 5), "start stop ");
  const auto l = out({half("C4"), kForward + style("start") + half("C4") +
                                      kBackward,
                      style("stop") + half("D4")});
  CHECK_EQ(signsOf(l, 1), "start ");
  CHECK_EQ(signsOf(l, 2), "stop start ");
  CHECK_EQ(signsOf(l, 3), "stop ");

  // What is said for the first time later on does not hold before it.
  const std::string down = "<transpose><chromatic>-2</chromatic></transpose>";
  const auto d = out({half("C4"), attributes(down + flats) + half("C4") +
                                      words("D.C.")});
  const auto& sounding = d.score.notes();
  CHECK_EQ(sounding[1].soundingKey.value_or(0), 58);
  CHECK_EQ(sounding[2].soundingKey.value_or(0), 60);
  CHECK_EQ(d.score.parts()[0].measures[2].attributes.key->fifths, 0);
  // Said for all staves by the measure itself, and for each before it.
  const std::string each =
      "<key number=\"1\"><fifths>2</fifths></key>"
      "<key number=\"2\"><fifths>2</fifths></key>";
  const auto e = out({attributes("<key><fifths>1</fifths></key>") + half("C4") +
                          words("To Coda"),
                      attributes(each) + half("C4") + words("D.C. al Coda"),
                      attributes(flats) + coda + half("C4")});
  CHECK_EQ(e.score.parts()[0].measures[3].attributes.key->fifths, -2);
  CHECK_EQ(count(measureOf(e, 3), "<key"), 1);
  // And the other way round.
  const auto o =
      out({attributes(each) + half("C4") + words("To Coda"),
           attributes(flats) + half("C4") + words("D.C. al Coda"),
           attributes("<key number=\"1\"><fifths>3</fifths></key>") + coda +
               half("C4")});
  const std::string last = measureOf(o, 3);
  CHECK(last.find("<fifths>-2</fifths>") < last.find("<fifths>3</fifths>"));

  const auto r = out({kForward + half("C4"), style("start") + half("C4") + kBackward,
                      style("stop") + half("D4")});
  CHECK_EQ(count(measureOf(r, 2), "type=\"stop\""), 1);
  CHECK_EQ(count(measureOf(r, 4), "type=\"stop\""), 1);
}

void overTheBarLine() {
  // C is held into the first ending, but not from there back to the start, nor
  // into the second.
  const auto u =
      out({kForward + tied(note("C4", "4", "half"), "start"),
           ending("1", "start") + tied(note("C4", "4", "half"), "stop start") +
               ending("1", "stop") + kBackward,
           ending("2", "start") + half("D4") + ending("2", "stop")});
  CHECK_EQ(ties(u.score), "1 -1 -1 -1");
  CHECK_EQ(count(measureOf(u, 0), "type=\"start\""), 2);
  CHECK_EQ(count(measureOf(u, 1), "type=\"start\""), 0);
  CHECK_EQ(count(measureOf(u, 1), "type=\"stop\""), 2);
  CHECK_EQ(count(measureOf(u, 2), "<notations"), 0);
  // One that the repeat itself goes on with stays.
  const auto on = out({kForward + tied(note("C4", "4", "half"), "stop") ,
                       tied(note("C4", "4", "half"), "start") + kBackward});
  CHECK_EQ(ties(on.score), "-1 2 -1 -1");

  const auto slur = [](const std::string& type) {
    return "<slur type=\"" + type + "\"/>";
  };
  const auto s = out({kForward + marked(note("C4", "4", "half"), slur("start")),
                      ending("1", "start") +
                          marked(note("D4", "4", "half"), slur("stop")) +
                          ending("1", "stop") + kBackward,
                      ending("2", "start") + half("E4") + ending("2", "stop")});
  CHECK_EQ(count(s.score, "<slur"), 2);

  // An octave line would shift what comes after it.
  const auto line = [](const std::string& name, const std::string& type) {
    return direction("<" + name + " type=\"" + type + "\"/>");
  };
  const auto o = out({kForward + half("C4"),
                      line("octave-shift", "down") + half("D5") + kBackward,
                      half("E5") + line("octave-shift", "stop")});
  CHECK_EQ(count(measureOf(o, 1), "octave-shift type=\"stop\""), 1);
  CHECK_EQ(count(measureOf(o, 3), "octave-shift type=\"stop\""), 0);
  CHECK_EQ(count(measureOf(o, 4), "octave-shift type=\"stop\""), 1);
  // One open on both sides goes on.
  const auto shifts = [](const Unrolled& x) {
    std::string all;
    for (size_t m = 0; m < x.measures.size(); ++m) {
      const std::string xml = measureOf(x, m);
      for (size_t at = 0;
           (at = xml.find("<octave-shift type=\"", at)) != std::string::npos;) {
        at = xml.find('"', at) + 1;
        all += xml.substr(at, xml.find('"', at) - at);
        const auto size = xml.find("size=\"", at);
        if (size < xml.find('>', at)) {
          all += xml.substr(size + 6, xml.find('"', size + 6) - size - 6);
        }
        all += " ";
      }
      all += "| ";
    }
    return all;
  };
  CHECK_EQ(shifts(out({line("octave-shift", "down") + half("C5"),
                       kForward + half("D5"), half("E5") + kBackward,
                       half("F5") + line("octave-shift", "stop")})),
           "down | | | | | stop | ");
  // Two octaves are not one.
  const auto octaves = [](const std::string& type, const std::string& size) {
    return direction("<octave-shift type=\"" + type + "\" size=\"" + size +
                     "\"/>");
  };
  CHECK_EQ(shifts(out({octaves("up", "15") + half("C4"),
                       kForward + half("D4") + octaves("stop", "15"),
                       octaves("up", "8") + half("E4") + kBackward,
                       half("F4") + octaves("stop", "8")})),
           "up15 | stop15 | up8 stop8 | up15 stop15 | up8 | stop8 | ");
  // And one the jump lands in starts there.
  const auto w = out({line("wedge", "crescendo") + half("C4"),
                      kForward + half("D4"),
                      half("E4") + line("wedge", "stop") + kBackward});
  const auto wedges = playbackOf(w.score).wedges;
  CHECK_EQ(wedges.size(), 2u);
  CHECK(wedges.size() == 2 && wedges[1].measure == 3 && wedges[1].closed);
  // To the end of the measure, though the last voice is a short one.
  const auto v = out(
      {kForward + line("octave-shift", "down") + std::string(note("C5", "4", "half")) +
           "<backup><duration>4</duration></backup>" +
           inVoice(note("C4", "2"), "2") + kBackward,
       half("E5") + line("octave-shift", "stop")});
  CHECK_EQ(count(measureOf(v, 0), "<offset>2</offset>"), 1);
  // The end may be on another staff. One that never ends is not drawn out.
  const auto onStaff = [](const std::string& type, const char* staff) {
    return direction("<wedge type=\"" + type + "\"/>",
                     "<staff>" + std::string(staff) + "</staff>");
  };
  const auto x = out({onStaff("crescendo", "1") + half("C4") +
                          onStaff("stop", "2"),
                      kForward + half("D4") + kBackward});
  CHECK_EQ(playbackOf(x.score).wedges.size(), 1u);
  const auto n = out({line("wedge", "crescendo") + half("C4"),
                      kForward + half("D4") + kBackward});
  const auto open = playbackOf(n.score).wedges;
  CHECK(open.size() == 1 && !open[0].closed);
  // Open at the end of the score.
  const auto e = out({kForward + line("pedal", "start") + half("C4") + kBackward,
                      half("D4") + line("pedal", "stop"),
                      half("E4") + words("D.C. al Fine"), half("F4")});
  CHECK_EQ(count(measureOf(e, 0), "pedal type=\"stop\""), 1);
  CHECK_EQ(count(measureOf(e, 1), "pedal type=\"stop\""), 0);
}

/// Each mark and line there is, from before a repeat into its first ending:
/// what goes on from there the second time has no start.
void everyPair() {
  const std::string first = ending("1", "start");
  const std::string back = ending("1", "stop") + kBackward;
  const std::string second = ending("2", "start");
  const auto check = [&](const std::string& name, const Unrolled& u) {
    const auto xml = u.score.toXml();
    const int starts = count(xml, "<" + name + " type=\"start\"");
    if (starts == 0 || starts != count(xml, "<" + name + " type=\"stop\"")) {
      ++failures();
      std::cerr << name << " is not whole\n" << xml << "\n";
    }
  };
  for (const std::string name : ismel::kPairedMarks) {
    if (!ismel::goesOverBars(name.c_str())) continue;
    const auto mark = [&](const char* type) {
      const auto e = "<" + name + " type=\"" + type + "\"/>";
      const std::string in = name == "wavy-line" ? "ornaments"
                             : name == "hammer-on" || name == "pull-off"
                                 ? "technical"
                                 : "";
      return in.empty() ? e : "<" + in + ">" + e + "</" + in + ">";
    };
    check(name, out({marked(note("C4", "4", "half"), mark("start")),
                     first + marked(note("D4", "4", "half"), mark("stop")) +
                         back,
                     second + half("E4")}));
  }
  // From a later voice to an earlier one, within a measure.
  const auto stroke = [](const char* type) {
    return "<ornaments><tremolo type=\"" + std::string(type) +
           "\">3</tremolo></ornaments>";
  };
  check("tremolo",
        out({forward("2") + marked(note("C5", "2", "half"), stroke("stop")) +
                 backup("4") +
                 inVoice(marked(note("C4", "2", "half"), stroke("start")), "2"),
             half("D4") + kBackward}));
  for (const std::string name : ismel::kLines) {
    const auto line = [&](const char* type) {
      return direction("<" + name + " type=\"" + type + "\"/>", "");
    };
    check(name, out({line("start") + half("C4"),
                     first + half("D4") + line("stop") + back,
                     second + half("E4")}));
  }
}

void verses() {
  const auto sung = [](const std::string& what,
                       const std::vector<std::string>& lines) {
    std::string n = half(what);
    std::string lyrics;
    for (size_t i = 0; i < lines.size(); ++i) {
      if (lines[i].empty()) continue;
      lyrics += "<lyric number=\"" + std::to_string(i + 1) + "\"><text>" +
                lines[i] + "</text></lyric>";
    }
    return n.insert(n.rfind("</note>"), lyrics);
  };
  const auto u = out({kForward + sung("C4", {"one", "two"}),
                      sung("D4", {"both"}) + kBackward,
                      sung("E4", {"a", "b"})});
  const auto textIn = [](const Unrolled& x, size_t m) {
    std::string all;
    for (const NoteId id : x.score.parts()[0].measures[m].notes) {
      for (const auto& l : x.score.notes()[static_cast<size_t>(id)].lyrics) {
        all += l.number + l.text + " ";
      }
    }
    return all;
  };
  const auto textOf = [&](size_t m) { return textIn(u, m); };
  CHECK_EQ(textOf(0), "1one ");
  CHECK_EQ(textOf(1), "1both ");
  CHECK_EQ(textOf(2), "1two ");
  CHECK_EQ(textOf(3), "1both ");
  CHECK_EQ(textOf(4), "1a 2b ");
  // One without a number is the "1".
  std::string sungTwice = half("C4");
  sungTwice.insert(sungTwice.rfind("</note>"),
                   "<lyric number=\"0\"><text>a</text></lyric>"
                   "<lyric><text>b</text></lyric>");
  const auto z = out({kForward + sungTwice + kBackward});
  CHECK_EQ(z.score.notes()[1].lyrics[0].number, "0");
  CHECK_EQ(u.verses[2][0], "2");
  CHECK_EQ(u.verses[0][0] + u.verses[3][0], "");
  // A time that has no verse of its own keeps them all.
  const auto more = out(
      {kForward + sung("C4", {"a", "b"}) +
       "<barline><repeat direction=\"backward\" times=\"3\"/></barline>"});
  CHECK_EQ(textIn(more, 0) + textIn(more, 1) + textIn(more, 2), "1a 1b 1a 2b ");
  CHECK_EQ(more.verses[1][0], "2");
  CHECK_EQ(more.verses[2][0], "");
}

// ---- Beside another ---------------------------------------------------------

std::string factsOf(const Score& s) {
  std::string out;
  for (const Note& n : s.notes()) {
    std::ostringstream line;
    line << n.part << ' ' << n.measure << ' ' << n.staff << ' ' << n.onset << ' '
         << n.duration << ' ' << n.soundingKey.value_or(-1) << ' ' << n.tiedTo;
    for (const auto& l : n.lyrics) line << ' ' << l.number << l.text;
    out += line.str() + "\n";
  }
  for (const Rational& l : s.measureLengths()) out += l.toString() + "\n";
  std::string json = playbackOf(s).toJson();
  for (size_t at = 0; (at = json.find("},{", at)) != std::string::npos;) {
    json[at + 1] = '\n';
  }
  return out + json;
}

void compare(const std::string& from, const std::string& to) {
  int written = 0;
  const int scores = forEachScore(from, [&](const std::filesystem::path& f) {
    const std::string name = f.filename().string();
    const auto u = unroll(parsed(readFile(f.string())));
    const auto other = to + "/" + name;
    if (!std::filesystem::exists(other)) {
      if (u) std::cout << name << ": only here\n";
      return;
    }
    ++written;
    if (!u) {
      std::cout << name << ": only there\n";
      return;
    }
    std::istringstream a(factsOf(u->score)), b(factsOf(parsed(readFile(other))));
    int differences = 0;
    for (std::string x, y;;) {
      const bool hasX = static_cast<bool>(std::getline(a, x));
      const bool hasY = static_cast<bool>(std::getline(b, y));
      if (!hasX && !hasY) break;
      if (hasX != hasY || x != y) {
        if (++differences <= 3) {
          std::cout << name << "\n  here  "
                    << (hasX ? x : "") << "\n  there " << (hasY ? y : "")
                    << "\n";
        }
      }
    }
  });
  std::cout << scores << " scores, " << written << " written out\n";
}

/// Swing in a part that is not the first, and a slur that starts and ends on
/// one note at a seam.
void fromOneNote() {
  const std::string open = "<barline location=\"left\"><repeat direction="
                           "\"forward\"/></barline>";
  const std::string close = "<barline location=\"right\"><repeat direction="
                            "\"backward\"/></barline>";
  const std::string swing =
      "<sound><swing><first>2</first><second>1</second></swing></sound>";
  const auto u = unroll(scoreOfParts(
      {{half("C5"), open + half("C5"), half("C5") + close, half("C5")},
       {half("C5"), open + half("C5"), swing + half("C5") + close,
        half("C5")}}));
  CHECK(u);
  std::string swings;
  for (const auto& s : playbackOf(u->score).swings) {
    swings += std::to_string(s.measure) + (s.first == 2 ? "swung " : "even ");
  }
  CHECK_EQ(swings, "2swung 3even 4swung ");

  const std::string start = "<slur number=\"1\" type=\"start\"/>";
  const std::string stop = "<slur number=\"1\" type=\"stop\"/>";
  const auto cut = out({open + marked(note("C5", "2"), start) +
                            marked(note("D5", "2"), start + stop) + close,
                        marked(note("E5", "4", "half"), stop)});
  CHECK_EQ(count(cut.score, "<slur"), 6);
  // Of the first time, the D has the end alone.
  CHECK_EQ(count(measureOf(cut, 0), "type=\"start\""), 1);
  CHECK_EQ(count(measureOf(cut, 0), "type=\"stop\""), 1);
  CHECK_EQ(count(measureOf(cut, 1), "type=\"start\""), 2);

  // A trill on one note is whole each time.
  const auto trill = out(
      {open + marked(note("C5", "4", "half"),
                     "<ornaments><wavy-line type=\"start\"/>"
                     "<wavy-line type=\"stop\"/></ornaments>") + close,
       half("C5")});
  CHECK_EQ(count(trill.score, "<wavy-line"), 4);

  // What stands beside the words of a jump stays.
  const auto beside = out(
      {half("C4") + direction("<words>Fine</words>", ""),
       half("D4") + direction("<words>D.C. al Fine</words>"
                              "<words>molto rit.</words>", "")});
  CHECK_EQ(keys(beside.score), "60 62 60");
  CHECK_EQ(count(beside.score, "molto rit."), 1);

  // A verse that only the second ending has.
  const auto sung = [](const std::string& number, const std::string& text) {
    std::string n = note("C5", "4", "half");
    return n.insert(n.rfind("</note>"), "<lyric number=\"" + number +
                                            "\"><text>" + text +
                                            "</text></lyric>");
  };
  std::string both = sung("1", "a");
  both.insert(both.rfind("</note>"),
              "<lyric number=\"2\"><text>b</text></lyric>");
  const auto ended = out({both, ending("1", "start") + sung("1", "c") +
                                    ending("1", "stop") + close,
                          ending("2", "start") + sung("2", "d") +
                              ending("2", "stop")});
  CHECK_EQ(ended.verses.back().at(0), "2");
  CHECK_EQ(ended.score.notes().back().lyrics.at(0).number, "1");

  // An ending for two times has the verse of each.
  std::string three = both;
  three.insert(three.rfind("</note>"),
               "<lyric number=\"3\"><text>c</text></lyric>");
  const auto thrice = out(
      {three, ending("1", "start") + three + ending("1", "stop") + close,
       ending("2,3", "start") + three + ending("2,3", "stop") + close,
       both});
  std::string sungAs;
  for (const auto& v : thrice.verses) sungAs += v.at(0) + ".";
  // Between the dots, for each measure played.
  CHECK_EQ(sungAs, "..2.2.3.3..");
  // One that is not said to stop goes no further than its measure.
  const auto loose = out({both, ending("1", "start") + both + close,
                          ending("2", "start") + both, both});
  CHECK_EQ(loose.score.notes().back().lyrics.size(), 2u);

  // What is in pieces goes as a whole.
  const auto said = out({direction("<segno/>") + half("C5"),
                         direction("<words>To</words><coda/>") + half("C5"),
                         half("C5") + direction("<words>D.S.</words><words>"
                                                " al Coda</words>"),
                         direction("<coda/>") + half("C5")});
  CHECK_EQ(count(said.score, "<words"), 0);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3) {
    compare(argv[1], argv[2]);
    return 0;
  }
  orders();
  signs();
  whatHolds();
  overTheBarLine();
  everyPair();
  verses();
  fromOneNote();
  return report();
}
