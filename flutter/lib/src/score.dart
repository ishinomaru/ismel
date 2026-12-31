import 'dart:convert';
import 'dart:ffi';
import 'dart:typed_data';

import 'package:ffi/ffi.dart';

import 'bindings.dart';
import 'playback.dart';
import 'search.dart';

/// A written pitch.
class Pitch {
  const Pitch(this.step, this.octave, [this.alter = 0]);

  /// The key `midi` with a sharp, or a flat, where it needs one.
  factory Pitch.fromMidi(int midi, {bool flats = false}) {
    const steps = 'CDEFGAB';
    const keys = [0, 2, 4, 5, 7, 9, 11];
    final key = midi % 12;
    final natural = keys.indexOf(key);
    final alter = natural >= 0
        ? 0
        : flats
        ? -1
        : 1;
    return Pitch(steps[keys.indexOf(key - alter)], midi ~/ 12 - 1, alter * 1.0);
  }

  /// 'A' to 'G'.
  final String step;
  final int octave;

  /// In semitones.
  final double alter;

  @override
  String toString() {
    final sign = switch (alter) {
      0 => '',
      1 => '♯',
      -1 => '♭',
      2 => '𝄪',
      -2 => '𝄫',
      _ => '(${alter > 0 ? '+' : ''}$alter)',
    };
    return '$step$sign$octave';
  }
}

/// A time in a score as written, without repeats: whole notes from the start of
/// a measure.
typedef ScoreTime = ({int measure, double at});

/// A note or rest of a score.
class Note {
  const Note({
    required this.id,
    required this.part,
    required this.measure,
    required this.staff,
    required this.start,
    required this.onset,
    required this.duration,
    required this.pitch,
    required this.midi,
    required this.isRest,
    required this.isChord,
    required this.isGrace,
    required this.tiedTo,
  });

  /// Good until the next edit.
  final int id;
  final int part;
  final int measure;

  /// From 1.
  final int staff;

  /// From the start of the score, in whole notes.
  final double start;

  /// From the start of its measure, exactly: in lowest terms, of a whole note.
  final ({int numerator, int denominator}) onset;
  final double duration;

  /// Null for a rest or an unpitched note.
  final Pitch? pitch;
  final int? midi;
  final bool isRest;

  /// Sounds with the note before it.
  final bool isChord;
  final bool isGrace;
  final int? tiedTo;
}

enum EditError {
  noSuchNote,
  isRest,
  notRest,
  notPitched,
  badPitch,
  pitchInChord,
  noNoteValue,
  failed,
}

/// A page and its margins, in staff spaces. As it is here, an A4 one.
class PageSize {
  const PageSize({
    this.width = 119.05,
    this.height = 168.37,
    this.left = 5.67,
    this.top = 5.67,
    this.right = 5.67,
    this.bottom = 5.67,
  });

  final double width, height, left, top, right, bottom;

  @override
  bool operator ==(Object other) =>
      other is PageSize &&
      other.width == width &&
      other.height == height &&
      other.left == left &&
      other.top == top &&
      other.right == right &&
      other.bottom == bottom;

  @override
  int get hashCode => Object.hash(width, height, left, top, right, bottom);
}

/// What came of an edit.
class EditResult {
  const EditResult(this.error, this.note);

  /// Null when it went through. The score is as it was otherwise.
  final EditError? error;

  /// The note made or changed.
  final int? note;
}

/// A score read from partwise MusicXML, and the edits on it.
class Score implements Finalizable {
  Score._(this.handle, this.partNames, int xmlLength) {
    // So that the garbage collector knows what an unused score holds: about
    // this much, for the document and the notes.
    _finalizer.attach(
      this,
      handle.cast(),
      detach: this,
      externalSize: 4 * xmlLength,
    );
  }

  factory Score._made(Pointer<ismel_score> handle) {
    const xmlOfNote = 300; // About.
    return Score._(
      handle,
      _namesOf(handle),
      xmlOfNote * ismel_score_note_count(handle),
    );
  }

  static final _finalizer = NativeFinalizer(
    Native.addressOf<NativeFunction<Void Function(Pointer<ismel_score>)>>(
      ismel_score_free,
    ).cast(),
  );

