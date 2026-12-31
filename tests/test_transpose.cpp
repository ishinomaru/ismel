// Scores moved, and written as they sound. Takes other folders of *.musicxml.

#include "ismel/transpose.h"

#include <chrono>
#include <filesystem>

#include "ismel/layout.h"
#include "ismel/playback.h"
#include "ismel/unroll.h"
#include "scores.h"

using ismel::Attributes;
using ismel::playbackOf;
using ismel::transposed;

namespace {

std::string name(const Pitch& p) {
  std::string out(1, p.step);
  for (double a = p.alter; a >= 1; --a) out += '#';
  for (double a = p.alter; a <= -1; ++a) out += 'b';
  if (p.alter != static_cast<int>(p.alter)) out += '+';
  return out + std::to_string(p.octave);
}

std::string names(const Score& s) {
  return list(s, [](const Note& n) {
    return n.pitch ? name(*n.pitch) : std::string("-");
  });
}

std::string sounding(const Score& s) {
  return list(s, [](const Note& n) {
    return n.soundingKey ? std::to_string(*n.soundingKey) : std::string("-");
  });
}

std::string transpose(int chromatic) {
  return "<transpose><chromatic>" + std::to_string(chromatic) +
         "</chromatic></transpose>";
}

Score in(const std::string& attributes, const std::vector<std::string>& m) {
  Options o;
  o.attributes = attributes;
  return score(m, o);
}

const Attributes& at(const Score& s, size_t measure, size_t part = 0) {
  return s.parts()[part].measures[measure].attributes;
}

std::string quarters(const std::vector<std::string>& pitches) {
  std::string out;
  for (const auto& p : pitches) out += note(p, "2");
  return out;
}

std::string onStaff(int staff, N n) {
  n.staff = staff;
  return n;
}

/// The names of one pitch in a key, moved.
std::string moved(const std::string& pitch, int fifths, int semitones) {
  return names(transposed(in(key(fifths), {quarters({pitch})}), {semitones, false}));
}

int movedKey(int fifths, int semitones) {
  return at(transposed(in(key(fifths), {quarters({"C4"})}), {semitones, false}), 0)
      .key->fifths;
}

void spelling() {
  CHECK_EQ(moved("C4", 0, 2), "D4");
  CHECK_EQ(moved("B4", 0, 1), "C5");
  CHECK_EQ(moved("C4", 0, -1), "B3");
  CHECK_EQ(moved("C4", 0, 12), "C5");
  CHECK_EQ(moved("C4", 0, -25), "B1");
  // By its place in the key, which the octave does not change.
  CHECK_EQ(moved("F#4", -1, 12), "F#5");
  CHECK_EQ(moved("Bb4", 0, 2), "C5");
  CHECK_EQ(moved("A#4", 0, 2), "B#4");
  CHECK_EQ(moved("Eb4", 0, 1), "Fb4");
  // Only what was double before is so afterwards.
  CHECK_EQ(moved("C#4", 0, 6), "G4");
  CHECK_EQ(moved("Gb4", 0, 1), "G4");
  CHECK_EQ(moved("F##4", 4, 2), "G##4");
  CHECK_EQ(moved("B4", 7, 0), "B4");

  CHECK_EQ(movedKey(0, 2), 2);
  CHECK_EQ(movedKey(0, 1), -5);
  CHECK_EQ(movedKey(0, 6), 6);
  CHECK_EQ(movedKey(6, 2), -4);
  CHECK_EQ(movedKey(-6, -2), 4);
  CHECK_EQ(movedKey(7, 12), 7);
  // Folded, so the notes go the same way.
  CHECK_EQ(moved("A#4", 6, 2), "C5");
  CHECK_EQ(moved("F#4", 6, 2), "Ab4");

  // A quarter tone stays one.
  std::string x = note("C4", "2");
  x.replace(x.find("<octave>"), 0, "<alter>0.5</alter>");
  const Score s = transposed(in("", {x}), {2, false});
  CHECK_EQ(s.notes()[0].pitch->step, 'D');
  CHECK_EQ(s.notes()[0].pitch->alter, 0.5);
}

void signs() {
  N flat = note("Bb4", "2");
  flat.afterType = "<accidental parentheses=\"yes\">flat</accidental>";
  Score s = transposed(in(key(0), {flat}), {2, false});
  CHECK_EQ(count(s, "<accidental parentheses=\"yes\">natural</accidental>"), 1);
  CHECK_EQ(names(s), "C5");

  // Over a trill, of the note above; under it, of the one below.
  N trill = marked(note("A4", "2"),
                   "<ornaments><trill-mark/><accidental-mark>flat"
                   "</accidental-mark><accidental-mark placement=\"below\">sharp"
                   "</accidental-mark></ornaments>");
  s = transposed(in(key(0), {trill}), {2, false});  // B, C and A#.
  CHECK_EQ(count(s, "<accidental-mark>natural</accidental-mark>"), 1);
  CHECK_EQ(count(s, "<accidental-mark placement=\"below\">sharp<"), 1);

  // The naturals for the key before.
  const std::string cancel = "<key><cancel>2</cancel><fifths>0</fifths></key>";
  CHECK_EQ(count(transposed(in(cancel, {""}), {1, false}), "<cancel>"), 0);
  CHECK_EQ(count(transposed(in(cancel, {""}), {12, false}), "<cancel>"), 1);

  // A score without a key is in C.
  s = transposed(in("", {quarters({"C4"})}), {2, false});
  CHECK_EQ(at(s, 0).key->fifths, 2);
}

void chordNames() {
  const std::string name =
      "<harmony><root><root-step text=\"X\">B</root-step>"
      "<root-alter print-object=\"no\">-1</root-alter></root><kind>major</kind>"
      "<bass><bass-step>D</bass-step></bass><frame><frame-strings>6"
      "</frame-strings></frame></harmony>";
  Score s = transposed(in(key(-1), {name + quarters({"Bb4"})}), {1, false});
  CHECK_EQ(count(s, "text="), 0);
  CHECK_EQ(count(s, "print-object"), 0);
  CHECK_EQ(count(s, "<frame>"), 0);
  CHECK_EQ(playbackOf(s).chords[0].root, 11);
  CHECK_EQ(playbackOf(s).chords[0].bass, 3);
  s = transposed(in(key(-1), {name + quarters({"Bb4"})}), {12, false});
  CHECK_EQ(count(s, "<frame>"), 1);
}

void concert() {
  // A clarinet in B flat, then one in A without a new key, then a bass one.
  const Score s = in(key(2) + transpose(-2),
                     {quarters({"E4", "F#4"}),
                      "<attributes>" + transpose(-3) + "</attributes>" +
                          quarters({"E4", "F#4"}),
                      "<attributes>" + key(2) +
                          "<transpose><chromatic>-2</chromatic>"
                          "<octave-change>-1</octave-change></transpose>"
                          "</attributes>" +
                          quarters({"E4", "F#4"})});
  const Score c = transposed(s, {0, true});
  CHECK_EQ(names(c), "D4 E4 C#4 D#4 D3 E3");
  CHECK_EQ(at(c, 0).key->fifths, 0);
  CHECK_EQ(at(c, 1).key->fifths, 5);
  CHECK_EQ(at(c, 2).key->fifths, 0);
  CHECK_EQ(count(c, "<transpose>"), 0);
  CHECK_EQ(playbackOf(c).toJson(), playbackOf(s).toJson());
  // With both, once.
  CHECK_EQ(names(transposed(s, {2, true})).substr(0, 5), "E4 F#");
  // Without, the instrument stays.
  const Score up = transposed(s, {2, false});
  CHECK_EQ(at(up, 0).key->fifths, 4);
  CHECK_EQ(count(up, "<transpose>"), 3);
  CHECK_EQ(*up.notes()[0].soundingKey, *s.notes()[0].soundingKey + 2);

  // <double/> is an octave more.
  const std::string twice = "<transpose><chromatic>0</chromatic><double/>"
                            "</transpose>";
  CHECK_EQ(names(transposed(in(twice, {quarters({"C4"})}), {0, true})), "C3");
  CHECK_EQ(count(transposed(in("", {quarters({"C4"})}), {0, true}), "<key>"), 0);
}

/// An instrument that changes within a measure, for the notes and the chord
/// names from then on, whatever is written after it.
void withinMeasure() {
  const std::string name =
      "<harmony><root><root-step>C</root-step></root><kind>major</kind>"
      "</harmony>";
  const Score s =
      in("", {name + quarters({"C4"}) + attributes(transpose(-2)) + name +
              quarters({"C4"}) + backup("4") +
              inVoice(note("C3", "2"), "2") + inVoice(note("C3", "2"), "2")});
  const auto roots = [](const Score& x) {
    std::string out;
    for (const auto& c : playbackOf(x).chords) {
      out += std::to_string(c.root) + " ";
    }
    return out;
  };
  CHECK_EQ(sounding(s), "60 58 48 46");
  CHECK_EQ(roots(s), "0 10 ");
  CHECK_EQ(sounding(in("", {quarters({"C4"}) + note("D4", "", "eighth") +
                            attributes(transpose(-2)) + quarters({"C4"})})),
           "60 62 58");
  // One staff's, written late, leaves the other's as they are.
  const auto of = [](const char* staff, int by) {
    return attributes("<transpose number=\"" + std::string(staff) +
                      "\"><chromatic>" + std::to_string(by) +
                      "</chromatic></transpose>");
  };
  const auto low = [] { return inVoice(note("C3", "1", "eighth"), "2", 2); };
  const auto high = [] { return inVoice(note("C4", "1", "eighth"), "1", 1); };
  const std::string three = high() + high() + high();
  CHECK_EQ(sounding(in("<staves>2</staves>",
                       {three + of("1", -2) + high() + backup("4") + low() +
                        of("2", -3) + low() + low() + low()})),
           "60 60 60 58 48 45 45 45");
  CHECK_EQ(sounding(in("<staves>2</staves>",
                       {high() + of("1", -2) + three + backup("4") +
                        of("2", -3) + low() + low() + low() + low()})),
           "60 58 58 58 45 45 45 45");
  const Score c = transposed(s, {0, true});
  CHECK_EQ(names(c), "C4 Bb3 C3 Bb2");
  CHECK_EQ(sounding(c), sounding(s));
  CHECK_EQ(roots(c), roots(s));
}

/// Sibelius has the octave of the tenor's clef in the pitches already.
void sibelius() {
  const auto tenor = [](const std::string& software, int octave,
                        const std::string& down = "<octave-change>-1"
                                                  "</octave-change>") {
    std::string xml =
        in("<clef><sign>G</sign><line>2</line><clef-octave-change>" +
               std::to_string(octave) + "</clef-octave-change></clef>" +
               "<transpose><chromatic>0</chromatic>" + down + "</transpose>",
           {quarters({"C4"})})
            .toXml();
    xml.insert(xml.find("<part-list>"),
               "<identification><encoding><software>" + software +
                   "</software></encoding></identification>");
    return *parsed(xml).notes()[0].soundingKey;
  };
  CHECK_EQ(tenor("Sibelius 18.7", -1), 60);
  CHECK_EQ(tenor("Sibelius 18.7", 0), 48);
  CHECK_EQ(tenor("Sibelius 18.7", -1, "<double/>"), 48);
  CHECK_EQ(tenor("Dolet 8 for Sibelius", -1), 48);

  const auto heard = [](const std::string& attributes,
                        const std::vector<std::string>& measures) {
    std::string xml = in(attributes, measures).toXml();
    xml.insert(xml.find("<part-list>"),
               "<identification><encoding><software>Sibelius 18.7</software>"
               "</encoding></identification>");
    return sounding(parsed(xml));
  };
  const auto clef = [](int octave, const std::string& number = "1") {
    return "<clef number=\"" + number + "\"><sign>G</sign><line>2</line>" +
           "<clef-octave-change>" + std::to_string(octave) +
           "</clef-octave-change></clef>";
  };
  const std::string c = quarters({"C4"}), down = transpose(-12);
  const std::string low = attributes(clef(-1)), plain = attributes(clef(0));
  // It goes with the clef, and back.
  CHECK_EQ(heard(clef(-1) + down, {c, c, plain + c, c, low + c}),
           "60 60 48 48 60");
  // A clef after the last note is for the next measure.
  CHECK_EQ(heard(clef(-1) + down, {c, c + plain, c + low, c}), "60 60 48 60");
  // Only the octave of the clef itself.
  CHECK_EQ(heard(clef(-1) + transpose(-14), {c}), "46");
  CHECK_EQ(heard(clef(1) + down, {c}), "48");
  // Of two staves, both have to have it.
  const std::string both =
      onStaff(1, note("C4", "2")) + onStaff(2, note("C4", "2"));
  const std::string two = "<staves>2</staves>" + clef(-1);
  CHECK_EQ(heard(two + clef(-1, "2") + down, {both}), "60 60");
  CHECK_EQ(heard(two + clef(0, "2") + down, {both}), "48 48");
  CHECK_EQ(heard(two + down, {both}), "48 48");
}

void stavesAndStrings() {
  // Staves in keys of their own.
  Score s = in("<key number=\"1\"><fifths>0</fifths></key>"
               "<key number=\"2\"><fifths>3</fifths></key><staves>2</staves>",
               {inVoice(note("C4", "4", "half"), "1", 1) + backup("4") +
                inVoice(note("C#4", "4", "half"), "2", 2)});
  CHECK_EQ(at(s, 0).keyFor(1)->fifths, 0);
  CHECK_EQ(at(s, 0).keyFor(2)->fifths, 3);
  s = transposed(s, {2, false});
  CHECK_EQ(at(s, 0).keyFor(1)->fifths, 2);
  CHECK_EQ(at(s, 0).keyFor(2)->fifths, 5);
  CHECK_EQ(names(s), "D4 D#4");

  // Percussion stays: by its clef, and by its instrument.
  const std::string drums = "<clef><sign>percussion</sign></clef>";
  CHECK_EQ(names(transposed(in(drums, {quarters({"C4"})}), {2, false})), "C4");
  const auto playedBy = [&](const std::string& instrument) {
    std::string xml = in(key(0), {quarters({"C4"})}).toXml();
    xml.insert(xml.find("</score-part>"),
               "<midi-instrument id=\"I\">" + instrument + "</midi-instrument>");
    return parsed(xml);
  };
  // The tenth part of a file may be on channel 10 and is no drum for it.
  const std::string tenth = "<midi-channel>10</midi-channel>";
  CHECK_EQ(names(transposed(playedBy(tenth), {2, false})), "D4");
  std::string kit = playedBy(tenth).toXml();
  kit.insert(kit.find("</attributes>"), drums);
  CHECK(playbackOf(parsed(kit)).instruments[0].percussion);
  s = transposed(playedBy(tenth + "<midi-unpitched>37</midi-unpitched>"),
                 {2, true});
  CHECK_EQ(names(s), "C4");
  CHECK_EQ(at(s, 0).key->fifths, 0);

  // A fret goes with the pitch it was for, the number of a string alone does
  // not. Written as it sounds, nothing changes on the strings.
  const auto on = [](const std::string& what) {
    return marked(note("C4", "2"), "<technical>" + what + "</technical>");
  };
  const std::string fret = on("<string>2</string><fret>1</fret>");
  CHECK_EQ(count(transposed(in("", {fret}), {2, false}), "<fret>"), 0);
  CHECK_EQ(count(transposed(in("", {fret}), {2, false}), "<string>"), 0);
  CHECK_EQ(count(transposed(in(transpose(-12), {fret}), {0, true}), "<fret>"), 1);
  CHECK_EQ(count(transposed(in("", {on("<string>2</string>")}), {2, false}),
                 "<string>"),
           1);
}

/// The fifths of the staves of each measure, "-" for no key.
std::string signatures(const Score& s, size_t part = 0) {
  std::string out;
  for (const auto& m : s.parts()[part].measures) {
    if (!out.empty()) out += " ";
    for (int staff = 1; staff <= m.attributes.staves; ++staff) {
      const auto& k = m.attributes.keyFor(staff);
      out += (staff > 1 ? "/" : "") + (k ? std::to_string(k->fifths) : "-");
    }
  }
  return out;
}

const std::string kTwoStaves =
    "<staves>2</staves><clef number=\"1\"><sign>G</sign><line>2</line></clef>";
const std::string kDrums = "<clef><sign>percussion</sign></clef>";

void tiesAcrossKeys() {
  N begin = note("F#4", "1"), end = note("F#4", "2"), next = note("F#4", "2");
  begin.tie = "start";
  end.tie = "stop";
  const Score s = in(key(6), {begin, attributes(key(0)) + std::string(end) +
                                        std::string(next)});
  const Score up = transposed(s, {2, false});
  CHECK_EQ(names(up), "Ab4 Ab4 G#4");
  CHECK_EQ(up.notes()[1].tiedFrom, 0);

  // A seam of a score written out joins it whatever it is called.
  N first = note("G#4", "1"), last = note("G#4", "1");
  first.tie = "stop";
  last.tie = "start";
  const Score loop =
      in(key(0), {first, attributes(key(6)) + std::string(last) +
                             "<barline><repeat direction=\"backward\"/></barline>"});
  const auto a = ismel::unroll(transposed(loop, {2, false}));
  const auto b = ismel::unroll(loop);
  CHECK(a && b);
  if (!a || !b) return;
  CHECK_EQ(playbackOf(a->score).tones.size(), playbackOf(b->score).tones.size());
  CHECK_EQ(a->score.notes()[2].tiedFrom, 1);
}

void trills() {
  const auto over = [](const char* pitch, const char* sign, int semitones,
                       const char* side = "above") {
    N n = marked(note(pitch, "2"),
                 std::string("<ornaments><trill-mark/><accidental-mark "
                             "placement=\"") +
                     side + "\">" + sign + "</accidental-mark></ornaments>");
    const std::string xml =
        transposed(in(key(0), {n}), {semitones, false}).toXml();
    const auto at = xml.find("<accidental-mark");
    if (at == std::string::npos) return std::string("none");
    const auto from = xml.find('>', at) + 1;
    return xml.substr(from, xml.find('<', from) - from);
  };
  CHECK_EQ(over("C4", "flat", 1), "flat-flat");  // D flat and E double flat.
  CHECK_EQ(over("G4", "flat", 1), "flat-flat");
  CHECK_EQ(over("D4", "flat", 1), "flat");  // E flat and F flat.
  CHECK_EQ(over("B4", "sharp", 2), "sharp");
  CHECK_EQ(over("C4", "sharp", 2, "below"), "double-sharp");
  CHECK_EQ(over("C4", "flat-flat", 1), "none");
}

void keysOfStaves() {
  // A part without one, beside a part with one.
  Score s = in(key(0), {quarters({"C4", "E4"})});
  std::string xml = s.toXml();
  const auto part = xml.find("<part id=");
  std::string other = xml.substr(part, xml.find("</part>") + 7 - part);
  other.replace(other.find(key(0)), key(0).size(), "");
  const auto quote = other.find('"') + 1;
  other.replace(quote, other.find('"', quote) - quote, "P9");
  xml.insert(xml.find("</part>") + 7, other);
  xml.insert(xml.find("</part-list>"),
             "<score-part id=\"P9\"><part-name>B</part-name></score-part>");
  s = transposed(parsed(xml), {2, false});
  CHECK_EQ(signatures(s, 0), "2");
  CHECK_EQ(signatures(s, 1), "2");

  // Without one at the start only, written out before or after.
  s = in("", {quarters({"C4"}),
              attributes(key(1)) + quarters({"C4"}) +
                  "<barline><repeat direction=\"backward\"/></barline>"});
  CHECK_EQ(signatures(transposed(s, {2, false})), "2 3");
  CHECK_EQ(signatures(transposed(s, {12, false})), "- 1");
  const auto after = ismel::unroll(s);
  const auto before = ismel::unroll(transposed(s, {2, false}));
  CHECK(after && before);
  if (after && before) {
    CHECK_EQ(signatures(transposed(after->score, {2, false})), "2 3 2 3");
    CHECK_EQ(signatures(before->score), "2 3 2 3");
  }

  // As far as it does move.
  CHECK_EQ(signatures(transposed(in(transpose(-2), {quarters({"C4"})}), {2, true})),
           "-");
  CHECK_EQ(signatures(transposed(in(transpose(-2), {quarters({"C4"})}), {0, true})),
           "-2");

  // An instrument taken up, with a key for only one of its staves.
  s = in(kTwoStaves + "<key number=\"1\"><fifths>0</fifths></key>"
                      "<key number=\"2\"><fifths>1</fifths></key>" +
             transpose(-2),
         {quarters({"C4"}), attributes("<key number=\"2\"><fifths>2</fifths></key>" +
                                       transpose(-3)) +
                                quarters({"C4"})});
  CHECK_EQ(signatures(transposed(s, {0, true})), "-2/-1 3/5");
  // One key, and staves that sound apart.
  s = in(kTwoStaves + key(0) +
             "<transpose number=\"2\"><chromatic>-2</chromatic></transpose>",
         {quarters({"C4"}), quarters({"C4"})});
  CHECK_EQ(signatures(transposed(s, {0, true})), "0/-2 0/-2");

  // At the end of the last measure there is no other for it.
  s = in(key(0) + transpose(-2),
         {quarters({"C4"}), attributes(transpose(-3)) + quarters({"C4"}) +
                                attributes(key(4))});
  CHECK_EQ(signatures(transposed(s, {0, true})), "-2 3");

  // One that is none of the usual ones stays as it is.
  s = in("<key><key-step>F</key-step><key-alter>1</key-alter></key>",
         {quarters({"C4"})});
  CHECK_EQ(signatures(transposed(s, {2, false})), "-");
}

void drums() {
  // Drums written as pitches sound as they did, with their own transposition.
  Score s = in(key(0) + kDrums + transpose(-12), {quarters({"C4", "D4"})});
  CHECK_EQ(sounding(s), "48 50");
  CHECK_EQ(sounding(transposed(s, {0, true})), "48 50");
  CHECK_EQ(names(transposed(s, {3, true})), "C4 D4");
  CHECK_EQ(signatures(transposed(s, {3, true})), "0");

  // On one staff of two.
  s = in(kTwoStaves + key(0) +
             "<clef number=\"2\"><sign>percussion</sign></clef>" + transpose(-2),
         {onStaff(1, note("C4", "2")) + onStaff(2, note("C5", "2"))});
  CHECK_EQ(sounding(s), "58 70");
  const Score c = transposed(s, {0, true});
  CHECK_EQ(sounding(c), "58 70");
  CHECK_EQ(names(c), "Bb3 C5");
  CHECK_EQ(signatures(c), "-2/0");
  CHECK_EQ(c.notes()[1].pitch->alter, 0);

  // With a number that is none.
  std::string empty = transpose(-2);
  empty.replace(empty.find('>'), 0, " number=\"\"");
  s = in(kTwoStaves + "<clef number=\"2\"><sign>percussion</sign></clef>" + empty,
         {onStaff(1, note("C4", "2")) + onStaff(2, note("C5", "2"))});
  CHECK_EQ(sounding(parsed(transposed(s, {0, true}).toXml())), "58 70");
  CHECK_EQ(transposed(s, {0, true}).toXml().find("number=\"\""),
           std::string::npos);

  // The chords of a part without pitches keep its transposition too.
  s = in(transpose(-2), {"<harmony><root><root-step>C</root-step></root>"
                         "<kind>major</kind></harmony><note><unpitched/>"
                         "<duration>2</duration></note>"});
  const auto root = [](const Score& x) { return playbackOf(x).chords[0].root; };
  CHECK_EQ(root(transposed(s, {0, true})), root(s));
  CHECK_EQ(root(transposed(s, {3, true})), (root(s) + 3) % 12);
}

void quarterTones() {
  for (const char* alter : {"0.5", "-0.5", "1.5", "-1.5"}) {
    std::string x = note("C4", "2");
    x.replace(x.find("<octave>"), 0,
              std::string("<alter>") + alter + "</alter>");
    const Score s = in("", {x});
    for (int by = -12; by <= 12; ++by) {
      const Score to = transposed(s, {by, false});
      CHECK_EQ(*to.notes()[0].soundingKey, *s.notes()[0].soundingKey + by);
    }
  }
}

void hostile() {
  std::string far = note("C4", "2");
  far.replace(far.find("<octave>"), 0, "<alter>1000000</alter>");
  std::string many;
  for (int i = 0; i < 20000; ++i) many += far;
  const auto start = std::chrono::steady_clock::now();
  CHECK_EQ(transposed(in(key(1000000), {many}), {1, false}).notes().size(),
           20000u);
  // For each of the drums' staves.
  std::string moves = "<staves>99</staves>";
  for (int i = 1; i <= 99; ++i) {
    moves += "<clef number=\"" + std::to_string(i) +
             "\"><sign>percussion</sign></clef>";
  }
  std::string much = transpose(-2);
  much.insert(much.find("</transpose>"), std::string(2000, ' ') + "<a/><b/>");
  for (int i = 0; i < 1000; ++i) moves += much;
  const auto xml = transposed(in(moves, {note("C4", "2")}), {0, true}).toXml();
  CHECK(xml.size() < 20000000);
  CHECK_EQ(xml.find("<a "), std::string::npos);
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(20));
}

