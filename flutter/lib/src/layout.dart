import 'dart:convert';
import 'dart:ffi';
import 'dart:typed_data';
import 'dart:ui';

import 'package:ffi/ffi.dart';

import 'bindings.dart';
import 'score.dart';
import 'search.dart';

/// Which measures have their numbers over them: none, the first of each system,
/// or all, but never the first of the score.
enum MeasureNumbers { none, ofSystems, ofMeasures }

/// What a text of a score is. In the order of the engine's.
enum ScoreTextStyle {
  title,
  composer,
  partName,
  measureNumber,
  lyric,
  words,
  tempo,
  rehearsal,
  harmony,
  ending,
  fret,
  solfege,
  pageNumber,
}

/// What is sung to the degrees of a scale, do first, where do is that of the
/// major scale with the key's signature. So la is where minor begins.
class Solfege {
  /// For each of the seven, from two flats to two sharps.
  Solfege(this.syllables) : assert(syllables.length == 7 * 5);

  /// With [flat] or [sharp] before a syllable for each semitone.
  Solfege.signs(List<String> degrees, {String flat = '♭', String sharp = '♯'})
    : this([
        for (final degree in degrees)
          for (var alter = -2; alter <= 2; alter++)
            (alter < 0 ? flat : sharp) * alter.abs() + degree,
      ]);

  /// With a syllable for each semitone from do, some of them for when they are
  /// raised and others for when they are lowered: what is raised or lowered
  /// twice is as the one that sounds the same.
  Solfege.chromatic({
    required List<String> raised,
    required List<String> lowered,
  }) : this([
         for (final key in const [0, 2, 4, 5, 7, 9, 11])
           for (var alter = -2; alter <= 2; alter++)
             (alter < 0 ? lowered : raised)[(key + alter) % 12],
       ]);

  /// do re mi, with fi for a raised fa and me for a lowered mi.
  static final latin = Solfege.chromatic(
    raised: 'do di re ri mi fa fi so si la li ti'.split(' '),
    lowered: 'do ra re me mi fa se so le la te ti'.split(' '),
  );

  final List<String> syllables;
}

/// The width of a text whose font's em is `size`.
typedef MeasureText =
    double Function(String text, ScoreTextStyle style, double size);

/// What to draw in place of the `text` of a note's lyric, by its index there;
/// null for what is written.
typedef LyricText = String? Function(int note, int lyric, String text);

/// A list of items, seen as its integers and as its floats.
typedef Items = ({Int32List ints, Float32List floats});

/// Where a system's own items begin in each list of a [ScoreLayout].
class ItemStarts {
  const ItemStarts({
    required this.staff,
    required this.measure,
    required this.glyph,
    required this.line,
    required this.beam,
    required this.curve,
    required this.text,
    required this.note,
  });

  final int staff, measure, glyph, line, beam, curve, text, note;
}

/// Which of [Items] are of each note.
class NoteItems {
  factory NoteItems._(Items items, int fields, int noteField) {
    final ints = items.ints;
    var most = -1;
    for (var i = noteField; i < ints.length; i += fields) {
      if (ints[i] > most) most = ints[i];
    }
    // How many each note has, and from that where those of the next begin.
    final starts = Int32List(most + 2);
    for (var i = noteField; i < ints.length; i += fields) {
      if (ints[i] >= 0) starts[ints[i] + 1]++;
    }
    for (var note = 0; note <= most; note++) {
      starts[note + 1] += starts[note];
    }
    final order = Int32List(starts[most + 1]);
    final next = Int32List.fromList(starts);
    for (var i = noteField; i < ints.length; i += fields) {
      if (ints[i] >= 0) order[next[ints[i]]++] = i ~/ fields;
    }
    return NoteItems._of(starts, order);
  }

  NoteItems._of(this._starts, this._order);

  /// By note, where its items begin in [_order]; the last entry ends them.
  final Int32List _starts;
  final Int32List _order;

