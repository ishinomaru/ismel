# Changelog

The C++ library and the Flutter package share a version. Before 1.0, a minor
version may change the API.

## Unreleased

- `examples/juce`: a JUCE app, with a component that draws scores.
- `Score`: title, composer, time signatures and the exact onsets of notes, also
  from C and Dart.
- `Playback`: a crescendo or diminuendo written as words is a wedge, and slides
  tell which note they leave.
- `ScoreView.isPlaying`: a cursor that is only put somewhere does not take the
  view with it.
- `LayoutOptions::lyricText`: lyrics to be drawn otherwise than written.
- `LayoutOptions::measureNumbers`: also at every measure.
- `LayoutOptions::titleSize`.
- `ScoreView` tells of taps beside the score, goes both ways with one finger, and
  keeps the top of an endless score made larger. `leastSpace` and `mostSpace`
  bound a pinch. A long touch, or one that stops a fling, is no tap.
- `ScorePlaces.offsetsOf`: several points tied to a measure at once.
  `ScoreAnchor.lead` may be null, as it is without one.
- `Score.staffCountOf`, `ismel_score_part_staves`.
- `ScoreCursorShape.hairline`, `ScoreView.cursorColor`. The clef and key held at
  the left edge are faint, and layers go on over them.
- Layers of a `ScoreView` may reach over the edge of the layout.
- `ScoreView` draws signs and texts in one call, from an image that has each once. `ScorePainter.pixelRatio` does so for a painter of one's own.
- A `Score` takes half the memory.
- Faster: transposing takes a bit more than half the time, reading and writing two
  thirds, laying out and `playback()` three quarters, a piece of an endless score
  is drawn without a look at all of it, and the first frame after an edit without
  another image of the signs and texts.
- `ismel_glyph_box`.
- The names of parts may have several lines.
- Drawn: the blank space of `<measure-distance>` within a system, with the clef
  and key once more after it, `<non-arpeggiate>`, and `<falloff>`, `<doit>`,
  `<plop>` and `<scoop>`. The measures of a system may so stand apart.

## 0.1.0

First public version.

- Reads, edits, transposes, lays out and writes partwise MusicXML, writes out its
  repeats, and tells what it says about playback.
- `ismel_flutter`: draws scores, scrolls and zooms them, and follows a cursor.
