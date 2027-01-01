#include "ScoreViewport.h"

ScoreViewport::ScoreViewport(juce::Typeface::Ptr musicFont)
    : score_(std::move(musicFont)) {
  setViewedComponent(&score_, false);
  setScrollBarsShown(true, false);
}

void ScoreViewport::setScore(ismel::Score score) {
  keepingPlace([&] { score_.setScore(std::move(score)); });
}

void ScoreViewport::setStaffSpace(float pixels) {
  keepingPlace([&] { score_.setStaffSpace(pixels); });
}

void ScoreViewport::setCursor(std::optional<ismel::ScoreTime> time) {
  score_.setCursor(time);
  const auto system = time ? score_.systemBounds(*time) : juce::Rectangle<int>();
  // As before the start, where a host may count in.
  if (system.isEmpty()) return;
  const auto seen = getViewArea();
  if (system.getY() < seen.getY() || system.getBottom() > seen.getBottom()) {
    setViewPosition(0, system.getY());
  }
}

void ScoreViewport::resized() {
  juce::Viewport::resized();
  keepingPlace([this] {
    // Whether the bar shows or not, as that depends on the height this makes.
    score_.setSize(getWidth() - getScrollBarThickness(), score_.getHeight());
  });
}

/// Scrolls back to the system that was at the top.
template <typename LayOut>
void ScoreViewport::keepingPlace(LayOut layOut) {
  const auto top = getViewPosition();
  const auto time = score_.timeAt(top);
  const int offset = top.y - score_.systemBounds(time).getY();
  layOut();
  if (top.y > 0) {
    setViewPosition(0, score_.systemBounds(time).getY() + offset);
  }
}
