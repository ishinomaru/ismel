#pragma once

#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "check.h"
#include "ismel/score.h"

using ismel::EditError;
using ismel::Note;
using ismel::NoteId;
using ismel::Pitch;
using ismel::Rational;
using ismel::Score;

namespace ismel {  // Where the checks look these up.
inline std::ostream& operator<<(std::ostream& out, const Rational& r) {
  return out << r.toString();
}
inline std::ostream& operator<<(std::ostream& out, EditError e) {
  return out << "error " << static_cast<int>(e);
}
}  // namespace ismel

/// One value as text, or several separated by spaces: what the tests compare.
template <typename F>
std::string list(const Score& s, F&& f) {
  std::ostringstream out;
  for (const Note& n : s.notes()) {
    out << (n.id ? " " : "") << f(n);
  }
  return out.str();
}

inline std::string keys(const Score& s) {
  return list(s, [](const Note& n) {
    return n.pitch ? std::to_string(n.pitch->midi()) : std::string("-");
  });
}
inline std::string onsets(const Score& s) {
  return list(s, [](const Note& n) { return n.onset; });
}
inline std::string durations(const Score& s) {
  return list(s, [](const Note& n) { return n.duration; });
}
inline std::string ties(const Score& s) {
  return list(s, [](const Note& n) { return n.tiedTo; });
}
inline std::string lengths(const Score& s) {
  std::string out;
  for (const Rational& r : s.measureLengths()) {
    out += (out.empty() ? "" : " ") + r.toString();
  }
  return out;
}

/// Times `text` occurs in the score's XML.
inline int count(const std::string& in, const std::string& text) {
  int n = 0;
  for (auto at = in.find(text); at != std::string::npos;
       at = in.find(text, at + text.size())) {
    ++n;
  }
  return n;
}
inline int count(const Score& s, const std::string& text) {
  return count(s.toXml(), text);
}

inline Score parsed(const std::string& xml) {
  std::string error;
  auto s = Score::parse(xml, &error);
  if (!s) {
    std::cerr << "cannot parse: " << error << "\n" << xml << "\n";
    std::exit(1);
  }
  return std::move(*s);
}

struct Options {
  std::string time = "<time><beats>2</beats><beat-type>4</beat-type></time>";
  std::string attributes;
};

/// One part of `measures`, 2 divisions to the quarter, in 2/4 unless told.
inline Score score(const std::vector<std::string>& measures,
                   const Options& o = {}) {
  std::string xml =
      "<?xml version=\"1.0\" encoding=\"UTF-8\"?><score-partwise>"
      "<part-list><score-part id=\"P1\"><part-name>Soprano</part-name>"
      "</score-part></part-list><part id=\"P1\">";
  for (size_t i = 0; i < measures.size(); ++i) {
    xml += "<measure number=\"" + std::to_string(i + 1) + "\">";
    if (i == 0) {
      xml += "<attributes><divisions>2</divisions>" + o.attributes + o.time +
             "</attributes>";
    }
    xml += measures[i] + "</measure>";
  }
  return parsed(xml + "</part></score-partwise>");
}

/// Parts P1, P2, ... of `parts`, each its measures, as score().
inline Score scoreOfParts(const std::vector<std::vector<std::string>>& parts) {
  std::string list, xml;
  for (size_t p = 0; p < parts.size(); ++p) {
    const std::string id = "id=\"P" + std::to_string(p + 1) + "\"";
    list += "<score-part " + id + "><part-name/></score-part>";
    xml += "<part " + id + ">";
    for (size_t i = 0; i < parts[p].size(); ++i) {
      xml += "<measure number=\"" + std::to_string(i + 1) + "\">";
      if (i == 0) {
        xml += "<attributes><divisions>2</divisions>" + Options{}.time +
               "</attributes>";
      }
      xml += parts[p][i] + "</measure>";
    }
    xml += "</part>";
  }
  return parsed("<score-partwise><part-list>" + list + "</part-list>" + xml +
                "</score-partwise>");
}

