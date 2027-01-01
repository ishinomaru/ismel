# JUCE example

Shows a MusicXML file (`.musicxml`, `.xml`, `.mxl`) in a
[JUCE](https://juce.com) app: zoom, transpose, click a note to pick it out, and
run a cursor through the score with its repeats. It makes no sound.

![The example](screenshot.png)

```sh
cmake -S . -B build            # Downloads JUCE 9.
cmake --build build --config Release --target IsmelExample
```

On Linux, first install
[what JUCE needs](https://github.com/juce-framework/JUCE/blob/master/docs/Linux%20Dependencies.md).

A path given as an argument to the built program is opened.

## In your own project

Copy what you need:

- `ScoreComponent`: a `juce::Component` that draws a score as wide as it is. Its
  colours are set with `setColour`, or in a `LookAndFeel`.
- `ScoreViewport`: one that scrolls and follows the cursor.
- `PlayedMeasures`: from quarter notes since the start to a place in the score.
  In a plugin, give it the PPQ position of the host, and the result to
  `ScoreViewport::setCursor`.

```cmake
add_subdirectory(ismel)
juce_add_binary_data(MyData SOURCES ismel/flutter/fonts/Bravura.otf)
target_link_libraries(MyPlugin PRIVATE ismel MyData)
```

```cpp
ScoreViewport view{juce::Typeface::createSystemTypefaceFor(
    BinaryData::Bravura_otf, BinaryData::Bravura_otfSize)};

view.setBounds(getLocalBounds());  // In resized().
// Throws std::length_error for a score larger than any real one.
if (auto score = ismel::Score::parse(xml)) view.setScore(std::move(*score));
```

These belong to the message thread. Parsing and
laying out take memory, so keep them off the audio thread.

## Licences

The code here is under the [MIT License](../../LICENSE), like ISMEL. JUCE is not
part of this repository and has
[its own licence](https://github.com/juce-framework/JUCE/blob/master/LICENSE.md):
the AGPLv3 or a commercial one. What you build with it has to follow the one you
choose. The font, Bravura, is under the
[SIL Open Font License](../../flutter/fonts/OFL.txt).