  Iterable<int> of(int note) => note < 0 || note + 1 >= _starts.length
      ? const []
      : _order.getRange(_starts[note], _starts[note + 1]);
}

typedef ItemsByNote = ({
  NoteItems lines,
  NoteItems beams,
  NoteItems curves,
  NoteItems glyphs,
  NoteItems texts,
});

/// What a sign of the music font covers around its origin, in staff spaces. Null
/// for one that no layout has.
Rect? glyphBox(int code) => using((arena) {
  final box = arena<Double>(4);
  return ismel_glyph_box(code, box) == 0
      ? null
      : Rect.fromLTRB(box[0], box[1], box[2], box[3]);
});

/// A score laid out. All lengths are in staff spaces.
class ScoreLayout implements Finalizable {
  ScoreLayout._(
    Pointer<ismel_layout> handle, {
    required bool endless,
    required PageSize? page,
  }) : this._of(handle, ismel_layout_get_items(handle).ref, endless, page);

  ScoreLayout._of(this._handle, this._items, this.endless, this.page)
    : width = _items.width,
      height = _items.height,
      glyphs = _view(_items.glyphs, _items.glyph_count, glyphFields),
      lines = _view(_items.lines, _items.line_count, lineFields),
      beams = _view(_items.beams, _items.beam_count, beamFields),
      curves = _view(_items.curves, _items.curve_count, curveFields),
      texts = _view(_items.texts, _items.text_count, textFields),
      notes = _view(_items.notes, _items.note_count, noteFields),
      _systems = _view(_items.systems, _items.system_count, _systemFields),
      _staves = _view(_items.staves, _items.staff_count, _staffFields),
      _measures = _view(_items.measures, _items.measure_count, _measureFields),
      _pages = _view(_items.pages, _items.page_count, _pageFields),
      held = _view(_items.held, _items.held_count, heldFields),
      heldGlyphs = _view(
        _items.held_glyphs,
        _items.held_glyph_count,
        glyphFields,
      ),
      _characters = _items.character_count == 0
          ? Uint8List(0)
          : _items.characters.asTypedList(_items.character_count) {
    _finalizer.attach(
      this,
      _handle.cast(),
      detach: this,
      // So that the garbage collector knows what an unused layout holds.
      externalSize:
          _characters.length +
          [
            for (final items in [
              glyphs,
              lines,
              beams,
              curves,
              texts,
              notes,
              _systems,
              _staves,
              _measures,
            ])
              items.ints.lengthInBytes,
          ].fold(0, (a, b) => a + b),
    );
  }

  static final _finalizer = NativeFinalizer(
    Native.addressOf<NativeFunction<Void Function(Pointer<ismel_layout>)>>(
      ismel_layout_free,
    ).cast(),
  );

