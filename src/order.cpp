#include <algorithm>
#include <optional>

#include "ismel/playback.h"

namespace ismel {
namespace {

using Flow = Playback::Flow;

struct Repeat {
  size_t start = 0;
  int pass = 1;
  int id = 0;
  /// The measure whose unmatched :| made it, or none for one with a |:.
  std::optional<size_t> impliedBy;
};

class Player {
 public:
  explicit Player(const std::vector<Flow>& flow)
      : flow_(flow), playedOut_(flow.size()) {
    findLastPasses();
    for (size_t m = 0; m < flow.size(); ++m) {
      if (flow[m].segno && !segno_) segno_ = m;
      if (flow[m].coda && !coda_) coda_ = m;
    }
  }

  std::vector<size_t> play() {
    const size_t limit = std::max<size_t>(flow_.size() * 32, 20000);
    for (size_t steps = 0; at_ < flow_.size() && steps < limit; ++steps) {
      if (!step()) break;
    }
    return std::move(order_);
  }

 private:
  /// Plays the measure at `at_`, or skips to another. False at the end.
  bool step() {
    const Flow& m = flow_[at_];
    leaveEnding();
    // A return after a D.C. or D.S. plays no repeats, and the last of the
    // endings.
    const bool straight = jumped_ && !repeatsOnReturn_ && !inCoda_;
    if (m.startsRepeat && !straight &&
        (repeats_.empty() || repeats_.back().start != at_)) {
      open({at_, 1, 0, std::nullopt});
    }
    if (m.startsEnding && skipsEnding(m, straight)) return true;

    order_.push_back(at_);
    if (m.fine && toFine_) return false;
    if (m.toCoda && toCoda_ && coda_) {
      at_ = *coda_;
      toCoda_ = false;
      inCoda_ = true;
      repeats_.clear();
      return true;
    }
    if (m.endsRepeat && !straight && goesBack()) return true;
    if (!jumped_ && m.jump != Flow::none && jump(m)) return true;
    ++at_;
    return true;
  }

  void open(Repeat r) {
    r.id = ++ids_;
    repeats_.push_back(r);
  }

  void close() {
    if (const auto by = repeats_.back().impliedBy) playedOut_[*by] = 1;
    repeats_.pop_back();
  }

  /// Once out of a later ending, the repeat it belongs to is over.
  void leaveEnding() {
    if (!ending_ || (at_ >= ending_->from && at_ <= ending_->to)) return;
    if (!repeats_.empty() && repeats_.back().id == ending_->repeat) {
      close();
    }
    ending_.reset();
  }

  static bool isFor(const Flow& m, int pass) {
    return std::find(m.endings.begin(), m.endings.end(), pass) !=
           m.endings.end();
  }

  size_t endOfEnding(size_t m) const {
    while (m < flow_.size() && !flow_[m].stopsEnding) ++m;
    return m;
  }

  /// Goes on to the ending for this pass, if this is another.
  bool skipsEnding(const Flow& m, bool straight) {
    const int pass = straight            ? lastPass(at_)
                     : repeats_.empty() ? 1
                                         : repeats_.back().pass;
    if (isFor(m, pass) || (straight && holdsGoal(at_))) return false;
    // Not past the next repeat or a jump: those endings are of another. The
    // ending may close before its :|, so that one is let pass.
    int ends = 0;
    for (size_t s = at_ + 1; s < flow_.size(); ++s) {
      const Flow& f = flow_[s];
      if (f.startsEnding && isFor(f, pass)) {
        ending_ = Ending{s, std::min(endOfEnding(s), flow_.size() - 1),
                         repeats_.empty() ? 0 : repeats_.back().id};
        at_ = s;
        return true;
      }
      if (f.startsRepeat || f.jump != Flow::none) break;
      if (f.endsRepeat && ++ends > 1) break;
    }
    at_ = endOfEnding(at_) + 1;
    return true;
  }

