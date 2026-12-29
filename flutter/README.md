# ismel_flutter

Draws and edits MusicXML scores with [ISMEL](../README.md), on Android, iOS,
macOS and Windows. A build hook compiles the C++ sources, so the target's C++
toolchain is needed.

```yaml
dependencies:
  ismel_flutter:
    git:
      url: https://github.com/ishinomaru/ismel.git
      path: flutter
```

```dart
import 'package:ismel_flutter/ismel_flutter.dart';

const space = 8.0; // Pixels between two staff lines.
final texts = ScoreTexts(const ScoreTheme());
final score = Score.parse(bytes); // MusicXML in UTF-8.

Widget build(BuildContext context) => LayoutBuilder(
  builder: (context, constraints) => ScoreView(
    layout: ScoreLayout(
      score,
      width: constraints.maxWidth / space,
      measureText: texts.measure,
    ),
    texts: texts,
    space: space,
  ),
);
```

An app keeps its `ScoreLayout` and makes another only when the score or the
width changes. After an edit such as `score.setPitch(note, pitch)`, lay the
score out again.

- `Score`: reads MusicXML, edits it and writes it back.
- `ScoreLayout`: where everything goes: in systems of a given width, in one
  endless system, or on pages. It also tells where things are: notes, times,
  measures, lyrics, the staves of a part, and points that stay with their music
  (`ScoreAnchor`).
- `ScoreView`: draws a layout, scrolls, follows a cursor and zooms.
  `ScoreViewController` moves it, and tells where to place widgets over
  it. `colors` gives notes colours that may change with each frame.
- `ScoreLayer`: something of the host's own that is drawn with the score.
- `FollowPath` and `Playhead`: for a score that flows evenly past a line.
- `paintScore`: draws a page or a stretch onto any canvas.

To flash a tapped note, with an `AnimationController` named `flash`, set `colors`
to:

```dart
flash.drive(
  Animatable.fromCallback((t) => {note: blue.withValues(alpha: 1 - t)}),
)
```

`example/` is an app to try scores in.