  /// Without a [width] all is on one endless system. With a [page] it is on
  /// pages of that size instead, one under the other, and [fileBreaks] turns
  /// them where the file does. [parts] tells which to show,
  /// by index; null for all. [lyricScale] is from a quarter to four. With
  /// [solfege], each voice has a line of it under the lyrics. [lyricText] is
  /// for lyrics to be drawn otherwise than the score has them.
  factory ScoreLayout(
    Score score, {
    double width = 0,
    PageSize? page,
    bool pageNumbers = true,
    List<bool>? parts,
    bool fileBreaks = false,
    bool title = true,
    bool composer = true,
    double titleSize = 4,
    bool partNames = true,
    MeasureNumbers measureNumbers = MeasureNumbers.ofSystems,
    double lyricScale = 1,
    Solfege? solfege,
    LyricText? lyricText,
    MeasureText? measureText,
  }) => using((arena) {
    final options = arena<ismel_layout_options>();
    options.ref
      ..width = width
      ..page = nullptr
      ..page_numbers = pageNumbers ? 1 : 0
      ..file_breaks = fileBreaks ? 1 : 0
      ..title = title ? 1 : 0
      ..composer = composer ? 1 : 0
      ..title_size = titleSize
      ..part_names = partNames ? 1 : 0
      ..measure_numbers = measureNumbers.index
      ..lyric_scale = lyricScale
      ..solfege = nullptr
      ..parts = nullptr
      ..part_count = 0
      ..context = nullptr
      ..lyric_text = nullptr
      ..measure_text = nullptr;
    if (page != null) {
      final size = arena<ismel_page_size>();
      size.ref
        ..width = page.width
        ..height = page.height
        ..left = page.left
        ..top = page.top
        ..right = page.right
        ..bottom = page.bottom;
      options.ref.page = size;
    }
    if (parts != null) {
      final list = arena<Uint8>(parts.length + 1);
      for (var i = 0; i < parts.length; i++) {
        list[i] = parts[i] ? 1 : 0;
      }
      options.ref
        ..parts = list
        ..part_count = parts.length;
    }
    if (solfege != null) {
      final list = arena<Pointer<Utf8>>(solfege.syllables.length);
      for (var i = 0; i < solfege.syllables.length; i++) {
        list[i] = solfege.syllables[i].toNativeUtf8(allocator: arena);
      }
      options.ref.solfege = list;
    }
    NativeCallable<ismel_measure_text>? callable;
    if (measureText != null) {
      callable = NativeCallable<ismel_measure_text>.isolateLocal(
        (
          Pointer<Void> _,
          Pointer<Uint8> text,
          int length,
          int style,
          double size,
        ) => measureText(
          utf8.decode(text.asTypedList(length), allowMalformed: true),
          ScoreTextStyle.values[style],
          size,
        ),
        exceptionalReturn: 0.0,
      );
      options.ref.measure_text = callable.nativeFunction;
    }
    NativeCallable<ismel_lyric_text>? lyrics;
    if (lyricText != null) {
      lyrics = NativeCallable<ismel_lyric_text>.isolateLocal((
        Pointer<Void> _,
        int note,
        int lyric,
        Pointer<Uint8> text,
        int length,
      ) {
        final other = lyricText(
          note,
          lyric,
          utf8.decode(text.asTypedList(length), allowMalformed: true),
        );
        return other == null ? nullptr : other.toNativeUtf8(allocator: arena);
      });
      options.ref.lyric_text = lyrics.nativeFunction;
    }
    try {
      final handle = ismel_layout_create(score.handle, options);
      if (handle == nullptr) throw const OutOfMemoryError();
      return ScoreLayout._(
        handle,
        endless: width <= 0 && page == null,
        page: page,
      );
    } finally {
      callable?.close();
      lyrics?.close();
    }
  });

  final Pointer<ismel_layout> _handle;

  final ismel_layout_items _items;

  final double width;
  final double height;

  /// Whether it was laid out without a width, on one system.
  final bool endless;

  /// What it was laid out on, if on pages.
  final PageSize? page;

  // How many numbers there are to an item, in the order of the C structs.
  static const glyphFields = 5;
  static const lineFields = 7;
  static const beamFields = 6;
  static const curveFields = 11;
  static const textFields = 9;
  static const noteFields = 6;
  static const _systemFields = 14;
  static const _staffFields = 4;
  static const _measureFields = 3;
  static const _pageFields = 2;
  static const heldFields = 5;

  /// Views of the engine's memory: good only as long as this layout is kept.
  final Items glyphs, lines, beams, curves, texts, notes;
  final Items _systems, _staves, _measures, _pages;

  /// The clef and the key that apply from somewhere on in an endless layout,
  /// to be kept in sight at its left edge: the staff's index, where its
  /// glyphs begin in [heldGlyphs], from where to where those signs are written
  /// in the system, and the width of what is held.
  final Items held, heldGlyphs;

  /// The staff lines under what is held, from the left edge on: they may break
  /// off for blank space.
  late final List<({double y, double width})> heldStaffLines = _heldLines();

