#include "ScoreComponent.h"

#include <cmath>

namespace {

constexpr float kMargin = 3;  // Around the score, in staff spaces.
constexpr double kCursorWidth = 1.2;
// How far a glyph may go from its x, and a text past its width.
constexpr float kReach = 6;

juce::Point<float> pointOf(double x, double y) {
  return juce::Point<double>(x, y).toFloat();
}

juce::String toString(std::string_view text) {
  return juce::String::fromUTF8(text.data(), static_cast<int>(text.size()));
}

/// `size` is that of the em, which JUCE calls the point height.
juce::Font fontOf(ismel::TextStyle style, float size) {
  const bool fret = style == ismel::TextStyle::fret;
  int flags = juce::Font::plain;
  if (style == ismel::TextStyle::words) flags = juce::Font::italic;
  if (style == ismel::TextStyle::tempo ||
      style == ismel::TextStyle::rehearsal) {
    flags = juce::Font::bold;
  }
  return juce::Font(
      juce::FontOptions(fret ? juce::Font::getDefaultSansSerifFontName()
                             : juce::Font::getDefaultSerifFontName(),
                        size, flags)
          .withPointHeight(size));
}

}  // namespace

ScoreComponent::ScoreComponent(juce::Typeface::Ptr musicFont)
    : musicFont_(std::move(musicFont)) {
  jassert(musicFont_ != nullptr);  // The data is not that of a font.
}

void ScoreComponent::setScore(ismel::Score score) {
  layOut(std::move(score), space_);
}

void ScoreComponent::setStaffSpace(float pixels) {
  if (pixels != space_) layOut(std::nullopt, pixels);
}

void ScoreComponent::resized() {
  if (getWidth() != width_) layOut(std::nullopt, space_);
}

void ScoreComponent::lookAndFeelChanged() {
  widths_.clear();  // It may have other fonts.
  layOut(std::nullopt, space_);
}

/// Of a new score, or of the one there is.
void ScoreComponent::layOut(std::optional<ismel::Score> score, float space) {
  const int width = getWidth();
  const auto& shown = score ? score : score_;
  ismel::Layout layout;
  if (shown) {
    ismel::LayoutOptions options;
    // Not 0, which would mean an endless system.
    options.width = juce::jmax(20.0f, static_cast<float>(width) / space -
                                          2 * kMargin);
    options.measureText = [this](std::string_view text, ismel::TextStyle style,
                                 double size) {
      return measure(text, style, size);
    };
    layout = ismel::layOut(*shown, options);
  }
  layout_ = std::move(layout);
  if (score) score_ = std::move(score);
  width_ = width;
  space_ = space;
  setSize(width, juce::roundToInt(std::ceil(
                     (static_cast<float>(layout_.height) + 2 * kMargin) *
                     space)));
  repaint();
}

double ScoreComponent::measure(std::string_view text, ismel::TextStyle style,
                               double size) {
  const auto [known, isNew] =
      widths_.try_emplace({std::string(text), style}, 0.0);
  if (isNew) {
    // Large, so that no rounding to pixels shows.
    constexpr float em = 100;
    known->second = juce::GlyphArrangement::getStringWidth(fontOf(style, em),
                                                           toString(text)) /
                    em;
  }
  return known->second * size;
}

void ScoreComponent::select(ismel::NoteId note) {
  if (note == selected_) return;
  selected_ = note;
  repaint();
}

void ScoreComponent::setCursor(std::optional<ismel::ScoreTime> time) {
  repaint(cursorBounds().getSmallestIntegerContainer());
  cursor_ = time;
  repaint(cursorBounds().getSmallestIntegerContainer());
}

juce::AffineTransform ScoreComponent::toPixels() const {
  return juce::AffineTransform::translation(kMargin, kMargin).scaled(space_);
}

ismel::ScoreTime ScoreComponent::timeAt(juce::Point<int> point) const {
  const auto at = point.toFloat().transformedBy(toPixels().inverted());
  return layout_.timeAt(at.x, at.y);
}

juce::Rectangle<int> ScoreComponent::systemBounds(ismel::ScoreTime time) const {
  const auto place = layout_.placeOf(time.measure, time.at);
  if (place.system < 0) return {};
  const auto& system = layout_.systems[static_cast<size_t>(place.system)];
  return juce::Rectangle<float>(pointOf(system.x, system.top),
                                pointOf(system.x + system.width, system.bottom))
      .transformedBy(toPixels())
      .getSmallestIntegerContainer();
}

juce::Rectangle<float> ScoreComponent::cursorBounds() const {
  if (!cursor_) return {};
  const auto place = layout_.placeOf(cursor_->measure, cursor_->at);
  if (place.system < 0) return {};
  const auto& system = layout_.systems[static_cast<size_t>(place.system)];
  return juce::Rectangle<float>(
             pointOf(place.x, system.y - 1),
             pointOf(place.x + kCursorWidth, system.y + system.height + 1))
      .transformedBy(toPixels());
}

juce::Colour ScoreComponent::colourOf(ColourIds id) const {
  if (isColourSpecified(id) || getLookAndFeel().isColourSpecified(id)) {
    return findColour(id);
  }
  switch (id) {
    case paperColourId: return juce::Colours::white;
    case inkColourId: return juce::Colours::black;
    case selectedColourId: return juce::Colour(0xff1769e0);
    case cursorColourId: return juce::Colour(0x661769e0);
  }
  return {};
}

