# Example

Opens a MusicXML file (`.musicxml`, `.xml`, `.mxl`), lays it out on systems, on
pages or on one endless system, and edits it: tap a note, then use the bar at the
bottom or the keyboard. Tap a part's name or clef to pick out its staves, hold
to put the cursor there, and pinch to zoom.

| Key | Edit |
|---|---|
| ↑ ↓ | A semitone up or down; on a rest, puts a note there |
| Shift + ↑ ↓ | An octave |
| ← → | The note before or after |
| Delete or Backspace | Takes the note out |
| Ctrl + Z, or Cmd + Z | Undo |
| Space, Page Down / Page Up | A screen on or back |

```sh
flutter run -d windows        # or macos, or an Android or iOS device
```

A path given as an argument to the built program is opened, but not on macOS:
the app is sandboxed there and reads only files chosen in the dialog.