void folder(const std::string& path) {
  const int scores = forEachScore(path, [](const std::filesystem::path& f) {
    const Score s = parsed(readFile(f.string()));
    const auto play = playbackOf(s);
    const std::string file = f.filename().string();
    const Score c = transposed(s, {0, true});
    if (playbackOf(c).toJson() != play.toJson()) {
      ++failures();
      std::cerr << file << ": sounds otherwise as it is written\n";
    }
    for (const int by : {-12, -7, -1, 1, 3, 6}) {
      const Score t = transposed(s, {by, by == 3});
      const auto moved = playbackOf(t);
      bool ok = t.notes().size() == s.notes().size() &&
                moved.tones.size() == play.tones.size();
      for (size_t i = 0; ok && i < play.tones.size(); ++i) {
        const Note& n = s.notes()[static_cast<size_t>(play.tones[i].note)];
        const Note& to = t.notes()[static_cast<size_t>(moved.tones[i].note)];
        const int d = moved.tones[i].key - play.tones[i].key;
        ok = n.id == to.id && (d == by ||
                               play.instruments[static_cast<size_t>(n.part)].percussion);
        if (!ok) std::cerr << file << " note " << n.id << " by " << d << "\n";
      }
      if (!ok) {
        ++failures();
        std::cerr << file << ": not the same by " << by << "\n";
      }
      ismel::layOut(t);
    }
  });
  std::cout << scores << " scores moved\n";
  CHECK(scores > 0);
}