/// A <note>, its children given by where MusicXML puts them.
struct N {
  std::string what;           // "C4", "Bb4", "" for a rest, "xF4" for unpitched.
  std::string duration;       // Empty for a grace note.
  std::string type = "quarter";
  std::string tie;            // "start", "stop" or "stop start".
  std::string voice = "1";    // Empty for none.
  int staff = 0;              // 0 for no <staff>.
  bool chord = false;
  std::string beam;
  std::string notations;
  std::string lyric;
  std::string attributes;     // On <note>.
  std::string afterDuration;  // <instrument>.
  std::string afterType;      // <dot>, <accidental>, ... <notehead>.

  operator std::string() const {
    std::string x = "<note" + (attributes.empty() ? "" : " " + attributes);
    x += ">";
    if (duration.empty()) x += "<grace/>";
    if (chord) x += "<chord/>";
    if (what.empty()) {
      x += "<rest/>";
    } else if (what[0] == 'x') {
      x += "<unpitched><display-step>" + what.substr(1, 1) +
           "</display-step><display-octave>" + what.substr(2) +
           "</display-octave></unpitched>";
    } else {
      int alter = 0;
      size_t octave = 1;
      for (; what[octave] == '#' || what[octave] == 'b'; ++octave) {
        alter += what[octave] == '#' ? 1 : -1;
      }
      x += "<pitch><step>" + what.substr(0, 1) + "</step>";
      if (alter) x += "<alter>" + std::to_string(alter) + "</alter>";
      x += "<octave>" + what.substr(octave) + "</octave></pitch>";
    }
    if (!duration.empty()) x += "<duration>" + duration + "</duration>";
    for (const char* t : {"stop", "start"}) {
      if (tie.find(t) != std::string::npos) {
        x += std::string("<tie type=\"") + t + "\"/>";
      }
    }
    x += afterDuration;
    if (!voice.empty()) x += "<voice>" + voice + "</voice>";
    if (!type.empty()) x += "<type>" + type + "</type>";
    x += afterType;
    if (staff) x += "<staff>" + std::to_string(staff) + "</staff>";
    if (!beam.empty()) x += "<beam number=\"1\">" + beam + "</beam>";
    std::string marks = notations;
    for (const char* t : {"stop", "start"}) {
      if (tie.find(t) != std::string::npos) {
        marks += std::string("<tied type=\"") + t + "\"/>";
      }
    }
    if (!marks.empty()) x += "<notations>" + marks + "</notations>";
    if (!lyric.empty()) x += "<lyric><text>" + lyric + "</text></lyric>";
    return x + "</note>";
  }
  friend std::string operator+(const N& a, const N& b) {
    return std::string(a) + std::string(b);
  }
  friend std::string operator+(const std::string& a, const N& b) {
    return a + std::string(b);
  }
  friend std::string operator+(const N& a, const std::string& b) {
    return std::string(a) + b;
  }
};

inline N note(const std::string& what, const std::string& duration,
              const std::string& type = "quarter") {
  N n;
  n.what = what;
  n.duration = duration;
  n.type = type;
  return n;
}
inline N chordNote(N n) {
  n.chord = true;
  return n;
}
inline N inVoice(N n, const std::string& voice, int staff = 0) {
  n.voice = voice;
  n.staff = staff;
  return n;
}
inline N tied(N n, const std::string& tie) {
  n.tie = tie;
  return n;
}
inline N beamed(N n, const std::string& beam) {
  n.beam = beam;
  return n;
}
inline N marked(N n, const std::string& notations) {
  n.notations = notations;
  return n;
}

inline std::string backup(const std::string& duration) {
  return "<backup><duration>" + duration + "</duration></backup>";
}
inline std::string forward(const std::string& duration) {
  return "<forward><duration>" + duration + "</duration></forward>";
}

inline std::string key(int fifths) {
  return "<key><fifths>" + std::to_string(fifths) + "</fifths></key>";
}

inline std::string attributes(const std::string& inside) {
  return "<attributes>" + inside + "</attributes>";
}

inline std::string readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

/// Calls `f` with the path of each score in a folder. How many there are.
template <typename F>
int forEachScore(const std::string& folder, F&& f) {
  int count = 0;
  for (const auto& file : std::filesystem::directory_iterator(folder)) {
    if (file.path().extension() != ".musicxml") continue;
    ++count;
    f(file.path());
  }
  return count;
}