  /// To the start of the repeat that ends here. False when it is played out.
  bool goesBack() {
    if (repeats_.empty()) {
      // One played out stays so, or it would go on for ever.
      if (playedOut_[at_]) return false;
      open({impliedStart(), 1, 0, at_});
    }
    Repeat& r = repeats_.back();
    // Files write 2 at each :| before a third ending.
    if (r.pass < lastPass(at_)) {
      ++r.pass;
      at_ = r.start;
      // It goes on, and is not over when the ending is left.
      if (ending_ && r.id == ending_->repeat) ending_.reset();
      return true;
    }
    close();
    return false;
  }

  size_t impliedStart() const {
    for (size_t m = at_; m-- > 0;) {
      if (flow_[m].startsRepeat) return m;
      // In the coda, not from before it.
      if (inCoda_ && flow_[m].endsRepeat) return std::max(m + 1, *coda_);
    }
    return 0;
  }

  bool jump(const Flow& m) {
    const bool capo = m.jump == Flow::daCapo;
    if (!capo && !segno_) return false;
    const size_t target = capo ? 0 : *segno_;
    jumped_ = true;
    repeats_.clear();
    std::fill(playedOut_.begin(), playedOut_.end(), 0);
    toFine_ = m.until == Flow::theFine;
    // Without a coda it is a plain D.C.
    toCoda_ = m.until == Flow::theCoda && coda_;
    repeatsOnReturn_ = (toFine_ || toCoda_) && goalIsBefore(target);
    at_ = target;
    return true;
  }

  bool isGoal(const Flow& m) const {
    return (toCoda_ && m.toCoda) || (toFine_ && m.fine);
  }

  /// Whether the ending from `m` on has the mark that the return is to reach.
  /// It is then played up to that.
  bool holdsGoal(size_t m) const {
    for (; m < flow_.size(); ++m) {
      if (isGoal(flow_[m])) return true;
      if (flow_[m].stopsEnding) return false;
    }
    return false;
  }

  /// Whether the mark to reach is only before `target`: a repeat is then the
  /// one way to it.
  bool goalIsBefore(size_t target) const {
    bool found = false;
    for (size_t m = 0; m < flow_.size(); ++m) {
      if (!isGoal(flow_[m])) continue;
      if (m >= target) return false;
      found = true;
    }
    return found;
  }

  /// How often the repeat around `m` is played: as the :| says, or as its
  /// endings go.
  int lastPass(size_t m) const { return lastPasses_[m]; }

  /// Each from the measure after it, as far as the repeat goes: up to the next
  /// one, a jump or a second :|.
  void findLastPasses() {
    lastPasses_.assign(flow_.size(), 1);
    // From the next measure on: in all, and when there was a :| before.
    int all = 1, afterEnd = 1;
    for (size_t m = flow_.size(); m-- > 0;) {
      const Flow& f = flow_[m];
      int own = 1;
      if (f.startsEnding) {
        for (const int n : f.endings) own = std::max(own, n);
      }
      lastPasses_[m] = f.endsRepeat ? std::max({own, f.endsRepeat, afterEnd})
                                    : std::max(own, all);
      afterEnd = f.endsRepeat ? own : std::max(own, afterEnd);
      all = lastPasses_[m];
      if (f.startsRepeat || f.jump != Flow::none) all = afterEnd = 1;
    }
  }

  /// A later ending that playback went on to, and the repeat it is of.
  struct Ending {
    size_t from, to;
    int repeat;
  };

  const std::vector<Flow>& flow_;
  std::vector<size_t> order_;
  std::optional<size_t> segno_, coda_;
  std::vector<Repeat> repeats_;
  std::vector<char> playedOut_;  // The measures with an unmatched :|.
  std::vector<int> lastPasses_;  // By measure.
  std::optional<Ending> ending_;
  size_t at_ = 0;
  int ids_ = 0;
  bool jumped_ = false, toFine_ = false, toCoda_ = false;
  bool inCoda_ = false, repeatsOnReturn_ = false;
};

}  // namespace

std::vector<size_t> playingOrder(const std::vector<Playback::Flow>& flow) {
  return Player(flow).play();
}

}  // namespace ismel
