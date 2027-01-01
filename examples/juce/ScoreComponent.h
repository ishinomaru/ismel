#pragma once

#include <ismel/layout.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

/// Draws a score, with its systems broken to fit the width of the component. The
/// height it sets itself, to what that takes. ScoreViewport scrolls one.
class ScoreComponent : public juce::Component {
 public:
  /// To set here or in a LookAndFeel. Without, it is black on white.
  enum ColourIds {
    paperColourId = 0x15e1000,
    inkColourId,
    selectedColourId,
    cursorColourId,
  };

  /// `musicFont` is Bravura, or another font with the glyphs of SMuFL.
  explicit ScoreComponent(juce::Typeface::Ptr musicFont);

  /// Lays the score out. Call it again after an edit. It throws what
  /// ismel::layOut does, and then changes nothing.
  void setScore(ismel::Score score);
  /// The pixels between two staff lines.
  void setStaffSpace(float pixels);
  float staffSpace() const { return space_; }

  void select(ismel::NoteId note);
  void setCursor(std::optional<ismel::ScoreTime> time);

  /// The time nearest to a point, and the system of a time, both of this
  /// component. The bounds are empty for a time that is not in the score.
  ismel::ScoreTime timeAt(juce::Point<int> point) const;
  juce::Rectangle<int> systemBounds(ismel::ScoreTime time) const;

  /// Given ismel::kNoNote for a click beside the notes.
  std::function<void(ismel::NoteId)> onClick;

  void paint(juce::Graphics& g) override;
  void resized() override;
  void mouseUp(const juce::MouseEvent& event) override;
  void colourChanged() override { repaint(); }
  void lookAndFeelChanged() override;

 private:
  void layOut(std::optional<ismel::Score> score, float space);
  double measure(std::string_view text, ismel::TextStyle style, double size);
  void paintItems(juce::Graphics& g, const ismel::ItemCounts& from,
                  const ismel::ItemCounts& to);
  const juce::Path& glyph(char32_t code);
  juce::Colour colourOf(ColourIds id) const;

  /// From staff spaces.
  juce::AffineTransform toPixels() const;
  juce::Rectangle<float> cursorBounds() const;

  std::optional<ismel::Score> score_;
  ismel::Layout layout_;
  int width_ = 0;  // That it is laid out for.
  float space_ = 8;
  ismel::NoteId selected_ = ismel::kNoNote;
  std::optional<ismel::ScoreTime> cursor_;

  juce::Typeface::Ptr musicFont_;
  std::map<char32_t, juce::Path> glyphs_;  // With an em of 1.
  std::map<std::pair<std::string, ismel::TextStyle>, double> widths_;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ScoreComponent)
};