/// A key that comes within a measure holds from there on.
void keyWithin() {
  const std::string to = attributes(key(5));
  const Score s = in(key(0), {note("F4", "2") + to + note("F#4", "2"),
                              note("F#4", "2") + note("C#4", "2")});
  CHECK_EQ(names(transposed(s, {-1, false})), "E4 F4 F4 C4");
}

/// What stands between the notes stays there, and the score it is of as it was.
void amongOthers() {
  const std::string chord =
      "<harmony><root><root-step>C</root-step></root>"
      "<kind>major</kind></harmony>";
  const Score s = in(key(0), {"\n <!-- a --> " + note("C4", "2") + "<?b c?>" +
                                  "<print/><unknown/>" + chord + "text" +
                                  note("D4", "2") + "<barline/>",
                              "", " <!-- d -->\n" + chord + note("E4", "4")});
  const std::string before = s.toXml();
  const Score up = transposed(s, {2, false});
  CHECK_EQ(names(up), "D4 E4 F#4");
  CHECK_EQ(count(up, "<root-step>D</root-step>"), 2);
  CHECK_EQ(count(up, "<!-- a -->") + count(up, "<?b c?>") +
               count(up, "<unknown"),
           3);
  CHECK_EQ(names(transposed(up, {-2, false})), "C4 D4 E4");
  CHECK_EQ(s.toXml(), before);
}

}  // namespace

int main(int argc, char** argv) {
  spelling();
  signs();
  chordNames();
  concert();
  withinMeasure();
  sibelius();
  stavesAndStrings();
  tiesAcrossKeys();
  trills();
  keysOfStaves();
  drums();
  quarterTones();
  keyWithin();
  amongOthers();
  hostile();
  folder(argc > 1 ? argv[1] : ISMEL_FIXTURES);
  return report();
}
