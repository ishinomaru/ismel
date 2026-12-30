#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>

#include "ismel/layout.h"
#include "scores.h"

/// What is wrong with a layout, or nothing: what holds for any score.
inline std::string faultOf(const Score& s, const ismel::Layout& l,
                           const ismel::LayoutOptions& o) {
  std::ostringstream out;
  double sum = l.width + l.height;
  for (const auto& i : l.glyphs) sum += i.x + i.y + i.scale;
  for (const auto& i : l.lines) sum += i.x1 + i.y1 + i.x2 + i.y2 + i.width;
  for (const auto& i : l.beams) sum += i.x1 + i.y1 + i.x2 + i.y2 + i.height;
  for (const auto& i : l.curves) {
    sum += i.x1 + i.y1 + i.x2 + i.y2 + i.x3 + i.y3 + i.x4 + i.y4;
  }
  for (const auto& i : l.texts) sum += i.x + i.y + i.width + i.size;
  if (!std::isfinite(sum)) return "a number that is not finite";

  // Every measure once, one system under the other. Only space that is asked
  // for stands between two.
  const bool mayPart = s.toXml().find("<measure-distance") != std::string::npos;
  int measure = 0;
  for (size_t i = 0; i < l.systems.size(); ++i) {
    const auto& system = l.systems[i];
    double x = system.x;
    for (const auto& m : system.measures) {
      if (m.measure != measure) return "measures out of order";
      if (m.x < x - 1e-6 || (!mayPart && m.x > x + 1e-6) || m.width <= 0) {
        return "a measure's place";
      }
      x = m.x + m.width;
      ++measure;
      if (m.moments.size() < 2 || std::abs(m.moments.back().x - x) > 1e-6) {
        return "a measure's end";
      }
      if (std::abs(m.moments.back().at -
                   s.measureLengths()[static_cast<size_t>(m.measure)]
                       .toDouble()) > 1e-9) {
        return "a measure's length";
      }
      for (size_t k = 0; k < m.moments.size(); ++k) {
        const auto& [at, left] = m.moments[k];
        if (!std::isfinite(at + left) || left < m.x ||
            (k > 0 && (at < m.moments[k - 1].at || left < m.moments[k - 1].x))) {
          return "times out of order";
        }
      }
      // There and back.
      const auto& [from, x1] = m.moments[0];
      const auto& [to, x2] = m.moments[1];
      const double middle = (from + to) / 2;
      const auto place = l.placeOf(m.measure, middle);
      const auto time = l.timeAt(place.x, system.y);
      if (place.system != static_cast<int>(i) ||
          std::abs(place.x - (x1 + x2) / 2) > 1e-6 ||
          (x2 - x1 > 1e-3 && (time.measure != m.measure ||
                              std::abs(time.at - middle) > 1e-3))) {
        return "a time's place";
      }
    }
    const double end = o.page ? o.page->width - o.page->right : o.width;
    if (end > 0 && system.x + system.width > end + 0.02) {
      out << "system " << i << " ends at " << system.x + system.width;
      return out.str();
    }
    if (system.top > system.y || system.bottom < system.y + system.height) {
      return "a system's extent";
    }
    if (i > 0) {
      const auto& before = l.systems[i - 1];
      if (system.y < before.y + before.height + 3) return "systems too close";
    }
    if (o.page) {
      const auto page = std::partition_point(
          l.pages.begin(), l.pages.end(), [&](const auto& p) {
            return p.system <= static_cast<int>(i);
          });
      if (page == l.pages.begin()) return "a system on no page";
      const auto& on = *(page - 1);
      if (system.top < on.y + o.page->top - 1e-6) return "above its page";
      // One that is too high for any page has one of its own.
      if (system.bottom > on.y + o.page->height - o.page->bottom + 1e-6 &&
          on.system != static_cast<int>(i)) {
        return "below its page";
      }
    }
    for (size_t k = 1; k < system.staves.size(); ++k) {
      if (system.staves[k].y < system.staves[k - 1].y + 7) {
        return "staves too close";
      }
    }
  }
  const bool any = !l.systems.empty();
  if (any && measure != static_cast<int>(s.measureLengths().size())) {
    return "measures missing";
  }

  std::map<NoteId, const ismel::NoteBox*> boxes;
  for (const auto& b : l.notes) {
    if (!boxes.emplace(b.note, &b).second) return "a note drawn twice";
    if (b.width <= 0 || b.height <= 0) return "an empty note";
    const auto& system = l.systems[static_cast<size_t>(b.system)];
    if (b.x < system.x || b.x + b.width > system.x + system.width) {
      out << "note " << b.note << " at " << b.x << " outside its system, "
          << system.x << " to " << system.x + system.width;
      return out.str();
    }
    // Not all, as each looks through all.
    if (&b - l.notes.data() < 100 &&
        l.noteAt(b.x + b.width / 2, b.y + b.height / 2) ==
            ismel::kNoNote) {
      return "a note that cannot be found";
    }
  }
  // Later is further right.
  std::map<std::pair<int, int>, std::map<Rational, double>> times;
  for (const Note& n : s.notes()) {
    const auto part = static_cast<size_t>(n.part);
    const bool shown = part >= o.parts.size() || o.parts[part];
    const auto box = boxes.find(n.id);
    if (!any) continue;
    if ((box != boxes.end()) != (shown && n.printed)) {
      out << "note " << n.id << (shown ? " missing" : " shown");
      return out.str();
    }
    if (box == boxes.end() || n.isGrace || n.isRest) continue;
    times[{n.measure, box->second->system}][n.onset] = box->second->x;
  }
  for (const auto& [where, list] : times) {
    double x = -1e9;
    for (const auto& [at, left] : list) {
      if (left <= x - 1.5) {
        out << "measure " << where.first << ": out of time order";
        return out.str();
      }
      x = left;
    }
  }
  return "";
}

/// The first text that lies over another text or over a note, or nothing. Not
/// for every score: some files put two things at one place.
inline std::string overlapOf(const ismel::Layout& l) {
  struct Box {
    double left, right, top, bottom;
    std::string name;
    bool isText;
  };
  // Less than this is only the air around the letters.
  constexpr double kSlack = 0.35;
  std::vector<Box> boxes;
  for (const auto& t : l.texts) {
    // A fret is itself the note.
    if (t.style == ismel::TextStyle::fret) continue;
    boxes.push_back({t.x, t.x + t.width, t.y - 0.7 * t.size,
                     t.y + 0.2 * t.size, "\"" + t.text + "\"", true});
  }
  for (const auto& n : l.notes) {
    boxes.push_back({n.x, n.x + n.width, n.y, n.y + n.height,
                     "note " + std::to_string(n.note), false});
  }
  std::sort(boxes.begin(), boxes.end(),
            [](const Box& a, const Box& b) { return a.left < b.left; });
  std::vector<const Box*> open;
  for (const Box& b : boxes) {
    open.erase(std::remove_if(open.begin(), open.end(),
                              [&](const Box* o) {
                                return o->right - kSlack <= b.left;
                              }),
               open.end());
    for (const Box* o : open) {
      if ((o->isText || b.isText) && b.right - b.left > kSlack &&
          std::min(o->bottom, b.bottom) - std::max(o->top, b.top) > kSlack) {
        std::ostringstream out;
        out << o->name << " over " << b.name << " at " << b.left << " "
            << b.top;
        return out.str();
      }
    }
    open.push_back(&b);
  }
  return "";
}