  List<({double y, double width})> _heldLines() {
    if (held.ints.isEmpty) return const [];
    final left = systemStaves(0).left;
    final f = lines.floats;
    return [
      for (var i = 0; i < f.length; i += lineFields)
        if (f[i + 2] == f[i + 4] &&
            (f[i + 1] - left).abs() < 0.01 &&
            f[i + 3] - f[i + 1] > 1)
          (y: f[i + 2], width: f[i + 5]),
    ];
  }

  final Uint8List _characters;

  ItemsByNote? _itemsByNote;

  /// Which items are of a note. It is worked out once.
  ItemsByNote get itemsByNote => _itemsByNote ??= (
    lines: NoteItems._(lines, lineFields, 0),
    beams: NoteItems._(beams, beamFields, 0),
    curves: NoteItems._(curves, curveFields, 0),
    glyphs: NoteItems._(glyphs, glyphFields, 1),
    texts: NoteItems._(texts, textFields, 0),
  );

  static Items _view(Pointer<Void> items, int count, int fields) => count == 0
      ? (ints: Int32List(0), floats: Float32List(0))
      : (
          ints: items.cast<Int32>().asTypedList(count * fields),
          floats: items.cast<Float>().asTypedList(count * fields),
        );

  int get systemCount => _items.system_count;

  /// From the first staff's top line to the last one's bottom line.
  Rect systemStaves(int system) {
    final f = _systems.floats;
    final i = system * _systemFields;
    return Rect.fromLTWH(f[i], f[i + 1], f[i + 2], f[i + 3]);
  }

  /// Over the whole width, with all that stands around the staves.
  Rect systemExtent(int system) {
    final f = _systems.floats;
    final i = system * _systemFields;
    return Rect.fromLTRB(0, f[i + 4], width, f[i + 5]);
  }

  /// Where the items of a system begin, or for [systemCount], where they end.
  /// Before those of the first is the title.
  ItemStarts startsOf(int system) {
    if (system >= systemCount) {
      return ItemStarts(
        staff: _items.staff_count,
        measure: _items.measure_count,
        glyph: _items.glyph_count,
        line: _items.line_count,
        beam: _items.beam_count,
        curve: _items.curve_count,
        text: _items.text_count,
        note: _items.note_count,
      );
    }
    final n = _systems.ints;
    final i = system * _systemFields + 6;
    return ItemStarts(
      staff: n[i],
      measure: n[i + 1],
      glyph: n[i + 2],
      line: n[i + 3],
      beam: n[i + 4],
      curve: n[i + 5],
      text: n[i + 6],
      note: n[i + 7],
    );
  }

  int get pageCount => _items.page_count;

  Rect pageRect(int page) {
    final top = _pages.floats[page * _pageFields + 1];
    return Rect.fromLTRB(
      0,
      top,
      width,
      page + 1 < pageCount
          ? _pages.floats[(page + 1) * _pageFields + 1]
          : height,
    );
  }

  /// The systems on a page: the first, and that after the last.
  ({int first, int end}) systemsOf(int page) => (
    first: _pages.ints[page * _pageFields],
    end: page + 1 < pageCount
        ? _pages.ints[(page + 1) * _pageFields]
        : systemCount,
  );

  /// The page of a system, if there are pages.
  int? pageOf(int system) => pageCount == 0
      ? null
      : lastWhere(pageCount, (i) => _pages.ints[i * _pageFields] <= system);

  /// The page that has a point at this height, or 0 without any.
  int pageAt(double y) =>
      lastWhere(pageCount, (i) => _pages.floats[i * _pageFields + 1] <= y);

  /// The system whose part of the page has a point at this height, or 0
  /// without any.
  int systemAt(double y) => lastWhere(systemCount, (i) => _edge(i) <= y);

  /// The system's part of the page: up to halfway to those next to it, so that
  /// together they show all of it.
  Rect systemRegion(int system) =>
      Rect.fromLTRB(0, _edge(system), width, _edge(system + 1));

