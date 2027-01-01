#pragma once

#include "ScoreComponent.h"

/// A ScoreComponent that scrolls: as wide as there is room, staying at the same
/// music when laid out anew, and following the cursor.
class ScoreViewport : public juce::Viewport {
 public:
  /// See ScoreComponent.
  explicit ScoreViewport(juce::Typeface::Ptr musicFont);

  ScoreComponent& score() { return score_; }

  // To call in place of those of the component.
  void setScore(ismel::Score score);
  void setStaffSpace(float pixels);
  void setCursor(std::optional<ismel::ScoreTime> time);

  void resized() override;

 private:
  template <typename LayOut>
  void keepingPlace(LayOut layOut);

  ScoreComponent score_;
};
