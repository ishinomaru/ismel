// Random edits, with what must hold after each: nothing else moves, the
// children stay in MusicXML's order, no mark loses its other end, and the score
// can still be laid out.
//
//   test_random_edits [folder of *.musicxml] [edits per score]

#include <algorithm>
#include <filesystem>
#include <map>
#include <random>
#include <set>

#include "pugixml.hpp"
#include "layout_checks.h"

namespace {

/// What an edit may not make worse. Counts, as files come with faults.
struct Faults {
  int order = 0;      // Children out of MusicXML's order.
  int openTies = 0;   // Tie ends that reach nothing.
  int openMarks = 0;  // Starts without a stop, or the reverse.
  int beams = 0;      // Beams that do not go begin, continue, end.
  int emptyGroups = 0;
};

const std::map<std::string, int>& childOrder() {
  static const std::map<std::string, int> order = [] {
    std::map<std::string, int> m;
    int i = 0;
    for (const char* n :
         {"grace", "cue", "chord", "pitch", "unpitched", "rest", "duration",
          "tie", "instrument", "footnote", "level", "voice", "type", "dot",
          "accidental", "time-modification", "stem", "notehead",
          "notehead-text", "staff", "beam", "notations", "lyric", "play",
          "listen"}) {
      m[n] = i++;
    }
    return m;
  }();
  return order;
}

Faults faultsOf(const Score& s) {
  Faults f;
  // By part, name and number: starts less stops.
  std::map<std::string, int> balance;
  // By part, voice, staff and grace status: whether a beam is open.
  std::map<std::string, bool> beaming;
  for (const Note& n : s.notes()) {
    if (n.tieStart && n.tiedTo == ismel::kNoNote) ++f.openTies;
    if (n.tieStop && n.tiedFrom == ismel::kNoNote) ++f.openTies;
    pugi::xml_document d;
    d.load_string(s.noteXml(n.id).c_str());
    int last = -1;
    for (const auto c : d.first_child().children()) {
      const auto rank = childOrder().find(c.name());
      if (rank == childOrder().end()) continue;
      if (rank->second < last) ++f.order;
      last = rank->second;
    }
    for (const auto& x : d.select_nodes(
             "//notations[not(*)] | //ornaments[not(*)] | //technical[not(*)]"
             " | //articulations[not(*)]")) {
      (void)x;
      ++f.emptyGroups;
    }
    for (const auto& x : d.select_nodes(
             "//slur | //tremolo | //wavy-line | //glissando | //slide | "
             "//hammer-on | //pull-off | //tuplet")) {
      const std::string type = x.node().attribute("type").value();
      const std::string key = std::to_string(n.part) + x.node().name() +
                              x.node().attribute("number").as_string("1");
      balance[key] += type == "start" ? 1 : type == "stop" ? -1 : 0;
    }
    if (n.isChord) continue;
    const std::string beam =
        d.first_child()
            .find_child_by_attribute("beam", "number", "1")
            .child_value();
    if (beam.empty()) continue;
    const std::string line = std::to_string(n.part) + "/" + n.voice + "/" +
                             (n.isGrace ? "g" : "");
    bool& open = beaming[line];
    if ((beam == "begin") == open) ++f.beams;
    open = beam != "end";
  }
  for (const auto& [key, n] : balance) f.openMarks += std::abs(n);
  return f;
}

/// Where a note stands in time and how long it lasts.
std::multiset<std::string> timing(const Score& s) {
  std::multiset<std::string> out;
  for (const Note& n : s.notes()) {
    std::ostringstream o;
    o << n.part << " " << n.measure << " " << n.staff << " " << n.voice << " "
      << n.onset << " " << n.duration;
    out.insert(o.str());
  }
  return out;
}

std::string notesOf(const Score& s) {
  return list(s, [](const Note& n) {
    std::ostringstream o;
    o << n.part << "," << n.measure << "," << n.onset << "," << n.duration
      << "," << (n.pitch ? n.pitch->midi() : -1) << "," << n.tiedTo << ","
      << n.layer;
    return o.str();
  });
}

Pitch pitchFor(int midi) {
  static const struct { char step; int alter; } kSteps[] = {
      {'C', 0}, {'C', 1}, {'D', 0},  {'E', -1}, {'E', 0},  {'F', 0},
      {'F', 1}, {'G', 0}, {'A', -1}, {'A', 0},  {'B', -1}, {'B', 0}};
  const auto& p = kSteps[midi % 12];
  return {p.step, static_cast<double>(p.alter), midi / 12 - 1};
}

struct Counts {
  int scores = 0, done = 0, refused = 0;
};

void run(const std::filesystem::path& path, int edits, Counts& counts) {
  Score s = parsed(readFile(path.string()));
  ++counts.scores;
  unsigned seed = 0;
  for (const char c : path.filename().string()) {
    seed = seed * 31 + static_cast<unsigned char>(c);
  }
  std::mt19937 gen(seed);
  Faults before = faultsOf(s);
  for (int i = 0; i < edits && !s.notes().empty(); ++i) {
    const auto id = static_cast<NoteId>(gen() % s.notes().size());
    const Note n = s.notes()[id];
    const Pitch p = pitchFor(48 + static_cast<int>(gen() % 36));
    const auto times = timing(s);
    const auto starts = s.measureStarts();
    const size_t size = s.notes().size();
    const bool inChord = s.chordOf(id).size() > 1;
    const std::string xml = s.toXml();

    const int kind = static_cast<int>(gen() % 4);
    const char* const names[] = {"setPitch", "deleteNote", "restToNote",
                                 "addToChord"};
    ismel::EditResult r;
    int added = 0;
    if (kind == 0) {
      r = s.setPitch(id, p);
    } else if (kind == 1) {
      r = s.deleteNote(id);
      added = inChord || n.isGrace ? -1 : 0;
    } else if (kind == 2) {
      r = s.restToNote(id, p);
    } else {
      r = s.addToChord(id, p);
      added = 1;
    }

    std::string wrong;
    if (!r) {
      ++counts.refused;
      if (s.toXml() != xml) wrong = "refused but changed";
    } else {
      ++counts.done;
      const Faults now = faultsOf(s);
      const auto after = timing(s);
      std::vector<std::string> moved;
      std::set_symmetric_difference(times.begin(), times.end(), after.begin(),
                                    after.end(), std::back_inserter(moved));
      if (s.notes().size() != size + static_cast<size_t>(added)) {
        wrong = "note count";
      } else if (moved.size() != (added ? 1u : 0u) && !n.isGrace) {
        wrong = "timing";
      } else if (s.measureStarts() != starts) {
        wrong = "measure starts";
      } else if (now.order > before.order) {
        wrong = "child order";
      } else if (now.openTies > before.openTies) {
        wrong = "open tie";
      } else if (now.openMarks > before.openMarks) {
        wrong = "open mark";
      } else if (now.beams > before.beams) {
        wrong = "broken beam";
      } else if (now.emptyGroups > before.emptyGroups) {
        wrong = "empty notations";
      } else if (notesOf(parsed(s.toXml())) != notesOf(s)) {
        wrong = "reads back differently";
      } else if (kind != 1 && s.notes()[r.note].pitch->midi() != p.midi()) {
        wrong = "wrong note";
      } else if (kind == 1 && !inChord && !n.isGrace &&
                 !s.notes()[r.note].isRest) {
        wrong = "no rest";
      } else if (i % 10 == 0) {
        const ismel::LayoutOptions options;
        wrong = faultOf(s, layOut(s, options), options);
      }
      before = now;
    }
    if (!wrong.empty()) {
      ++failures();
      std::cerr << path.filename().string() << " edit " << i << ": "
                << names[kind] << "(" << id << ") part " << n.part
                << " measure " << n.measure << ": " << wrong << "\n";
      const Score was = parsed(xml);
      for (NoteId k = std::max(0, id - 6);
           k < std::min<NoteId>(id + 7, static_cast<int>(size)); ++k) {
        std::cerr << (k == id ? "> " : "  ") << was.noteXml(k) << "\n";
      }
      return;
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  const std::string folder = argc > 1 ? argv[1] : ISMEL_FIXTURES;
  const int edits = argc > 2 ? std::stoi(argv[2]) : 200;
  Counts counts;
  forEachScore(folder, [&](const auto& f) { run(f, edits, counts); });
  std::cout << counts.scores << " scores, " << counts.done << " edits, "
            << counts.refused << " refused\n";
  CHECK(counts.done > 0);
  return report();
}
