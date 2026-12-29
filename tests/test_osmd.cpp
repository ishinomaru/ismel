// The model against OpenSheetMusicDisplay's reading of the same files.
//
//   test_osmd [folder ...]
//
// checks <name>.musicxml against <name>.expected.txt (from
// tools/ir_to_expected.js) in each folder, the fixtures by default.
// The coda of `everything` is put in by hand: OpenSheetMusicDisplay reads the
// signs for the whole score in the first part only.

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>

#include "ismel/playback.h"
#include "scores.h"

namespace {

long long millionths(double v) { return std::llround(v * 1e6); }

std::string row(int part, int measure, double onset, int key, double length,
                double tied) {
  std::ostringstream out;
  out << "part " << part << " measure " << measure << " at "
      << millionths(onset) << " key " << key << " for " << millionths(length)
      << " tied " << millionths(tied);
  return out.str();
}

constexpr size_t kShown = 40;  // Differences of a file.

using Rows = std::map<std::string, int>;

struct Expected {
  std::set<int> percussion;
  std::vector<std::string> measures;
  Rows notes;
  Rows facts;  // What is played beside the notes, as text.
};

std::string measureRow(double start, double length) {
  return std::to_string(millionths(start)) + "+" +
         std::to_string(millionths(length));
}

Expected readExpected(const std::string& path) {
  Expected e;
  std::istringstream in(readFile(path));
  std::string kind;
  while (in >> kind) {
    if (kind == "percussion") {
      int part;
      in >> part;
      e.percussion.insert(part);
    } else if (kind == "measure") {
      double start, length;
      in >> start >> length;
      e.measures.push_back(measureRow(start, length));
    } else if (kind == "fact") {
      std::string fact;
      std::getline(in >> std::ws, fact);
      ++e.facts[fact];
    } else {
      int part, measure, key;
      double onset, length, tied;
      in >> part >> measure >> onset >> key >> length >> tied;
      if (!e.percussion.count(part)) {
        ++e.notes[row(part, measure, onset, key, length, tied)];
      }
    }
    if (!in) {
      std::cerr << path << ": bad row\n";
      std::exit(1);
    }
  }
  return e;
}

/// A grace note counts its written value, as OSMD has it.
Rational lengthOf(const Note& n) {
  return n.isGrace ? n.notatedLength.value_or(Rational(0)) : n.duration;
}

Rows soundingNotes(const Score& s, const std::set<int>& percussion) {
  Rows rows;
  for (const Note& n : s.notes()) {
    if (!n.soundingKey || percussion.count(n.part)) continue;
    // Sounds as part of the note it is tied from. OSMD follows a tie into
    // the first ending only.
    if (n.tiedFrom != ismel::kNoNote &&
        s.notes()[n.tiedFrom].tiedTo == n.id) {
      continue;
    }
    // OSMD leaves out a note whose playback dynamics are 0, and the start
    // of a glissando set not to play.
    const std::string xml = s.noteXml(n.id);
    if (xml.substr(0, xml.find('>')).find(" dynamics=\"0\"") !=
            std::string::npos ||
        xml.find("gliss-play=\"0\"") != std::string::npos) {
      continue;
    }
    Rational tied = lengthOf(n);
    for (NoteId t = n.tiedTo; t != ismel::kNoNote;
         t = s.notes()[t].tiedTo) {
      tied += s.notes()[t].duration;
    }
    ++rows[row(n.part, n.measure, n.onset.toDouble(), *n.soundingKey,
               lengthOf(n).toDouble(), tied.toDouble())];
  }
  return rows;
}

/// The same lines tools/ir_to_expected.js writes.
Rows factsOf(const Score& s) {
  using ismel::Playback;
  const Playback p = ismel::playbackOf(s);
  Rows rows;
  const auto add = [&](auto&&... words) {
    std::ostringstream line;
    const char* space = "";
    ((line << space << words, space = " "), ...);
    // White space as one space, as the other side has it.
    std::istringstream in(line.str());
    std::string word, fact;
    while (in >> word) fact += (fact.empty() ? "" : " ") + word;
    ++rows[fact];
  };
  const auto place = [](size_t measure, const Rational& at) {
    return std::to_string(measure) + "+" +
           std::to_string(millionths(at.toDouble()));
  };
  /// The end of a measure is the start of the next.
  const auto next = [&](size_t measure, Rational at) {
    while (measure + 1 < s.measureLengths().size() &&
           at >= s.measureLengths()[measure]) {
      at -= s.measureLengths()[measure++];
    }
    return place(measure, at);
  };
  const auto isDrum = [&](int part) {
    return p.instruments[static_cast<size_t>(part)].percussion;
  };
  const auto ref = [&](int tone) {
    const auto& t = p.tones[static_cast<size_t>(tone)];
    const Note& n = s.notes()[static_cast<size_t>(t.note)];
    return std::to_string(n.part) + ":" +
           place(static_cast<size_t>(n.measure), n.onset) + ":" +
           (isDrum(n.part) ? "x" : std::to_string(t.key));
  };
  const auto joined = [](std::vector<std::string> all, const char* by) {
    std::string out;
    for (const auto& a : all) out += (out.empty() ? "" : by) + a;
    return out.empty() ? "-" : out;
  };
  const auto refs = [&](const std::vector<int>& tones) {
    std::vector<std::string> all;
    for (const int t : tones) all.push_back(ref(t));
    std::sort(all.begin(), all.end());
    return joined(all, ",");
  };

  for (size_t i = 0; i < p.instruments.size(); ++i) {
    const auto& x = p.instruments[i];
    if (x.percussion) {
      add("instrument", i, "percussion");
    } else {
      std::ostringstream volume;
      if (x.volume) volume << *x.volume;
      add("instrument", i, x.program.value_or(0), x.bank,
          x.volume ? volume.str() : "-");
    }
  }
  static const std::vector<std::pair<unsigned, const char*>> kNames = {
      {Playback::accent, "accent"},
      {Playback::softAccent, "soft"},
      {Playback::spiccato, "spiccato"},
      {Playback::staccatissimo, "staccatissimo"},
      {Playback::staccato, "staccato"},
      {Playback::strongAccent, "strong"},
      {Playback::tenuto, "tenuto"}};
  for (size_t i = 0; i < p.tones.size(); ++i) {
    const auto& t = p.tones[i];
    if (isDrum(s.notes()[static_cast<size_t>(t.note)].part)) continue;
    std::vector<std::string> names;
    for (const auto& [bit, name] : kNames) {
      if (t.articulations & bit) names.push_back(name);
    }
    if (t.tuplet || !t.stroke.isZero() || !names.empty()) {
      add("tone", ref(static_cast<int>(i)), t.tuplet ? 1 : 0,
          millionths(t.stroke.toDouble()), joined(names, ","));
    }
    if (t.slide < 0) continue;
    const auto& x = p.slides[static_cast<size_t>(t.slide)];
    // The page plays none for <glissando>.
    if (x.glissando) continue;
    const int easing = (x.easeIn > 0 ? 1 : 0) + (x.easeOut > 0 ? 2 : 0);
    add("slide", ref(static_cast<int>(i)), x.toKey,
        x.style.empty() ? "chromatic" : x.style, easing);
  }
  for (const auto& a : p.arpeggios) {
    add("arpeggio", a.down ? "down" : "up", refs(a.notes));
  }
  for (const auto& a : p.alternations) {
    add("alternation", refs(a.first), refs(a.second));
  }
  for (const auto& g : p.graces) {
    std::vector<std::string> chords;
    for (const auto& c : g.chords) chords.push_back(refs(c));
    add("graces", g.after ? 1 : 0, g.slash ? 1 : 0,
        millionths(g.written.toDouble()), joined(chords, "/"),
        refs(g.principal),
        g.principalLength
            ? std::to_string(millionths(g.principalLength->toDouble()))
            : "-",
        g.principalTuplet ? 1 : 0);
  }
  for (const auto& x : p.syllables) {
    const int part =
        s.notes()[static_cast<size_t>(
                      p.tones[static_cast<size_t>(x.notes[0])].note)]
            .part;
    if (x.verse != p.firstVerse[static_cast<size_t>(part)]) continue;
    // The page has no words of percussion.
    if (p.instruments[static_cast<size_t>(part)].percussion) continue;
    for (const int n : x.notes) {
      add("lyric", ref(n), static_cast<int>(x.place), x.text);
    }
  }
  for (const auto& d : p.dynamics) {
    // OSMD joins what stands at one time.
    std::istringstream words(d.text);
    for (std::string word; words >> word;) {
      add("dynamic", d.part, next(d.measure, d.at), word);
    }
    if (d.sound && *d.sound > 0) {
      add("loudness", d.part, next(d.measure, d.at), millionths(std::floor(*d.sound)));
    }
  }
  for (const auto& w : p.wedges) {
    add("wedge", w.part, next(w.measure, w.at), w.louder ? "louder" : "softer");
  }
  // One in the first two measures counts from the start.
  double start = 120;
  if (!p.tempos.empty() && p.tempos[0].measure < 2) start = p.tempos[0].bpm;
  add("starts", millionths(start));
  for (const auto& t : p.tempos) {
    add("tempo", place(t.measure, t.at), millionths(t.bpm));
  }
  for (const auto& w : p.swings) {
    add("swing", w.measure, w.unit,
        std::lround(100 * w.first / (w.first + w.second)));
  }
  for (const auto& c : p.chords) {
    std::vector<std::string> degrees;
    for (const auto& d : c.degrees) {
      degrees.push_back(d.type + std::to_string(d.value) +
                        (d.alter < 0 ? "" : "+") + std::to_string(d.alter));
    }
    add("chord", place(c.measure, c.at), c.root, c.bass,
        c.kind.empty() ? "-" : c.kind, joined(degrees, ","));
  }
  for (size_t i = 0; i < p.flow.size(); ++i) {
    const auto& f = p.flow[i];
    std::vector<std::string> words;
    if (f.startsRepeat) words.push_back("repeat");
    if (f.endsRepeat) words.push_back("back" + std::to_string(f.endsRepeat));
    if (f.startsEnding) {
      std::vector<std::string> times;
      for (const int n : f.endings) times.push_back(std::to_string(n));
      words.push_back("ending" + (times.empty() ? "" : joined(times, ",")));
    }
    if (f.stopsEnding) words.push_back("endingStop");
    if (f.segno) words.push_back("segno");
    if (f.coda) words.push_back("coda");
    if (f.fine) words.push_back("fine");
    if (f.toCoda) words.push_back("toCoda");
    if (f.jump) {
      words.push_back(
          std::string(f.jump == Playback::Flow::daCapo ? "daCapo"
                                                       : "dalSegno") +
          (f.until == Playback::Flow::theFine   ? "AlFine"
           : f.until == Playback::Flow::theCoda ? "AlCoda"
                                                : ""));
    }
    if (!words.empty()) add("flow", i, joined(words, " "));
  }
  for (const auto& x : p.sections) add("section", x.measure, x.label);
  return rows;
}

/// Whether the file reads as OSMD reads it.
bool matches(const std::filesystem::path& xml) {
  auto expectedPath = xml;
  expectedPath.replace_extension(".expected.txt");
  const Expected expected = readExpected(expectedPath.string());
  const Score s = parsed(readFile(xml.string()));

  std::vector<std::string> differences;
  std::vector<std::string> measures;
  for (size_t i = 0; i < s.measureStarts().size(); ++i) {
    measures.push_back(measureRow(s.measureStarts()[i].toDouble(),
                                  s.measureLengths()[i].toDouble()));
  }
  if (measures.size() != expected.measures.size()) {
    differences.push_back(std::to_string(measures.size()) + " measures, not " +
                          std::to_string(expected.measures.size()));
  }
  for (size_t i = 0; i < std::min(measures.size(), expected.measures.size());
       ++i) {
    if (measures[i] != expected.measures[i]) {
      differences.push_back("measure " + std::to_string(i) + " is " +
                            measures[i] + ", not " + expected.measures[i]);
    }
  }
  Rows rows = soundingNotes(s, expected.percussion);
  for (const auto& [r, n] : expected.notes) rows[r] -= n;
  for (const auto& [r, n] : rows) {
    if (n) differences.push_back((n > 0 ? "extra " : "missing ") + r);
  }

  Rows facts = factsOf(s);
  for (const auto& [r, n] : expected.facts) facts[r] -= n;
  for (const auto& [r, n] : facts) {
    if (n) differences.push_back((n > 0 ? "extra " : "missing ") + r);
  }

  if (differences.empty()) return true;
  std::cerr << xml.filename().string() << ": " << differences.size()
            << " differences\n";
  for (size_t i = 0; i < std::min<size_t>(differences.size(), kShown); ++i) {
    std::cerr << "  " << differences[i] << "\n";
  }
  return false;
}

}  // namespace

int main(int argc, char** argv) {
  std::vector<std::string> folders(argv + 1, argv + argc);
  if (folders.empty()) folders.push_back(ISMEL_FIXTURES);
  for (const auto& folder : folders) {
    int files = 0;
    for (const auto& f : std::filesystem::directory_iterator(folder)) {
      auto expected = f.path();
      expected.replace_extension(".expected.txt");
      if (f.path().extension() != ".musicxml" ||
          !std::filesystem::exists(expected)) {
        continue;
      }
      ++files;
      CHECK(matches(f.path()));
    }
    std::cout << folder << ": " << files << " scores\n";
    CHECK(files > 0);
  }
  return report();
}
