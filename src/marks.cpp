#include "marks.h"

#include <algorithm>
#include <cstring>
#include <map>

namespace ismel {

using pugi::xml_node;
using Impl = Score::Impl;

bool isOneOf(const char* name, Names names) {
  return std::any_of(names.begin(), names.end(), [&](const char* n) {
    return std::strcmp(n, name) == 0;
  });
}

bool goesOverBars(const char* name) {
  return isOneOf(name, kPairedMarks) && !isOneOf(name, {"tremolo", "tuplet"});
}

std::vector<xml_node> marksOf(xml_node note) {
  return marksFrom(note.child("notations"));
}

std::vector<xml_node> marksFrom(xml_node notations) {
  std::vector<xml_node> out;
  for (; notations; notations = notations.next_sibling("notations")) {
    for (const auto c : notations.children()) {
      if (c.type() != pugi::node_element) continue;
      if (!isOneOf(c.name(), {"ornaments", "technical", "articulations"})) {
        out.push_back(c);
        continue;
      }
      for (const auto g : c.children()) {
        if (g.type() == pugi::node_element) out.push_back(g);
      }
    }
  }
  return out;
}

std::string_view attributeOf(xml_node e, const char* name) {
  return e.attribute(name).value();
}

const char* typeOf(xml_node e) { return e.attribute("type").value(); }

std::string numberOf(xml_node e) {
  const auto n = e.attribute("number");
  return n ? n.value() : "1";
}

bool hasElements(xml_node e) {
  return static_cast<bool>(e.find_child(
      [](xml_node c) { return c.type() == pugi::node_element; }));
}

void removeMark(xml_node mark) {
  auto parent = mark.parent();
  parent.remove_child(mark);
  while (parent && std::strcmp(parent.name(), "note") != 0 &&
         !hasElements(parent)) {
    auto up = parent.parent();
    up.remove_child(parent);
    parent = up;
  }
}

std::vector<xml_node> leadingAttributes(xml_node measure) {
  std::vector<xml_node> out;
  for (const auto c : measure.children()) {
    if (isOneOf(c.name(), {"note", "backup", "forward"})) break;
    if (std::strcmp(c.name(), "attributes") == 0) out.push_back(c);
  }
  return out;
}

std::optional<Pitch> namedPitch(xml_node e, const std::string& prefix) {
  const auto step = trimmedText(e.child((prefix + "-step").c_str()));
  if (step.size() != 1 || step[0] < 'A' || step[0] > 'G') return std::nullopt;
  const int alter = intOf(e.child((prefix + "-alter").c_str())).value_or(0);
  return Pitch{step[0], static_cast<double>(std::clamp(alter, -12, 12)), 4};
}

std::pair<Rational, NoteId> placeOf(const Impl& s, NoteId id) {
  const Note& n = s.notes[id];
  return {s.measureStarts[n.measure] + n.onset, id};
}

int strokesOf(const MarkPair& tremolo) {
  const auto start = intOf(tremolo.start);
  return std::clamp(start ? *start : intOf(tremolo.stop).value_or(3), 0, 8);
}

/// Those of one chord past this are read past, and the oldest of so many that
/// are open at once are given up: each is compared with the others.
constexpr size_t kMaxMarks = 500;

std::vector<MarkPair> pairsOf(const Impl& s, int part) {
  std::vector<std::pair<Rational, NoteId>> order;
  NoteId first = kNoNote;
  for (auto n = std::partition_point(
           s.notes.begin(), s.notes.end(),
           [&](const Note& x) { return x.part < part; });
       n != s.notes.end() && n->part == part; ++n) {
    if (!s.isJoined(n->id)) first = n->id;
    if (!s.elements[n->id].child("notations")) continue;
    // Its chord, once.
    if (order.empty() || order.back().second != first) {
      order.push_back(placeOf(s, first));
    }
  }
  std::sort(order.begin(), order.end());

  std::vector<MarkPair> out;
  std::map<std::string, std::vector<MarkPair>> open;
  for (const auto& place : order) {
    const NoteId id = place.second;
    std::vector<std::pair<NoteId, xml_node>> marks;
    for (const NoteId c : s.chordOf(id)) {
      for (const auto m : marksOf(s.elements[c])) {
        if (isOneOf(m.name(), kPairedMarks) && marks.size() < kMaxMarks) {
          marks.push_back({c, m});
        }
      }
    }
    const auto keyOf = [](xml_node m) {
      return std::string(m.name()) + numberOf(m);
    };
    // The last start in this line of music; else, if `anywhere`, the last in
    // the same voice, or the last of all.
    const auto find = [&](std::vector<MarkPair>& starts, bool anywhere) {
      const Note& n = s.notes[id];
      auto best = starts.end();
      int closest = 0;
      for (auto it = starts.begin(); it != starts.end(); ++it) {
        const Note& from = s.notes[it->from];
        const int closeness = sameLine(from, n)         ? 3
                              : from.voice == n.voice ? 2
                                                      : 1;
        if (closeness < (anywhere ? closest : 3)) continue;
        closest = closeness;
        best = it;
      }
      return best;
    };
    const auto close = [&](std::vector<MarkPair>& starts,
                           std::vector<MarkPair>::iterator at, NoteId to,
                           xml_node stop) {
      at->to = to;
      at->stop = stop;
      out.push_back(*at);
      starts.erase(at);
    };
    // One mark may end where the next starts, so the ends come first. But
    // when none is open in this line, both ends on one chord are a pair if
    // they are written that way around, or none is open at all.
    std::vector<xml_node> closed;
    for (auto mark = marks.begin(); mark != marks.end(); ++mark) {
      const auto& [c, m] = *mark;
      const std::string_view type = typeOf(m);
      auto& starts = open[keyOf(m)];
      if (type == "stop") {
        auto at = find(starts, false);
        if (at == starts.end()) {
          const auto last = starts.empty() ? marks.end() : mark;
          const auto key = keyOf(m);
          const auto own = std::find_if(
              marks.begin(), last, [&](const auto& x) {
                return std::string_view(typeOf(x.second)) == "start" &&
                       keyOf(x.second) == key &&
                       std::find(closed.begin(), closed.end(), x.second) ==
                           closed.end();
              });
          if (own != last) {
            closed.push_back(own->second);
            out.push_back({own->first, c, own->second, m, {}});
            continue;
          }
          at = find(starts, true);
        }
        if (at != starts.end()) close(starts, at, c, m);
      } else if (type == "continue") {
        const auto at = find(starts, true);
        if (at != starts.end()) at->between.push_back(m);
      }
    }
    for (const auto& [c, m] : marks) {
      if (std::string_view(typeOf(m)) != "start" ||
          std::find(closed.begin(), closed.end(), m) != closed.end()) {
        continue;
      }
      auto& starts = open[keyOf(m)];
      const auto at = find(starts, false);
      if (at != starts.end()) starts.erase(at);
      if (starts.size() >= kMaxMarks) starts.erase(starts.begin());
      starts.push_back({c, kNoNote, m, {}, {}});
    }
  }
  return out;
}

}  // namespace ismel
