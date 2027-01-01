#include "PlayedMeasures.h"

#include <algorithm>
#include <iterator>

PlayedMeasures::PlayedMeasures(const ismel::Score& score,
                               const ismel::Playback& playback) {
  const auto& lengths = score.measureLengths();
  for (const size_t measure : playback.order) {
    played_.push_back({static_cast<int>(measure), length_});
    length_ += lengths[measure].toDouble() * 4;  // From whole notes.
  }
}

ismel::ScoreTime PlayedMeasures::timeAt(double quarters) const {
  const auto next = std::upper_bound(
      played_.begin(), played_.end(), quarters,
      [](double at, const Played& played) { return at < played.start; });
  if (next == played_.begin()) return {};
  const Played& played = *std::prev(next);
  return {played.measure, (quarters - played.start) / 4};
}

double PlayedMeasures::quartersAt(ismel::ScoreTime time) const {
  for (const Played& played : played_) {
    if (played.measure == time.measure) return played.start + time.at * 4;
  }
  return 0;
}
