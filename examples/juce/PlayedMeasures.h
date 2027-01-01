#pragma once

#include <ismel/layout.h>
#include <ismel/playback.h>

#include <vector>

/// Leads from a count of quarter notes since the start, as a transport has it
/// (juce::AudioPlayHead::PositionInfo::getPpqPosition), to the place in the
/// score, with its repeats and jumps taken.
class PlayedMeasures {
 public:
  PlayedMeasures(const ismel::Score& score, const ismel::Playback& playback);

  /// Of the whole score, in quarter notes.
  double length() const { return length_; }
  ismel::ScoreTime timeAt(double quarters) const;
  /// When a time is first played, or 0 if it never is.
  double quartersAt(ismel::ScoreTime time) const;

 private:
  struct Played {
    int measure;
    double start;
  };
  std::vector<Played> played_;
  double length_ = 0;
};