  /// Throws a [FormatException] for anything but partwise MusicXML in UTF-8.
  factory Score.parse(Uint8List xml) => using((arena) {
    const errorSize = 256;
    final bytes = arena<Uint8>(xml.length + 1);
    bytes.asTypedList(xml.length).setAll(0, xml);
    final error = arena<Uint8>(errorSize);
    final handle = ismel_score_parse(
      bytes,
      xml.length,
      error.cast(),
      errorSize,
    );
    if (handle == nullptr) {
      final text = error.asTypedList(errorSize);
      throw FormatException(
        utf8.decode(text.sublist(0, text.indexOf(0)), allowMalformed: true),
      );
    }
    return Score._(handle, _namesOf(handle), xml.length);
  });

  static List<String> _namesOf(Pointer<ismel_score> handle) => [
    for (var i = 0; i < ismel_score_part_count(handle); i++)
      ismel_score_part_name(handle, i).toDartString(),
  ];

  /// The score with its repeats, endings and jumps written out, to be read
  /// straight through. A measure played several times has the k-th verse the
  /// k-th time. Null when there is nothing to write out.
  ///
  /// It is not for editing: edit this one, and take this again.
  Score? unrolled() {
    final other = ismel_score_unroll(handle);
    return other == nullptr ? null : Score._made(other);
  }

  /// The score moved by so many semitones, but for percussion, and with
  /// [concertPitch] the parts of transposing instruments written as they sound.
  /// Keys and chord names move along, and frets and chord diagrams go.
  ///
  /// The notes keep their ids, and what is [unrolled] its sources.
  Score transposed({int semitones = 0, bool concertPitch = false}) {
    final other = ismel_score_transpose(
      handle,
      semitones,
      concertPitch ? 1 : 0,
    );
    if (other == nullptr) throw const OutOfMemoryError();
    return Score._made(other);
  }

  /// Where a measure comes from in the score this was [unrolled] from, and
  /// which time through that is, from 1. In any other score, itself.
  ({int measure, int pass})? sourceOfMeasure(int measure) {
    final source = ismel_score_source_measure(handle, measure);
    if (source < 0) return null;
    return (measure: source, pass: ismel_score_pass(handle, measure));
  }

  /// The same for a note.
  int? sourceOfNote(int note) {
    final source = ismel_score_source_note(handle, note);
    return source < 0 ? null : source;
  }

  /// The verse sung as the first in a measure of an [unrolled] score, or null
  /// where the verses are as written.
  String? sourceOfVerse(int measure, int part) {
    final verse = ismel_score_source_verse(
      handle,
      measure,
      part,
    ).toDartString();
    return verse.isEmpty ? null : verse;
  }

  final Pointer<ismel_score> handle;
  final List<String> partNames;

  /// How many staves a part ever has; 0 for an unknown part.
  int staffCountOf(int part) => ismel_score_part_staves(handle, part);

  int get measureCount => ismel_score_measure_count(handle);

  /// In whole notes; 0 for an unknown measure.
  double measureLength(int measure) =>
      ismel_score_measure_length(handle, measure);

  /// In whole notes from the start of the score; for [measureCount], its end.
  double measureStart(int measure) =>
      ismel_score_measure_start(handle, measure);

  /// The measure at so many whole notes from the start, and how far into it.
  /// What is past the end is past that of the last measure.
  ScoreTime timeAt(double wholes) {
    final measure = lastWhere(measureCount, (m) => measureStart(m) <= wholes);
    return (measure: measure, at: wholes - measureStart(measure));
  }

  /// As its file has them, or ''.
  String get title => _line(ismel_score_title);
  String get composer => _line(ismel_score_composer);

  String _line(Pointer<Utf8> Function(Pointer<ismel_score>) read) {
    final text = read(handle);
    if (text == nullptr) throw const OutOfMemoryError();
    try {
      // As the file may hold what is not UTF-8.
      return utf8.decode(
        text.cast<Uint8>().asTypedList(text.length),
        allowMalformed: true,
      );
    } finally {
      ismel_string_free(text);
    }
  }

  /// The time signature in force at the start of a measure, in the first part:
  /// (5, 8) for 3+2/8, and (7, 8) for 2/4 + 3/8. Null without one.
  ({int beats, int beatType})? timeSignatureOf(int measure) => using((arena) {
    final beats = arena<Int32>(), type = arena<Int32>();
    return ismel_score_time_signature(handle, measure, beats, type) == 0
        ? null
        : (beats: beats.value, beatType: type.value);
  });

