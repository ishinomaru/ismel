# ISMEL

**I**shinomaru's **S**heet **M**usic **E**ngraving **L**ibrary.

A C++17 library that reads, edits and lays out MusicXML scores, for any host
that can draw glyphs, lines and text. It reads uncompressed, partwise MusicXML;
unpacking an `.mxl` is up to the host. A Flutter package comes with it, and a
JUCE component to copy.

![A score drawn by the JUCE example](examples/juce/screenshot.png)

```cpp
#include "ismel/layout.h"

std::string error;
auto score = ismel::Score::parse(xml, &error);  // Empty if it cannot be read.
if (score) {
  score->setPitch(0, {'E', -1, 4});  // The first note becomes an E flat.
  const ismel::Layout layout = ismel::layOut(*score);  // What to draw, and where.
  const std::string edited = score->toXml();
}
```

With CMake, `add_subdirectory` this folder and link to `ismel`. For Flutter, see
[flutter/README.md](flutter/README.md).

- `include/ismel/`: the C++ API, and `c_api.h` for other languages. `src/`:
  the library.
- `flutter/`: a Flutter package on the C API, with a
  [sample app](flutter/example/README.md).
- `examples/juce/`: a [JUCE app](examples/juce/README.md) on the C++ API.
- `flutter/fonts/`: Bravura 1.482 (SIL OFL). It is there because Flutter takes
  fonts only from inside the package. `src/glyphs.h` is made from its metadata by
  `tools/make_glyphs.py`.
- `third_party/pugixml/`: pugixml 1.16 (MIT), unmodified.
- `tests/`: `tests/fixtures` holds scores, and what OpenSheetMusicDisplay reads
  from each (`*.expected.txt`), to compare with. `tools/ir_to_expected.js` made
  these from data of another app, which is not in this repository. For `tab` the
  hammer-ons and pull-offs were left out, as OpenSheetMusicDisplay takes them for
  ties.

## Build and test

```sh
cmake -S . -B build            # -DISMEL_ASAN=ON for sanitizers
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

On other scores (the tests are built in `build/tests` and the tools in `build`;
with Visual Studio, in a `Release` folder there):

```sh
test_osmd <folder of *.musicxml with *.expected.txt> ...
test_random_edits <folder of *.musicxml> <edits per score>
test_layout <folder of *.musicxml>
```

`tests/layouts/*.layout.txt` hold where all of a score is drawn. After a change
that is meant to move things, look at the scores with `render_svg`, then write
them again with `test_layout --write`.

To see which of many scores a change has touched, whether in what is drawn, in
playback, transposed or written out:

```sh
digest <folder of scores> ... > before.txt             # before the change
digest --against before.txt <folder of scores> ...     # and after it
```

To look at a score without an app:

```sh
render_svg score.musicxml score.svg [width in staff spaces] [URL of Bravura.otf]
```

## Layout

`layOut` returns glyphs, lines, beams, curves and texts with their places, in
staff spaces with y down, and the note each belongs to. The host draws them, and
measures text through a callback.

With `LayoutOptions::page` the systems go on pages. An endless layout (width 0)
also says which clef and key to hold at its left edge.

Some MusicXML marks are not drawn yet: `<bracket>`, and the lyrics of grace
notes. They are kept when the score is written back.

`placeOf` and `timeAt` tell where a time of the score is and what time a point
is at, for a cursor. These are times in the score as
written; for repeats and tempo see Playback.

## Playback

`playbackOf` says what a score has about how it sounds: instruments, tones with
their articulations, tremolos and slides, grace notes, lyrics, dynamics, tempos,
chord symbols, and the signs that lead from measure to measure. They are facts
as written; the host decides how a staccato or a forte sounds.

`Playback::order` lists the measures in the order they are played. `unroll` makes a score that is
written out in that order, and says where each of its measures and notes comes
from.

## Transposition

`transposed` returns the score moved by some semitones, or with its transposing
instruments written as they sound. Its notes have the same ids. To show solfège
under the notes, set `LayoutOptions::solfege` to the syllables. To draw lyrics
otherwise than they are written, set `LayoutOptions::lyricText`.

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md). Opening a pull request assigns the
copyright in it to the owner.

## License

MIT: see [LICENSE](LICENSE). pugixml and Bravura have their own, which are also
in [flutter/LICENSE](flutter/LICENSE) for the notices of an app.