const juce::Path& ScoreComponent::glyph(char32_t code) {
  const auto [known, isNew] = glyphs_.try_emplace(code);
  if (isNew) {
    if (const auto index = musicFont_->getNominalGlyphForCodepoint(
            static_cast<juce::juce_wchar>(code))) {
      musicFont_->getOutlineForGlyph(static_cast<int>(*index), known->second);
    }
  }
  return known->second;
}

void ScoreComponent::paint(juce::Graphics& g) {
  g.fillAll(colourOf(paperColourId));

  const auto clip =
      g.getClipBounds().toFloat().transformedBy(toPixels().inverted());
  const ismel::ItemCounts end{layout_.glyphs.size(), layout_.lines.size(),
                              layout_.beams.size(),  layout_.curves.size(),
                              layout_.texts.size(),  layout_.notes.size()};
  const auto& systems = layout_.systems;
  // What comes before the first system is the title.
  if (systems.empty() || clip.getY() < systems.front().top) {
    paintItems(g, {}, systems.empty() ? end : systems.front().before);
  }
  for (size_t i = 0; i < systems.size(); ++i) {
    if (systems[i].bottom < clip.getY() || systems[i].top > clip.getBottom()) {
      continue;
    }
    paintItems(g, systems[i].before,
               i + 1 < systems.size() ? systems[i + 1].before : end);
  }

  g.setColour(colourOf(cursorColourId));
  g.fillRect(cursorBounds());
}

void ScoreComponent::paintItems(juce::Graphics& g,
                                const ismel::ItemCounts& from,
                                const ismel::ItemCounts& to) {
  const auto toPixels = this->toPixels();
  const auto pixels = [this](double length) {
    return static_cast<float>(length) * space_;
  };
  const auto ink = colourOf(inkColourId);
  const auto selected = colourOf(selectedColourId);
  const auto setColourOf = [&](ismel::NoteId note) {
    g.setColour(note != ismel::kNoNote && note == selected_ ? selected : ink);
  };
  // A cursor that moves repaints only a narrow strip.
  const auto clip = g.getClipBounds()
                        .toFloat()
                        .transformedBy(toPixels.inverted())
                        .expanded(kReach, 0);
  const auto isOutside = [&](double x1, double x2) {
    return juce::jmax(x1, x2) < clip.getX() ||
           juce::jmin(x1, x2) > clip.getRight();
  };

  for (size_t i = from.lines; i < to.lines; ++i) {
    const auto& item = layout_.lines[i];
    if (isOutside(item.x1, item.x2)) continue;
    setColourOf(item.note);
    const juce::Line<float> line(
        pointOf(item.x1, item.y1).transformedBy(toPixels),
        pointOf(item.x2, item.y2).transformedBy(toPixels));
    if (item.dash > 0) {
      const float dashes[] = {pixels(item.dash), pixels(item.dash)};
      g.drawDashedLine(line, dashes, 2, pixels(item.width));
    } else {
      g.drawLine(line, pixels(item.width));
    }
  }

  for (size_t i = from.beams; i < to.beams; ++i) {
    const auto& item = layout_.beams[i];
    if (isOutside(item.x1, item.x2)) continue;
    setColourOf(item.note);
    const double half = item.height / 2;
    juce::Path path;
    path.startNewSubPath(pointOf(item.x1, item.y1 - half));
    path.lineTo(pointOf(item.x2, item.y2 - half));
    path.lineTo(pointOf(item.x2, item.y2 + half));
    path.lineTo(pointOf(item.x1, item.y1 + half));
    path.closeSubPath();
    g.fillPath(path, toPixels);
  }

  for (size_t i = from.curves; i < to.curves; ++i) {
    const auto& item = layout_.curves[i];
    if (isOutside(item.x1, item.x4)) continue;
    setColourOf(item.note);
    // There and back, apart in the middle.
    const double d = (item.middleWidth - item.endWidth) * 2 / 3;
    juce::Path path;
    path.startNewSubPath(pointOf(item.x1, item.y1));
    path.cubicTo(pointOf(item.x2, item.y2 - d), pointOf(item.x3, item.y3 - d),
                 pointOf(item.x4, item.y4));
    path.cubicTo(pointOf(item.x3, item.y3 + d), pointOf(item.x2, item.y2 + d),
                 pointOf(item.x1, item.y1));
    path.closeSubPath();
    g.fillPath(path, toPixels);
    g.strokePath(path,
                 juce::PathStrokeType(pixels(item.endWidth),
                                      juce::PathStrokeType::curved),
                 toPixels);
  }

  for (size_t i = from.glyphs; i < to.glyphs; ++i) {
    const auto& item = layout_.glyphs[i];
    if (isOutside(item.x, item.x)) continue;
    setColourOf(item.note);
    g.fillPath(glyph(item.code),
               juce::AffineTransform::scale(static_cast<float>(4 * item.scale))
                   .translated(pointOf(item.x, item.y))
                   .followedBy(toPixels));
  }

  for (size_t i = from.texts; i < to.texts; ++i) {
    const auto& item = layout_.texts[i];
    if (isOutside(item.x, item.x + item.width)) continue;
    setColourOf(item.note);
    const auto at = pointOf(item.x, item.y).transformedBy(toPixels);
    juce::GlyphArrangement text;
    text.addLineOfText(fontOf(item.style, pixels(item.size)),
                       toString(item.text), at.x, at.y);
    text.draw(g);
  }
}

void ScoreComponent::mouseUp(const juce::MouseEvent& event) {
  if (event.mouseWasDraggedSinceMouseDown() || !onClick) return;
  const auto at = event.position.transformedBy(toPixels().inverted());
  onClick(layout_.noteAt(at.x, at.y));
}
