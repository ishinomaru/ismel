// What becomes of each of many scores, as one line of hashes, to tell which a
// change has moved:
//
//   digest <folder or file> ... > before.txt
//   digest --against before.txt <folder or file> ...
//
// The second names the scores that differ, and in what. Only what the same
// compiler built is to be compared.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "ismel/layout.h"
#include "ismel/playback.h"
#include "ismel/transpose.h"
#include "ismel/unroll.h"

using namespace ismel;

namespace {

class Hash {
 public:
  template <typename... T>
  Hash& add(const T&... values) {
    (put(values), ...);
    return *this;
  }
  std::string text() const {
    char out[17];
    std::snprintf(out, sizeof out, "%016llx",
                  static_cast<unsigned long long>(value_));
    return out;
  }

 private:
  void put(std::string_view s) {
    put(s.size());
    for (const char c : s) mix(static_cast<unsigned char>(c));
  }
  void put(double v) {
    // Off the halves, which would round either way.
    put(std::isfinite(v) ? std::llround(v * 1e4 + 0.123) : -1);
  }
  template <typename T, typename = std::enable_if_t<std::is_integral_v<T> ||
                                                    std::is_enum_v<T>>>
  void put(T v) {
    const auto bits = static_cast<uint64_t>(v);
    for (int i = 0; i < 64; i += 8) mix((bits >> i) & 255);
  }
  void mix(uint64_t byte) { value_ = (value_ ^ byte) * 1099511628211u; }

  uint64_t value_ = 1469598103934665603u;
};

std::string digestOf(const Layout& l) {
  Hash h;
  h.add(l.width, l.height);
  for (const auto& i : l.glyphs) h.add(i.code, i.x, i.y, i.scale, i.note);
  for (const auto& i : l.lines) {
    h.add(i.x1, i.y1, i.x2, i.y2, i.width, i.dash, i.note);
  }
  for (const auto& i : l.beams) {
    h.add(i.x1, i.y1, i.x2, i.y2, i.height, i.note);
  }
  for (const auto& i : l.curves) {
    h.add(i.x1, i.y1, i.x2, i.y2, i.x3, i.y3, i.x4, i.y4, i.endWidth,
          i.middleWidth, i.note);
  }
  for (const auto& i : l.texts) {
    h.add(i.text, i.x, i.y, i.width, i.size, i.style, i.note, i.lyric);
  }
  for (const auto& i : l.notes) {
    h.add(i.note, i.system, i.x, i.y, i.width, i.height);
  }
  for (const auto& i : l.pages) h.add(i.y, i.system);
  for (const auto& i : l.held) {
    h.add(i.staff, i.from, i.to, i.width, i.glyphs);
  }
  for (const auto& i : l.heldGlyphs) h.add(i.code, i.x, i.y, i.scale);
  for (const auto& s : l.systems) {
    h.add(s.x, s.y, s.width, s.height, s.top, s.bottom);
    for (const auto& i : s.staves) h.add(i.part, i.staff, i.y, i.height);
    for (const auto& m : s.measures) {
      h.add(m.measure, m.x, m.width);
      for (const auto& i : m.moments) h.add(i.at, i.x);
    }
    const auto& b = s.before;
    h.add(b.glyphs, b.lines, b.beams, b.curves, b.texts, b.notes);
  }
  return h.text();
}

std::string digestOf(const std::string& text) { return Hash().add(text).text(); }

/// Pairs of what it is and its hash.
std::string lineOf(const std::string& xml) {
  const auto score = Score::parse(xml);
  if (!score) return "unread -";
  std::string out;
  const auto add = [&](const char* what, const std::string& digest) {
    out += (out.empty() ? "" : " ") + std::string(what) + " " + digest;
  };
  try {
    Hash notes;
    for (const Note& n : score->notes()) {
      notes.add(n.id, n.tiedTo, n.tiedFrom, n.layer, n.onset.toDouble(),
                n.soundingKey.value_or(-1));
    }
    add("notes", notes.text());
    LayoutOptions systems, endless, pages;
    systems.solfege.assign(kSolfegeCount, "do");
    endless.width = 0;
    pages.page = PageSize{};
    pages.fileBreaks = true;
    add("systems", digestOf(layOut(*score, systems)));
    add("endless", digestOf(layOut(*score, endless)));
    add("pages", digestOf(layOut(*score, pages)));
    add("playback", digestOf(playbackOf(*score).toJson()));
    add("transposed", digestOf(transposed(*score, {3, true}).toXml()));
    const auto played = unroll(*score);
    add("unrolled", played ? digestOf(played->score.toXml()) : "-");
  } catch (const std::exception& e) {
    add("failed", Hash().add(std::string_view(e.what())).text());
  }
  return out;
}

std::vector<std::filesystem::path> filesIn(const std::filesystem::path& path) {
  if (!std::filesystem::is_directory(path)) return {path};
  std::vector<std::filesystem::path> out;
  for (const auto& f : std::filesystem::recursive_directory_iterator(path)) {
    const auto type = f.path().extension();
    if (type == ".musicxml" || type == ".xml") out.push_back(f.path());
  }
  std::sort(out.begin(), out.end());
  return out;
}

/// What of a line is not in the other.
std::string changesIn(const std::string& now, const std::string& before) {
  std::istringstream a(now), b(before);
  std::map<std::string, std::string> old;
  std::string what, digest, out;
  while (b >> what >> digest) old[what] = digest;
  while (a >> what >> digest) {
    if (old[what] != digest) out += " " + what;
  }
  return out;
}

}  // namespace

int main(int argc, char** argv) {
  int first = 1;
  std::map<std::string, std::string> before;
  const bool compares = argc > 2 && std::strcmp(argv[1], "--against") == 0;
  if (compares) {
    first = 3;
    std::ifstream in(argv[2], std::ios::binary);
    for (std::string line; std::getline(in, line);) {
      if (!line.empty() && line.back() == '\r') line.pop_back();
      const auto tab = line.find('\t');
      if (tab == std::string::npos) continue;
      before[line.substr(0, tab)] = line.substr(tab + 1);
    }
    if (before.empty()) {
      std::cerr << argv[2] << " has nothing to compare with\n";
      return 2;
    }
  }
  if (first >= argc) {
    std::cerr << "usage: digest [--against before.txt] <folder or file> ...\n";
    return 2;
  }
  size_t scores = 0, changed = 0;
  for (int i = first; i < argc; ++i) {
    for (const auto& file : filesIn(argv[i])) {
      std::ifstream in(file, std::ios::binary);
      const std::string xml{std::istreambuf_iterator<char>(in), {}};
      const auto name = file.generic_u8string();
      const auto now = lineOf(xml);
      ++scores;
      if (!compares) {
        std::cout << name << '\t' << now << '\n';
        continue;
      }
      const auto old = before.find(name);
      if (old == before.end()) {
        std::cout << name << ": new\n";
      } else if (old->second != now) {
        ++changed;
        std::cout << name << ":" << changesIn(now, old->second) << "\n";
      }
      if (old != before.end()) before.erase(old);
    }
  }
  std::cerr << scores << " scores";
  if (compares) std::cerr << ", " << changed << " changed, " << before.size() << " not seen";
  std::cerr << "\n";
  return changed ? 1 : 0;
}