  double _edge(int system) => system == 0
      ? 0
      : system == systemCount
      ? height
      : (systemExtent(system - 1).bottom + systemExtent(system).top) / 2;

  /// The staves of a system: the part, its staff from 1, the top line, and the
  /// distance from there to the bottom one. One with fewer than five lines has
  /// the room of a usual one.
  List<({int part, int staff, double y, double height})> stavesOf(int system) {
    final end = startsOf(system + 1).staff;
    return [
      for (var i = startsOf(system).staff; i < end; i++)
        (
          part: _staves.ints[i * _staffFields],
          staff: _staves.ints[i * _staffFields + 1],
          y: _staves.floats[i * _staffFields + 2],
          height: _staves.floats[i * _staffFields + 3],
        ),
    ];
  }

  List<({int measure, double x, double width})> measuresOf(int system) {
    final end = startsOf(system + 1).measure;
    return [
      for (var i = startsOf(system).measure; i < end; i++)
        (
          measure: _measures.ints[i * _measureFields],
          x: _measures.floats[i * _measureFields + 1],
          width: _measures.floats[i * _measureFields + 2],
        ),
    ];
  }

  /// Where a measure is drawn, down to the last staff's bottom line. Null when
  /// there is no such measure.
  ({int system, Rect box})? measureBox(int measure) {
    final count = _items.measure_count;
    if (measure < 0 || count == 0) return null;
    final i = lastWhere(
      count,
      (i) => _measures.ints[i * _measureFields] <= measure,
    );
    if (_measures.ints[i * _measureFields] > measure) return null;
    final place = placeOf((measure: measure, at: 0));
    if (place == null) return null;
    final staves = systemStaves(place.system);
    return (
      system: place.system,
      box: Rect.fromLTWH(
        _measures.floats[i * _measureFields + 1],
        staves.top,
        _measures.floats[i * _measureFields + 2],
        staves.height,
      ),
    );
  }

  /// The text of an item of [texts].
  String textOf(int item) {
    final start = texts.ints[item * textFields + 2];
    return utf8.decode(
      Uint8List.sublistView(
        _characters,
        start,
        start + texts.ints[item * textFields + 3],
      ),
      allowMalformed: true,
    );
  }

  /// Where a note is drawn, and in which system. Null when it is not shown.
  ({Rect box, int system})? boxOf(int note) {
    final n = notes.ints;
    final f = notes.floats;
    final places = _places ??= {
      for (var i = n.length - noteFields; i >= 0; i -= noteFields) n[i]: i,
    };
    final i = places[note];
    return i == null
        ? null
        : (
            box: Rect.fromLTWH(f[i + 2], f[i + 3], f[i + 4], f[i + 5]),
            system: n[i + 1],
          );
  }

  /// By note, where it is in [notes].
  Map<int, int>? _places;

  /// The note at a point, or the nearest within [reach].
  int? noteAt(Offset point, {double reach = 1}) {
    final note = ismel_layout_note_at(_handle, point.dx, point.dy, reach);
    return note < 0 ? null : note;
  }

  /// Where a time is, as for a cursor: the system, and the place in its line.
  /// Null for an unknown measure.
  ({int system, double x})? placeOf(ScoreTime time) => using((arena) {
    final x = arena<Double>();
    final system = ismel_layout_place_of(_handle, time.measure, time.at, x);
    return system < 0 ? null : (system: system, x: x.value);
  });

  /// The time at a point, in the system nearest to it. Null when nothing is
  /// laid out.
  ScoreTime? timeAt(Offset point) => using((arena) {
    final at = arena<Double>();
    final measure = ismel_layout_time_at(_handle, point.dx, point.dy, at);
    return measure < 0 ? null : (measure: measure, at: at.value);
  });

  /// Frees the memory now, and not when the garbage is collected. Nothing else
  /// may be called afterwards.
  void dispose() {
    _finalizer.detach(this);
    ismel_layout_free(_handle);
  }
}