  int get noteCount => ismel_score_note_count(handle);

  /// The page its file asks for, or null.
  PageSize? get pageSize => using((arena) {
    final page = arena<ismel_page_size>();
    if (ismel_score_page_size(handle, page) == 0) return null;
    final p = page.ref;
    return PageSize(
      width: p.width,
      height: p.height,
      left: p.left,
      top: p.top,
      right: p.right,
      bottom: p.bottom,
    );
  });

  /// Which verse one of a note's lyrics belongs to, as its file calls it: see
  /// [LyricBox]. Null when there is none, or it has no name.
  String? verseOf(int note, int lyric) {
    final verse = ismel_score_lyric_verse(handle, note, lyric).toDartString();
    return verse.isEmpty ? null : verse;
  }

  /// Frees the memory now, and not when the garbage is collected. Nothing else
  /// may be called afterwards.
  void dispose() {
    _finalizer.detach(this);
    ismel_score_free(handle);
  }

  /// The score as MusicXML.
  Uint8List toXml() => _text(ismel_score_xml);

  /// What the score says about how it sounds, as it is now.
  Playback playback() => Playback.fromJson(
    _json.convert(_text(ismel_score_playback))! as Map<String, Object?>,
  );

  // In one, they make no string of it in between.
  static final _json = const Utf8Decoder(
    allowMalformed: true,
  ).fuse(const JsonDecoder());

  Uint8List _text(
    Pointer<Utf8> Function(Pointer<ismel_score>, Pointer<Int64>) write,
  ) => using((arena) {
    final length = arena<Int64>();
    final text = write(handle, length);
    if (text == nullptr) throw const OutOfMemoryError();
    try {
      return Uint8List.fromList(text.cast<Uint8>().asTypedList(length.value));
    } finally {
      ismel_string_free(text);
    }
  });

  Note? note(int id) => using((arena) => _read(id, arena<ismel_note>()));

  /// All of them, rests included, by part, measure and the order of the file.
  List<Note> notes() => using((arena) {
    final n = arena<ismel_note>();
    return [for (var id = 0; id < noteCount; id++) ?_read(id, n)];
  });

  Note? _read(int id, Pointer<ismel_note> n) {
    if (ismel_score_note(handle, id, n) == 0) return null;
    final x = n.ref;
    return Note(
      id: id,
      part: x.part,
      measure: x.measure,
      staff: x.staff,
      start: x.start,
      onset: (numerator: x.onset_numerator, denominator: x.onset_denominator),
      duration: x.duration,
      pitch: x.step == 0
          ? null
          : Pitch(String.fromCharCode(x.step), x.octave, x.alter),
      midi: x.midi < 0 ? null : x.midi,
      isRest: x.is_rest != 0,
      isChord: x.is_chord != 0,
      isGrace: x.is_grace != 0,
      tiedTo: x.tied_to < 0 ? null : x.tied_to,
    );
  }

  /// Moves a note, and those tied to it.
  EditResult setPitch(int id, Pitch pitch) =>
      _withPitch(ismel_score_set_pitch, id, pitch);

  /// Takes a note out, leaving a rest where it was on its own.
  EditResult deleteNote(int id) =>
      _edit((result) => ismel_score_delete_note(handle, id, result));

  EditResult restToNote(int id, Pitch pitch) =>
      _withPitch(ismel_score_rest_to_note, id, pitch);

  EditResult addToChord(int id, Pitch pitch) =>
      _withPitch(ismel_score_add_to_chord, id, pitch);

  EditResult _withPitch(
    int Function(Pointer<ismel_score>, int, int, double, int, Pointer<Int32>)
    edit,
    int id,
    Pitch pitch,
  ) => _edit(
    (result) => edit(
      handle,
      id,
      pitch.step.codeUnitAt(0),
      pitch.alter,
      pitch.octave,
      result,
    ),
  );

  EditResult _edit(int Function(Pointer<Int32>) edit) => using((arena) {
    final result = arena<Int32>()..value = -1;
    final code = edit(result);
    final note = result.value < 0 ? null : result.value;
    if (code == 0) return EditResult(null, note);
    return EditResult(
      code <= EditError.failed.index
          ? EditError.values[code - 1]
          : EditError.failed,
      null,
    );
  });
}
