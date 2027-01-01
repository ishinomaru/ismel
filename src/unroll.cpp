#include "ismel/unroll.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <tuple>

#include "flow_words.h"
#include "marks.h"

namespace ismel {
namespace {

using pugi::xml_node;

/// About how many bytes a score written out may take. No real one comes near,
/// but a small file can ask for far more with its repeats.
constexpr size_t kMaxSize = 400000000;

/// Numbered things past this are read past, as staves are.
constexpr int kMaxNumber = 100;

/// About what `e` takes in memory.
size_t sizeOf(xml_node e) {
  struct Walker : pugi::xml_tree_walker {
    size_t size = 0;
    bool for_each(xml_node& n) override {
      size += 80 + std::strlen(n.value());
      for (const auto a : n.attributes()) size += 60 + std::strlen(a.value());
      return true;
    }
  } walker;
  e.traverse(walker);
  return walker.size;
}

/// The elements in `e`, held so that they can be removed on the way.
std::vector<xml_node> kids(xml_node e, const char* name = nullptr) {
  std::vector<xml_node> out;
  for (const auto c : e.children()) {
    if (c.type() == pugi::node_element &&
        (!name || std::strcmp(c.name(), name) == 0)) {
      out.push_back(c);
    }
  }
  return out;
}

bool isBare(xml_node e) { return !e.first_attribute() && !hasElements(e); }

/// Whether two elements say the same, white space aside.
bool isSame(xml_node a, xml_node b) {
  if (!a || !b) return !a && !b;
  if (std::strcmp(a.name(), b.name()) != 0 ||
      trimmedText(a) != trimmedText(b)) {
    return false;
  }
  auto x = a.first_attribute(), y = b.first_attribute();
  for (; x && y; x = x.next_attribute(), y = y.next_attribute()) {
    if (std::strcmp(x.name(), y.name()) != 0 ||
        std::strcmp(x.value(), y.value()) != 0) {
      return false;
    }
  }
  if (x || y) return false;
  const auto p = kids(a), q = kids(b);
  return std::equal(p.begin(), p.end(), q.begin(), q.end(), isSame);
}

bool isOnRight(xml_node barline) {
  const auto location = attributeOf(barline, "location");
  return location.empty() || location == "right";
}

xml_node insertAtHead(xml_node measure, const char* name) {
  const auto lead = leadingAttributes(measure);
  return lead.empty() ? measure.prepend_child(name)
                      : measure.insert_child_after(name, lead.back());
}

// ---- What holds at a measure ------------------------------------------------

/// By the staff's number, 0 for all staves.
using ByNumber = std::map<int, xml_node>;

struct Held {
  xml_node divisions, time;
  ByNumber keys, clefs, transposes;
  ByNumber repeats;  // The <measure-style>s of open <measure-repeat>s.
};

/// The staff an element of <attributes> is for. Empty for one that no part has.
std::optional<int> numberedStaff(xml_node e) {
  const int all = std::strcmp(e.name(), "clef") == 0 ? 1 : 0;
  const int n = staffNumberOf(e).value_or(all);
  if (n < all || n > kMaxNumber) return std::nullopt;
  return n;
}

template <typename H>
auto* fieldOf(H& h, std::string_view name) {
  return name == "key"         ? &h.keys
         : name == "clef"      ? &h.clefs
         : name == "transpose" ? &h.transposes
                               : nullptr;
}

/// Before each measure, and after the last. Those that hold the same share it.
std::vector<std::shared_ptr<const Held>> heldAt(
    const std::vector<xml_node>& measures) {
  std::vector<std::shared_ptr<const Held>> out;
  auto now = std::make_shared<const Held>();
  for (const auto m : measures) {
    out.push_back(now);
    if (!m.child("attributes")) continue;
    auto next = std::make_shared<Held>(*now);
    for (const auto a : m.children("attributes")) {
      for (const auto e : a.children()) {
        const std::string_view name = e.name();
        const auto staff = numberedStaff(e);
        if (name == "divisions") {
          next->divisions = e;
        } else if (name == "time") {
          next->time = e;
        } else if (!staff) {
          continue;
        } else if (auto* field = fieldOf(*next, name)) {
          if (*staff == 0) field->clear();
          (*field)[*staff] = e;
        } else if (const auto repeat = e.child("measure-repeat")) {
          // One for all staves takes the place of what each has.
          if (*staff == 0) next->repeats.clear();
          if (attributeOf(repeat, "type") == "start") {
            next->repeats[*staff] = e;
          } else {
            next->repeats.erase(*staff);
          }
        }
      }
    }
    now = std::move(next);
  }
  out.push_back(now);
  return out;
}

/// The place among the children of <attributes>.
int rankOf(std::string_view name) {
  static const std::string_view kOrder[] = {
      "footnote",  "level",         "divisions",   "key",
      "time",      "staves",        "part-symbol", "instruments",
      "clef",      "staff-details", "transpose",   "for-part",
      "directive", "measure-style"};
  return static_cast<int>(
      std::find(std::begin(kOrder), std::end(kOrder), name) -
      std::begin(kOrder));
}

/// What stands for nothing said yet of a staff, or of all.
void writeDefault(xml_node e, std::string_view name) {
  if (name == "divisions") {
    e.text() = 1;
  } else if (name == "key") {
    e.append_child("fifths").text() = 0;
  } else if (name == "time") {
    e.append_attribute("print-object") = "no";
    e.append_child("senza-misura");
  } else if (name == "clef") {
    e.append_child("sign").text() = "G";
    e.append_child("line").text() = 2;
  } else if (name == "transpose") {
    e.append_child("chromatic").text() = 0;
  } else {
    e.append_child("measure-repeat").append_attribute("type") = "stop";
  }
}

/// For a measure that comes after another than in the score: `before` is what
/// holds there now, `target` what held in the score.
void restate(xml_node measure, const Held& before, const Held& target) {
  auto lead = leadingAttributes(measure);
  std::vector<xml_node> own;
  for (const auto a : lead) {
    for (const auto e : kids(a)) own.push_back(e);
  }
  // What is stated again comes before what the measure states itself, which
  // changes it as it did in the score.
  const auto add = [&](const char* name) {
    if (lead.empty()) lead.push_back(measure.prepend_child("attributes"));
    for (const auto e : own) {
      if (rankOf(e.name()) >= rankOf(name)) {
        return e.parent().insert_child_before(name, e);
      }
    }
    return lead[0].append_child(name);
  };
  const auto addCopy = [&](xml_node e) {
    auto made = add(e.name());
    for (const auto a : e.attributes()) made.append_copy(a);
    for (const auto c : e.children()) made.append_copy(c);
  };
  const auto addDefault = [&](const char* name, int staff) {
    auto made = add(name);
    if (staff > 0) made.append_attribute("number") = staff;
    writeDefault(made, name);
  };
  const auto named = [&](const char* name) {
    std::vector<xml_node> out;
    for (const auto e : own) {
      if (std::strcmp(e.name(), name) == 0) out.push_back(e);
    }
    return out;
  };

  std::vector<xml_node> needless;
  const auto one = [&](const char* name, xml_node was, xml_node is) {
    const auto stated = named(name);
    if (stated.empty()) {
      if (is && !isSame(was, is)) addCopy(is);
      if (!is && was) addDefault(name, 0);
    } else if (stated.size() == 1 && isSame(was, stated[0])) {
      needless.push_back(stated[0]);
    }
  };
  const auto byStaff = [&](const char* name) {
    const ByNumber &was = *fieldOf(before, name), &is = *fieldOf(target, name);
    const auto stated = named(name);
    const auto states = [&](int staff) {
      return std::any_of(stated.begin(), stated.end(), [&](xml_node e) {
        return numberedStaff(e) == staff;
      });
    };
    bool adds = false;
    // One for all staves says all there is to say.
    if (!states(0)) {
      const auto all = is.find(0);
      const auto wasAll = was.find(0);
      const bool isStale =
          std::any_of(was.begin(), was.end(),
                      [&](const auto& x) { return !is.count(x.first); });
      // Said for all, it clears what the staves have, so they follow.
      bool clears = false;
      if (all != is.end()) {
        clears = isStale || wasAll == was.end() ||
                 !isSame(wasAll->second, all->second);
      } else if (wasAll != was.end()) {
        addDefault(name, 0);
        adds = clears = true;
      } else {
        for (const auto& [staff, e] : was) {
          if (is.count(staff) || states(staff)) continue;
          addDefault(name, staff);
          adds = true;
        }
      }
      for (const auto& [staff, e] : is) {
        const auto old = was.find(staff);
        if (states(staff) ||
            (!clears && old != was.end() && isSame(old->second, e))) {
          continue;
        }
        addCopy(e);
        adds = true;
      }
    }
    if (adds || stated.empty()) return;
    // Nothing that is there already is said again.
    for (const auto e : stated) {
      const auto staff = numberedStaff(e);
      if (!staff) continue;
      const auto old = was.find(*staff);
      if (old == was.end() || !isSame(old->second, e)) return;
      if (*staff == 0 && was.size() > 1) return;
    }
    needless.insert(needless.end(), stated.begin(), stated.end());
  };
  one("divisions", before.divisions, target.divisions);
  byStaff("key");
  one("time", before.time, target.time);
  byStaff("clef");
  byStaff("transpose");
  for (const auto& [staff, e] : before.repeats) {
    const auto found = target.repeats.find(staff);
    if (found == target.repeats.end() || !isSame(found->second, e)) {
      addDefault("measure-style", staff);
    }
  }
  for (const auto& [staff, e] : target.repeats) {
    const auto found = before.repeats.find(staff);
    if (found == before.repeats.end() || !isSame(found->second, e)) addCopy(e);
  }
  for (const auto e : needless) e.parent().remove_child(e);
  for (const auto a : lead) {
    if (!hasElements(a)) measure.remove_child(a);
  }
}

// ---- Signs that go ----------------------------------------------------------

/// Takes off what says where to go on. False when nothing is left.
bool stripSound(xml_node sound) {
  for (const char* name : {"dacapo", "dalsegno", "segno", "coda", "tocoda",
                           "fine", "forward-repeat"}) {
    sound.remove_attribute(name);
  }
  return !isBare(sound);
}

/// `follows` where it comes after the measure that is before it in the file.
void stripSigns(xml_node measure, bool follows, bool isLast) {
  // The breaks of the file are for another run of measures.
  for (auto print : kids(measure, "print")) {
    // Space sets a measure apart from the one before it.
    if (!follows) print.remove_child("measure-layout");
    print.remove_attribute("new-system");
    print.remove_attribute("new-page");
    if (isBare(print)) measure.remove_child(print);
  }
  for (auto barline : kids(measure, "barline")) {
    const bool repeats = static_cast<bool>(barline.child("repeat"));
    while (barline.remove_child("repeat")) {}
    while (barline.remove_child("ending")) {}
    while (barline.remove_child("segno")) {}
    while (barline.remove_child("coda")) {}
    const auto style = trimmedText(barline.child("bar-style"));
    if ((style == "light-heavy" && (repeats || !isLast)) ||
        (style == "heavy-light" && repeats)) {
      barline.remove_child("bar-style");
    }
    if (!hasElements(barline)) measure.remove_child(barline);
  }
  for (auto direction : kids(measure, "direction")) {
    for (const FlowSign& sign : flowSignsOf(direction)) {
      for (const auto e : sign.pieces) e.parent().remove_child(e);
    }
    for (auto type : kids(direction, "direction-type")) {
      for (const auto e : kids(type)) {
        const std::string_view name = e.name();
        if (name == "segno" || name == "coda") type.remove_child(e);
      }
      if (!hasElements(type)) direction.remove_child(type);
    }
    const bool isEmpty = !direction.child("direction-type");
    for (const auto sound : kids(direction, "sound")) {
      // A tempo beside it stays, and where it is.
      if (!stripSound(sound) || !isEmpty) continue;
      auto alone = measure.insert_copy_before(sound, direction);
      if (const auto offset = direction.child("offset");
          offset && !alone.child("offset")) {
        alone.append_copy(offset);
      }
    }
    if (isEmpty) measure.remove_child(direction);
  }
  for (const auto sound : kids(measure, "sound")) {
    if (!stripSound(sound)) measure.remove_child(sound);
  }
  if (!isLast) return;
  const auto barlines = kids(measure, "barline");
  if (std::any_of(barlines.begin(), barlines.end(), isOnRight)) return;
  auto end = measure.append_child("barline");
  end.append_attribute("location") = "right";
  end.append_child("bar-style").text() = "light-heavy";
}

// ---- What goes over a bar line ----------------------------------------------

struct End {
  xml_node element;
  std::string key;  // Ends of one line have the same.
  bool isStart = false;
};

/// What a tie joins: a staff and a pitch, by any name. Empty for a rest.
std::string tieKeyOf(xml_node note) {
  const auto pitch = pitchOf(note.child("pitch"), "step", "octave");
  const auto place =
      pitchOf(note.child("unpitched"), "display-step", "display-octave");
  if (!pitch && !place) return {};
  const auto staff = trimmedText(note.child("staff"));
  return (staff.empty() ? "1" : staff) + (pitch ? "|" : "|unpitched ") +
         std::to_string((pitch ? *pitch : *place).midi());
}

void addEnd(std::vector<End>& ends, xml_node e, const std::string& key) {
  const auto type = attributeOf(e, "type");
  if (type != "start" && type != "stop") return;
  ends.push_back({e, std::string(e.name()) + "|" + key, type == "start"});
}

/// How many lines of a key are open.
using OpenAtNotes = std::map<std::string, int>;

/// Of ties, slurs and the like, which stand at notes. `open` has those from
/// before the measure, and then those at its end.
std::vector<End> endsAtNotes(xml_node measure, OpenAtNotes& open) {
  std::vector<End> out;
  for (const auto note : measure.children("note")) {
    const auto from = static_cast<std::ptrdiff_t>(out.size());
    const auto tie = tieKeyOf(note);
    if (!tie.empty()) {
      for (const auto e : note.children("tie")) addEnd(out, e, tie);
    }
    for (const auto e : marksOf(note)) {
      if (goesOverBars(e.name())) {
        addEnd(out, e, numberOf(e));
      } else if (!tie.empty() && std::strcmp(e.name(), "tied") == 0) {
        addEnd(out, e, tie);
      }
    }
    // One may end where the next starts, whichever is written first. With none
    // open, both ends are of one line: a trill on one note.
    std::stable_partition(out.begin() + from, out.end(), [&](const End& e) {
      return !e.isStart && open.count(e.key) > 0;
    });
    for (auto e = out.begin() + from; e != out.end(); ++e) {
      if (e->isStart) {
        ++open[e->key];
      } else if (const auto found = open.find(e->key);
                 found != open.end() && --found->second == 0) {
        open.erase(found);
      }
    }
  }
  return out;
}

/// What is open before each measure. Measures with the same share it.
std::vector<std::shared_ptr<const OpenAtNotes>> openAtNotes(
    const std::vector<xml_node>& measures) {
  std::vector<std::shared_ptr<const OpenAtNotes>> out;
  auto now = std::make_shared<const OpenAtNotes>();
  for (const auto m : measures) {
    out.push_back(now);
    OpenAtNotes next = *now;
    if (endsAtNotes(m, next).empty() || next == *now) continue;
    // More than any score has open are lines without an end.
    if (next.size() > 200) next.clear();
    now = std::make_shared<const OpenAtNotes>(std::move(next));
  }
  return out;
}

struct OpenEnds {
  std::vector<End> leaving, arriving;  // Without the other in the measure.
};

OpenEnds openEnds(const std::vector<End>& ends) {
  OpenEnds out;
  std::map<std::string, std::vector<End>> open;
  for (const End& e : ends) {
    auto& before = open[e.key];
    if (e.isStart) {
      before.push_back(e);
    } else if (!before.empty()) {
      before.pop_back();
    } else {
      out.arriving.push_back(e);
    }
  }
  for (const auto& [key, all] : open) {
    out.leaving.insert(out.leaving.end(), all.begin(), all.end());
  }
  return out;
}

/// Takes off the ends that have no other across the bar line. The lines open
/// are those before each of the measures where they are from.
void cut(xml_node before, OpenAtNotes openBefore, xml_node after,
         OpenAtNotes openAfter) {
  const auto leaving = openEnds(endsAtNotes(before, openBefore)).leaving;
  const auto arriving = openEnds(endsAtNotes(after, openAfter)).arriving;
  const auto removeLone = [](const std::vector<End>& ends,
                             const std::vector<End>& others) {
    std::set<std::string_view> keys;
    for (const End& e : others) keys.insert(e.key);
    for (const End& e : ends) {
      if (!keys.count(e.key)) removeMark(e.element);
    }
  };
  removeLone(arriving, leaving);
  removeLone(leaving, arriving);
}

/// A line, and the <direction> it starts in.
struct Line {
  xml_node direction, element;
  /// Whether it is said to end. One that is not is drawn as it can be, and not
  /// over the whole score.
  bool ends = false;
};

/// The lines of a part, and which are open before each measure and after the
/// last. Measures with the same share it.
struct Lines {
  using Open = std::map<std::string, size_t>;  // Into `all`.
  std::vector<Line> all;
  std::vector<std::shared_ptr<const Open>> openAt;
};

Lines linesOf(const std::vector<xml_node>& measures) {
  Lines out;
  auto now = std::make_shared<const Lines::Open>();
  for (const auto m : measures) {
    out.openAt.push_back(now);
    if (!m.child("direction")) continue;
    auto next = std::make_shared<Lines::Open>(*now);
    for (const auto direction : m.children("direction")) {
      const auto staff = trimmedText(direction.child("staff"));
      for (const auto t : direction.children("direction-type")) {
        for (const auto e : t.children()) {
          if (!isOneOf(e.name(), kLines)) continue;
          const std::string_view name = e.name();
          const auto type = attributeOf(e, "type");
          const auto line = std::string(name) + "|" + numberOf(e) + "|";
          const auto key = line + (staff.empty() ? "1" : staff);
          auto open = next->find(key);
          if (type == "stop" || type == "discontinue") {
            // The end may be written to another staff.
            if (open == next->end()) open = next->lower_bound(line);
            if (open == next->end() ||
                open->first.compare(0, line.size(), line) != 0) {
              continue;
            }
            out.all[open->second].ends = true;
            next->erase(open);
          } else if (type != "continue" && type != "change") {
            // A pedal line goes on until it is pressed again.
            if (open != next->end() && name == "pedal" &&
                attributeOf(out.all[open->second].element, "line") == "yes") {
              out.all[open->second].ends = true;
            }
            if (open == next->end() && next->size() >= kMaxNumber) continue;
            (*next)[key] = out.all.size();
            out.all.push_back({direction, e, false});
          }
        }
      }
    }
    now = std::move(next);
  }
  out.openAt.push_back(now);
  return out;
}

/// Makes `direction` one like that in which `line` starts, with only the line.
void fill(xml_node direction, const Line& line, bool isStop,
          const std::string& offset) {
  for (const auto a : line.direction.attributes()) direction.append_copy(a);
  auto e = direction.append_child("direction-type").append_copy(line.element);
  if (isStop) e.attribute("type") = "stop";
  if (!offset.empty()) {
    direction.append_child("offset").text() = offset.c_str();
  }
  for (const char* name : {"voice", "staff"}) {
    if (const auto c = line.direction.child(name)) direction.append_copy(c);
  }
}

std::string decimal(double v) {
  std::string s = std::to_string(v);
  std::replace(s.begin(), s.end(), ',', '.');  // Whatever the locale.
  s.erase(s.find_last_not_of('0') + 1);
  if (s.back() == '.') s.pop_back();
  return s;
}

/// From before `at`, or the end of what is written, to the end of a measure of
/// `length`: in divisions, "" for none. The last voice may be a short one.
std::string offsetToEnd(xml_node measure, xml_node at, const Rational& length,
                        xml_node divisions) {
  Rational perQuarter(1), pos;
  const auto read = [&](xml_node e) {
    const auto d = parseDecimal(trimmedText(e));
    if (d && *d > Rational(0)) perQuarter = *d;
  };
  read(divisions);
  for (const auto c : measure.children()) {
    if (c == at) break;
    const std::string_view name = c.name();
    if (name == "attributes") {
      read(c.child("divisions"));
      continue;
    }
    const bool isBack = name == "backup";
    if (!isBack && name != "forward" &&
        (name != "note" || c.child("chord") || c.child("grace"))) {
      continue;
    }
    const Rational span = spanOf(c.child("duration"), perQuarter);
    if (isBack) {
      pos -= span;
      if (pos.isNegative()) pos = Rational(0);
    } else {
      pos += span;
    }
  }
  if (pos == length) return {};
  return decimal(((length - pos) * Rational(4) * perQuarter).toDouble());
}

/// Ends the lines open in `before`, unless they go on in `after`, and starts
/// those open there. `length` is that of `before`, and `divisions` what holds
/// at its start.
void bridge(xml_node before, xml_node after, const Lines& lines,
            const Lines::Open& open, const Lines::Open& wanted,
            const Rational& length, xml_node divisions) {
  const auto goesOn = [&](const Lines::Open& in, const std::string& key,
                          const Line& line) {
    const auto found = in.find(key);
    if (found == in.end() || !lines.all[found->second].ends) return false;
    // An 8va and a 15ma are both "down".
    const xml_node other = lines.all[found->second].element;
    return attributeOf(other, "type") == attributeOf(line.element, "type") &&
           attributeOf(other, "size") == attributeOf(line.element, "size");
  };
  for (const auto& [key, index] : open) {
    const Line& line = lines.all[index];
    if (!line.ends || goesOn(wanted, key, line)) continue;
    xml_node end;
    for (const auto b : before.children("barline")) {
      if (isOnRight(b)) {
        end = b;
        break;
      }
    }
    const auto offset = offsetToEnd(before, end, length, divisions);
    fill(end ? before.insert_child_before("direction", end)
             : before.append_child("direction"),
         line, true, offset);
  }
  for (const auto& [key, index] : wanted) {
    const Line& line = lines.all[index];
    if (line.ends && !goesOn(open, key, line)) {
      fill(insertAtHead(after, "direction"), line, false, "");
    }
  }
}

// ---- Verses -----------------------------------------------------------------

std::vector<xml_node> lyricsIn(xml_node measure) {
  std::vector<xml_node> out;
  for (const auto n : measure.children("note")) {
    for (const auto l : n.children("lyric")) out.push_back(l);
  }
  return out;
}

std::string verseOf(xml_node lyric) { return numberOf(lyric); }

std::vector<std::string> versesOf(const std::vector<xml_node>& measures) {
  std::set<std::string> all;
  for (const auto m : measures) {
    for (const auto l : lyricsIn(m)) all.insert(verseOf(l));
  }
  std::vector<std::string> out(all.begin(), all.end());
  std::stable_sort(out.begin(), out.end(), verseBefore);
  return out;
}

/// Leaves one verse, as the first. False, with nothing changed, when it has
/// no word here.
bool pickVerse(xml_node measure, const std::string& verse,
               const std::string& first) {
  const auto lyrics = lyricsIn(measure);
  if (std::none_of(lyrics.begin(), lyrics.end(),
                   [&](xml_node l) { return verseOf(l) == verse; })) {
    return false;
  }
  for (auto l : lyrics) {
    if (verseOf(l) != verse) {
      l.parent().remove_child(l);
    } else if (verse != first) {
      // One without a number is the "1".
      if (!l.attribute("number")) l.append_attribute("number");
      l.attribute("number") = first.c_str();
    }
  }
  return true;
}

// ---- Tempo and swing --------------------------------------------------------

/// What holds at the start of each measure, and at its end.
template <typename T>
struct AtMeasure {
  std::vector<std::optional<T>> start, end;
};

template <typename T, typename Change>
AtMeasure<T> spread(size_t count, std::optional<T> now,
                    const std::vector<Change>& changes,
                    T (*valueOf)(const Change&)) {
  AtMeasure<T> out;
  auto next = changes.begin();
  for (size_t m = 0; m < count; ++m) {
    auto start = now;
    for (; next != changes.end() && next->measure == m; ++next) {
      now = valueOf(*next);
      if (next->at.isZero()) start = now;
    }
    out.start.push_back(start);
    out.end.push_back(now);
  }
  return out;
}

using SwingValue = std::tuple<std::string, double, double>;

double bpmOf(const Playback::Tempo& t) { return t.bpm; }
SwingValue swingOf(const Playback::Swing& s) {
  return {s.unit, s.first, s.second};
}

void writeSwing(xml_node sound, const SwingValue& value) {
  const auto& [unit, first, second] = value;
  auto swing = sound.append_child("swing");
  if (first == second) {
    swing.append_child("straight");
    return;
  }
  swing.append_child("first").text() = decimal(first).c_str();
  swing.append_child("second").text() = decimal(second).c_str();
  swing.append_child("swing-type").text() = unit.c_str();
}

}  // namespace

std::optional<Unrolled> unroll(const Score& score) {
  const Playback playback = flowOf(score.impl());
  const auto& flow = playback.flow;
  const bool hasSigns =
      std::any_of(flow.begin(), flow.end(),
                  [](const Playback::Flow& f) { return f.hasSigns(); });
  const auto& order = playback.order;
  if (!hasSigns || order.empty()) return std::nullopt;

  const auto& parts = score.parts();
  const size_t count = flow.size();
  const auto sources = kids(score.impl().document.document_element(), "part");
  size_t size = 0;
  for (size_t p = 0; p < parts.size(); ++p) {
    if (parts[p].measures.size() != count) return std::nullopt;
    std::vector<size_t> sizes;
    for (const auto m : sources[p].children("measure")) {
      // What the model has of a measure and its notes, too.
      const Measure& read = parts[p].measures[sizes.size()];
      const Attributes& a = read.attributes;
      sizes.push_back(sizeOf(m) + 1000 + 500 * read.notes.size() +
                      200 * (a.clefs.size() + a.staffKeys.size() +
                             a.transpose.size()));
    }
    for (const size_t m : order) {
      size += sizes[m];
      if (size > kMaxSize) return std::nullopt;
    }
  }

  // The times that each measure in an ending is for. One that is not said to
  // stop is of one measure.
  std::vector<std::vector<int>> endingOf(count);
  for (size_t m = 0; m < count; ++m) {
    if (!flow[m].startsEnding || flow[m].endings.empty()) continue;
    size_t last = m;
    while (last + 1 < count && !flow[last].stopsEnding &&
           !flow[last + 1].startsEnding) {
      ++last;
    }
    if (!flow[last].stopsEnding) last = m;
    endingOf[m] = flow[m].endings;
    std::sort(endingOf[m].begin(), endingOf[m].end());
    for (size_t i = m + 1; i <= last; ++i) endingOf[i] = endingOf[m];
    m = last;
  }
  // The time of the repeat that a measure is played in, for the n-th.
  const auto timeOf = [&](size_t m, int n) {
    const auto& times = endingOf[m];
    if (times.empty()) return n;
    const auto i = static_cast<size_t>(n - 1);
    return i < times.size() ? times[i] : std::max(times.back(), n);
  };

  std::vector<int> times(count), passes;
  for (const size_t m : order) passes.push_back(++times[m]);
  const auto follows = [&](size_t k) {
    return k == 0 || order[k] == order[k - 1] + 1;
  };

  // A tempo a little after the start counts from there.
  std::optional<double> bpm;
  const auto& tempos = playback.tempos;
  if (!tempos.empty()) bpm = tempos[0].measure < 2 ? tempos[0].bpm : 120;
  const auto tempo = spread(count, bpm, tempos, bpmOf);
  // Read from the first part that has any, and so to be written there.
  const auto& others = score.impl().others;
  const auto swinging =
      std::find_if(others.begin(), others.end(), [](const auto& o) {
        const xml_node e = o.element;
        return e.child("swing") || e.child("sound").child("swing");
      });
  const size_t swingPart =
      swinging == others.end() ? 0 : static_cast<size_t>(swinging->part);
  const auto swing = spread(count, std::optional(SwingValue{"eighth", 1, 1}),
                            playback.swings, swingOf);

  auto impl = std::make_unique<Score::Impl>();
  impl->document.reset(score.impl().document);
  impl->fileSize = score.impl().fileSize;
  std::vector<std::vector<std::string>> verses(
      order.size(), std::vector<std::string>(parts.size()));
  const auto copies = kids(impl->document.document_element(), "part");
  for (size_t p = 0; p < parts.size(); ++p) {
    // What holds is read from the score, which stays as it is.
    const auto measures = kids(sources[p], "measure");
    const auto held = heldAt(measures);
    const auto lines = linesOf(measures);
    const auto marks = openAtNotes(measures);
    const auto labels = versesOf(measures);
    xml_node part = copies[p];
    part.remove_children();
    std::vector<xml_node> out;
    for (size_t k = 0; k < order.size(); ++k) {
      const size_t m = order[k];
      xml_node measure = part.append_copy(measures[m]);
      out.push_back(measure);
      stripSigns(measure, follows(k), k + 1 == order.size());
      const auto pass = static_cast<size_t>(std::max(timeOf(m, passes[k]), 1) - 1);
      if ((times[m] > 1 || pass > 0) && pass < labels.size() &&
          pickVerse(measure, labels[pass], labels[0]) && pass > 0) {
        verses[k][p] = labels[pass];
      }
      if (follows(k)) continue;
      const size_t before = order[k - 1];
      restate(measure, *held[before + 1], *held[m]);
      const bool hasTempo =
          p == 0 && tempo.start[m] && tempo.start[m] != tempo.end[before];
      const bool hasSwing = p == swingPart && swing.start[m] != swing.end[before];
      if (!hasTempo && !hasSwing) continue;
      auto sound = insertAtHead(measure, "sound");
      if (hasTempo) {
        sound.append_attribute("tempo") = decimal(*tempo.start[m]).c_str();
      }
      if (hasSwing) writeSwing(sound, *swing.start[m]);
    }
    for (size_t k = 1; k < out.size(); ++k) {
      if (follows(k)) continue;
      const size_t before = order[k - 1];
      cut(out[k - 1], *marks[before], out[k], *marks[order[k]]);
      bridge(out[k - 1], out[k], lines, *lines.openAt[before + 1],
             *lines.openAt[order[k]], score.measureLengths()[before],
             held[before]->divisions);
    }
    const size_t last = order.back();
    bridge(out.back(), {}, lines, *lines.openAt[last + 1], {},
           score.measureLengths()[last], held[last]->divisions);
  }

  impl->read();
  Unrolled result{Score(std::move(impl)), order, std::move(passes), {},
                  std::move(verses)};
  for (const Note& n : result.score.notes()) {
    const auto part = static_cast<size_t>(n.part);
    const auto measure = static_cast<size_t>(n.measure);
    const auto& copy = result.score.parts()[part].measures[measure].notes;
    const auto& source = parts[part].measures[order[measure]].notes;
    result.notes.push_back(source[static_cast<size_t>(n.id - copy.front())]);
  }
  return result;
}

}  // namespace ismel
