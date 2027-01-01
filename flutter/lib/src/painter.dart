import 'dart:math';
import 'dart:ui' as ui;

import 'package:flutter/foundation.dart';
import 'package:flutter/widgets.dart';

import 'layout.dart';
import 'places.dart';
import 'score.dart';

/// Colours and fonts to draw a score with. The size of a text comes from the
/// layout.
class ScoreTheme {
  const ScoreTheme({
    this.color = const Color(0xFF000000),
    this.selected = const Color(0xFF1769E0),
    this.cursor = const Color(0x661769E0),
    this.paper = const Color(0xFFFFFFFF),
    this.text = const TextStyle(),
    this.frets = const TextStyle(fontFamily: 'sans-serif'),
  });

  final Color color;

  /// Of the notes picked out.
  final Color selected;
  final Color cursor;

  /// Under pages, and under what is held at the edge of an endless score.
  final Color paper;
  final TextStyle text;

  /// Of the numbers and letters on tablatures.
  final TextStyle frets;

  TextStyle styleOf(ScoreTextStyle style) => switch (style) {
    ScoreTextStyle.words => text.copyWith(fontStyle: FontStyle.italic),
    ScoreTextStyle.tempo ||
    ScoreTextStyle.rehearsal => text.copyWith(fontWeight: FontWeight.bold),
    ScoreTextStyle.fret => frets,
    _ => text,
  };

  @override
  bool operator ==(Object other) =>
      other is ScoreTheme &&
      other.color == color &&
      other.selected == selected &&
      other.cursor == cursor &&
      other.paper == paper &&
      other.text == text &&
      other.frets == frets;

  @override
  int get hashCode => Object.hash(color, selected, cursor, paper, text, frets);
}

/// Shapes the texts of scores, and keeps what it has shaped.
///
/// One may serve many layouts, and saves most of the work of laying the same
/// score out again.
class ScoreTexts {
  ScoreTexts(this.theme);

  final ScoreTheme theme;

  // The size texts are measured at. It shows no rounding to whole pixels.
  static const _em = 100.0;
  static const _mostParagraphs = 4000;
  final _widths = <(String, ScoreTextStyle), double>{};
  final _paragraphs =
      <(String, ScoreTextStyle?, double, Color), ui.Paragraph>{};

  /// To give to [ScoreLayout].
  double measure(String text, ScoreTextStyle style, double size) =>
      (_widths[(text, style)] ??= _measure(text, style)) * size;

  double _measure(String text, ScoreTextStyle style) {
    final p = _shape(text, theme.styleOf(style), _em, theme.color);
    final width = p.maxIntrinsicWidth / _em;
    p.dispose();
    return width;
  }

  /// A text in a style, or in the music font when that is null.
  ui.Paragraph paragraph(
    String text,
    ScoreTextStyle? style,
    double size,
    Color color,
  ) {
    final key = (text, style, size, color);
    final known = _paragraphs[key];
    if (known != null) return known;
    // Each zoom has its own sizes. What was drawn already does not need them.
    if (_paragraphs.length >= _mostParagraphs) _disposeParagraphs();
    return _paragraphs[key] = _shape(
      text,
      style == null ? _music : theme.styleOf(style),
      size,
      color,
    );
  }

  static const _music = TextStyle(
    fontFamily: 'Bravura',
    package: 'ismel_flutter',
    height: 1,
  );

  // A score, and one in front of it.
  static const _mostSheets = 2;
  final _sheets = <_Sheet>[];

  _Sheet _sheetOf(ScoreLayout layout, double scale) {
    final i = _sheets.indexWhere((sheet) => sheet.isFor(layout, scale));
    // The one last drawn from goes last.
    if (i >= 0) return (_sheets..add(_sheets.removeAt(i))).last;
    if (_sheets.length >= _mostSheets) _sheets.removeAt(0).dispose();
    return (_sheets..add(_Sheet(this, layout, scale))).last;
  }

  static ui.Paragraph _shape(
    String text,
    TextStyle style,
    double size,
    Color color,
  ) {
    // The theme's spacing is for its own size, and grows with the text.
    final scale = size / (style.fontSize ?? 14);
    final letters = style.letterSpacing, words = style.wordSpacing;
    final builder =
        ui.ParagraphBuilder(ui.ParagraphStyle(textDirection: TextDirection.ltr))
          ..pushStyle(
            style
                .copyWith(
                  fontSize: size,
                  color: color,
                  letterSpacing: letters == null ? null : letters * scale,
                  wordSpacing: words == null ? null : words * scale,
                )
                .getTextStyle(),
          )
          ..addText(text);
    return builder.build()
      ..layout(const ui.ParagraphConstraints(width: double.infinity));
  }

  void _disposeParagraphs() {
    for (final p in _paragraphs.values) {
      p.dispose();
    }
    _paragraphs.clear();
  }

  void dispose() {
    _disposeParagraphs();
    for (final sheet in _sheets) {
      sheet.dispose();
    }
    _sheets.clear();
  }
}

/// The signs and texts of a layout side by side in one image, each once, in
/// white. All of them in sight are then drawn from it in one call, where a call
/// each costs a renderer most of the time of a frame.
class _Sheet {
  _Sheet(ScoreTexts texts, ScoreLayout layout, this.scale)
    : _needs = _Needs.of(layout) {
    final signs = <_SignKey, Rect>{};
    for (final key in _needs.signs) {
      final (code, size) = key;
      final box = glyphBox(code);
      if (box == null) continue;
      final pixels = size * scale;
      signs[key] = Rect.fromLTRB(
        box.left * pixels,
        box.top * pixels,
        box.right * pixels,
        box.bottom * pixels,
      );
    }
    final byHeight = signs.entries.toList()
      ..sort((a, b) => a.value.height.compareTo(b.value.height));
    // What is too large is drawn by itself. There is little of it in sight.
    final packer = _Packer(_places);
    for (final MapEntry(:key, value: box) in byHeight) {
      final (code, size) = key;
      final p = ScoreTexts._shape(
        String.fromCharCode(code),
        ScoreTexts._music,
        4 * size * scale,
        _white,
      );
      final hasRoom = packer.put(key, p, box);
      p.dispose();
      if (!hasRoom) break;
    }
    _putTexts(packer, texts);
    _image = packer.finish();
  }

  /// Those that there is room for. The rest are not even shaped.
  void _putTexts(_Packer packer, ScoreTexts texts) {
    final styles = [
      for (final style in ScoreTextStyle.values) texts.theme.styleOf(style),
    ];
    var most = double.infinity;
    for (final key in _needs.texts) {
      final (text, styleIndex, size) = key;
      final pixels = size * scale;
      final style = styles[styleIndex];
      if (pixels >= most || !_isInk(style) || _hasPictures(text)) continue;
      final p = ScoreTexts._shape(text, style, pixels, _white);
      // Letters may lean out of their line, and accents stand out of it.
      final box = Rect.fromLTRB(
        0,
        -p.alphabeticBaseline,
        p.maxIntrinsicWidth,
        p.height - p.alphabeticBaseline,
      ).inflate(pixels / 4);
      if (!packer.put(key, p, box)) most = pixels;
      p.dispose();
    }
  }

  static const _white = Color(0xFFFFFFFF);

  /// Whether it is all in the colour that is drawn with.
  static bool _isInk(TextStyle style) =>
      style.foreground == null &&
      style.background == null &&
      style.backgroundColor == null &&
      style.decorationColor == null &&
      (style.shadows ?? const []).isEmpty;

  /// Whether there may be emoji in it, which have colours of their own. The
  /// notes and accidentals among the symbols have none.
  static bool _hasPictures(String text) => text.runes.any(
    (c) =>
        c > 0xFFFF ||
        c == 0xFE0F ||
        c >= 0x231A && c <= 0x2B55 && (c < 0x2669 || c > 0x266F),
  );

  /// Pixels of the screen to a staff space.
  final double scale;

  /// What it was made for, also where it has no room for it.
  final _Needs _needs;
  final _fits = Expando<bool>();

  final _places = <Object, ({Rect rect, Offset origin})>{};
  ui.Image? _image;

  /// Whether it has all that [layout] needs, as it does after most edits: to
  /// make another takes longer than to lay the score out.
  bool isFor(ScoreLayout layout, double scale) =>
      this.scale == scale &&
      (_fits[layout] ??=
          _needs.signs.containsAll(_Needs.of(layout).signs) &&
          _needs.texts.containsAll(_Needs.of(layout).texts));

  void dispose() => _image?.dispose();
}

/// A glyph, or a text and its style, with the size in staff spaces.
typedef _SignKey = (int code, double size);
typedef _TextKey = (String text, int style, double size);

/// The signs and texts of a layout, each once.
class _Needs {
  _Needs._(ScoreLayout layout)
    : signs = _signsOf(layout),
      texts = _textsOf(layout);

  static final _made = Expando<_Needs>();
  static _Needs of(ScoreLayout layout) => _made[layout] ??= _Needs._(layout);

  final Set<_SignKey> signs;
  final Set<_TextKey> texts;

  static Set<_SignKey> _signsOf(ScoreLayout layout) {
    final (:ints, :floats) = layout.glyphs;
    return {
      for (var i = 0; i < ints.length; i += ScoreLayout.glyphFields)
        (ints[i], floats[i + 4]),
    };
  }

  static Set<_TextKey> _textsOf(ScoreLayout layout) {
    final (:ints, :floats) = layout.texts;
    return {
      for (var i = 0; i < ints.length; i += ScoreLayout.textFields)
        (
          layout.textOf(i ~/ ScoreLayout.textFields),
          ints[i + 1],
          floats[i + 7],
        ),
    };
  }
}

/// Puts things in rows on one image.
class _Packer {
  _Packer(Map<Object, ({Rect rect, Offset origin})> places)
    : this._(places, ui.PictureRecorder());
  _Packer._(this.places, this._recorder) : _canvas = Canvas(_recorder);

  /// Where each went, and its origin in there.
  final Map<Object, ({Rect rect, Offset origin})> places;
  final ui.PictureRecorder _recorder;
  final Canvas _canvas;

  static const _side = 2048.0;
  double _x = 0, _y = 0, _bottom = 0;

  /// Draws what covers [covered] around its origin. False when there is no room
  /// left for it. What is larger than all of the image is left out.
  bool put(Object key, ui.Paragraph p, Rect covered) {
    // Whole pixels, and one more around for smooth edges.
    final box = Rect.fromLTRB(
      covered.left.floorToDouble() - 1,
      covered.top.floorToDouble() - 1,
      covered.right.ceilToDouble() + 1,
      covered.bottom.ceilToDouble() + 1,
    );
    if (box.width > _side || box.height > _side) return true;
    final at = _x + box.width > _side ? Offset(0, _bottom) : Offset(_x, _y);
    if (at.dy + box.height > _side) return false;
    _canvas.drawParagraph(
      p,
      at - box.topLeft - Offset(0, p.alphabeticBaseline),
    );
    places[key] = (rect: at & box.size, origin: -box.topLeft);
    _x = at.dx + box.width;
    _y = at.dy;
    _bottom = max(_bottom, at.dy + box.height);
    return true;
  }

  ui.Image? finish() {
    final picture = _recorder.endRecording();
    final image = places.isEmpty
        ? null
        : picture.toImageSync(_side.toInt(), _bottom.toInt());
    picture.dispose();
    return image;
  }
}

/// How far along the system the items of an endless layout reach, by runs of
/// them. A piece of it can then pass over most of the items, where to ask each
/// would take longer than to draw those that are in it.
class _Runs {
  _Runs._(ScoreLayout layout)
    : lines = _of(layout.lines, ScoreLayout.lineFields, lineReach),
      beams = _of(layout.beams, ScoreLayout.beamFields, beamReach),
      curves = _of(layout.curves, ScoreLayout.curveFields, curveReach),
      glyphs = _of(layout.glyphs, ScoreLayout.glyphFields, glyphReach),
      texts = _of(layout.texts, ScoreLayout.textFields, textReach);

  static final _known = Expando<_Runs>();

  static _Runs of(ScoreLayout layout) => _known[layout] ??= _Runs._(layout);

  /// Items to a run.
  static const length = 32;

  final List<_Reach> lines, beams, curves, glyphs, texts;

  static List<_Reach> _of(
    Items items,
    int fields,
    _Reach Function(Float32List floats, int i) reachOf,
  ) {
    final floats = items.floats;
    final runs = <_Reach>[];
    for (var i = 0; i < floats.length; i += length * fields) {
      var left = double.infinity, right = double.negativeInfinity;
      final end = min(i + length * fields, floats.length);
      for (var k = i; k < end; k += fields) {
        final (l, r) = reachOf(floats, k);
        if (l < left) left = l;
        if (r > right) right = r;
      }
      runs.add((left, right));
    }
    return runs;
  }

  // Of the item whose fields begin at [i].

  static _Reach lineReach(Float32List f, int i) {
    final x1 = f[i + 1], x2 = f[i + 3], width = f[i + 5];
    return x1 < x2 ? (x1 - width, x2 + width) : (x2 - width, x1 + width);
  }

  static _Reach beamReach(Float32List f, int i) => (f[i + 1], f[i + 3]);

  /// It stays between its ends and what pulls at it.
  static _Reach curveReach(Float32List f, int i) => (
    min(min(f[i + 1], f[i + 3]), min(f[i + 5], f[i + 7])),
    max(max(f[i + 1], f[i + 3]), max(f[i + 5], f[i + 7])),
  );

  // A glyph reaches no further than this from its origin, in its own size.
  // The sign of two octaves up is the widest.
  static const _glyph = 6.0;

  static _Reach glyphReach(Float32List f, int i) {
    final x = f[i + 2], reach = _glyph * f[i + 4];
    return (x - reach, x + reach);
  }

  static _Reach textReach(Float32List f, int i) =>
      (f[i + 4], f[i + 4] + f[i + 6]);
}

/// From the left to the right, in staff spaces.
typedef _Reach = (double, double);

/// Draws single items of a layout, where they are in [region], each in the
/// colour that [colorOf] has for its note.
class _ItemPainter {
  _ItemPainter(
    this.canvas,
    this.layout,
    this.texts,
    this.space,
    this.region,
    this.colorOf, {
    this.pixelRatio,
  }) {
    canvas.translate(-region.left * space, -region.top * space);
  }

  final Canvas canvas;
  final ScoreLayout layout;
  final ScoreTexts texts;
  final double space;
  final Rect region;
  final Color Function(int note) colorOf;

  /// See [ScorePainter.pixelRatio].
  final double? pixelRatio;

  final _stroke = Paint()..style = PaintingStyle.stroke;
  final _fill = Paint();

  // Lines and beams are many. Drawn together, by what they have in common, they
  // cost a renderer little more than one.
  final _lines = <(Color, double), Path>{};
  final _beams = <Color, Path>{};

  /// Draws the lines and beams there have been since the last time.
  void flush() {
    _lines.forEach((look, path) {
      final (color, width) = look;
      canvas.drawPath(
        path,
        _stroke
          ..color = color
          ..strokeWidth = width,
      );
    });
    _lines.clear();
    _beams.forEach(
      (color, path) => canvas.drawPath(path, _fill..color = color),
    );
    _beams.clear();
  }

  final _edge = Paint()
    ..style = PaintingStyle.stroke
    ..strokeJoin = StrokeJoin.round;

  bool isOutside(_Reach reach) =>
      reach.$2 < region.left || reach.$1 > region.right;

  void line(int item) {
    final (:ints, :floats) = layout.lines;
    final i = item * ScoreLayout.lineFields;
    if (isOutside(_Runs.lineReach(floats, i))) return;
    final x1 = floats[i + 1], x2 = floats[i + 3];
    final width = floats[i + 5];
    final path = _lines[(colorOf(ints[i]), width * space)] ??= Path();
    void draw(Offset a, Offset b) => path
      ..moveTo(a.dx, a.dy)
      ..lineTo(b.dx, b.dy);
    final a = Offset(x1, floats[i + 2]) * space;
    final b = Offset(x2, floats[i + 4]) * space;
    final dash = floats[i + 6] * space;
    if (dash <= 0) {
      draw(a, b);
      return;
    }
    final length = (b - a).distance;
    if (length <= 0) return;
    final step = (b - a) / length;
    for (var at = 0.0; at < length; at += 2 * dash) {
      final stop = at + dash < length ? at + dash : length;
      draw(a + step * at, a + step * stop);
    }
  }

  void beam(int item) {
    final (:ints, :floats) = layout.beams;
    final i = item * ScoreLayout.beamFields;
    if (isOutside(_Runs.beamReach(floats, i))) return;
    final x1 = floats[i + 1], x2 = floats[i + 3];
    final half = floats[i + 5] / 2;
    final y1 = floats[i + 2], y2 = floats[i + 4];
    (_beams[colorOf(ints[i])] ??= Path()).addPolygon([
      Offset(x1, y1 - half) * space,
      Offset(x2, y2 - half) * space,
      Offset(x2, y2 + half) * space,
      Offset(x1, y1 + half) * space,
    ], true);
  }

  void curve(int item) {
    final (:ints, :floats) = layout.curves;
    final i = item * ScoreLayout.curveFields;
    if (isOutside(_Runs.curveReach(floats, i))) return;
    double at(int field) => floats[i + field] * space;
    final ends = at(9), middle = at(10);
    // There and back, apart in the middle.
    final d = (middle - ends) * 2 / 3;
    final path = Path()
      ..moveTo(at(1), at(2))
      ..cubicTo(at(3), at(4) - d, at(5), at(6) - d, at(7), at(8))
      ..cubicTo(at(5), at(6) + d, at(3), at(4) + d, at(1), at(2));
    final color = colorOf(ints[i]);
    canvas
      ..drawPath(path, _fill..color = color)
      ..drawPath(
        path,
        _edge
          ..color = color
          ..strokeWidth = ends,
      );
  }

  void glyph(int item) {
    final (:ints, :floats) = layout.glyphs;
    final i = item * ScoreLayout.glyphFields;
    if (isOutside(_Runs.glyphReach(floats, i))) return;
    final x = floats[i + 2];
    final _SignKey key = (ints[i], floats[i + 4]);
    if (_fromSheet(key, x, floats[i + 3], ints[i + 1])) return;
    _paintGlyph(
      canvas,
      texts,
      layout.glyphs,
      item,
      space,
      colorOf(ints[i + 1]),
    );
  }

  _Sheet? _sheet;
  final _transforms = <double>[], _rects = <double>[];
  final _tints = <int>[];

  /// Whether the sheet has it. It is drawn with the others then.
  bool _fromSheet(Object key, double x, double y, int note) {
    final ratio = pixelRatio;
    if (ratio == null) return false;
    final sheet = _sheet ??= texts._sheetOf(layout, space * ratio);
    final place = sheet._places[key];
    if (place == null) {
      // It goes over the ones before it.
      flushSheet();
      return false;
    }
    final (:rect, :origin) = place;
    _transforms.addAll([
      1 / ratio,
      0,
      x * space - origin.dx / ratio,
      y * space - origin.dy / ratio,
    ]);
    _rects.addAll([rect.left, rect.top, rect.right, rect.bottom]);
    final color = colorOf(note);
    _tints.add(color.withValues(colorSpace: ui.ColorSpace.sRGB).toARGB32());
    return true;
  }

  /// Draws the glyphs and texts there have been since the last time.
  void flushSheet() {
    final image = _sheet?._image;
    if (image == null || _tints.isEmpty) return;
    canvas.drawRawAtlas(
      image,
      Float32List.fromList(_transforms),
      Float32List.fromList(_rects),
      Int32List.fromList(_tints),
      BlendMode.modulate,
      null,
      Paint()..filterQuality = FilterQuality.low,
    );
    _transforms.clear();
    _rects.clear();
    _tints.clear();
  }

  void text(int item) {
    final (:ints, :floats) = layout.texts;
    final i = item * ScoreLayout.textFields;
    if (isOutside(_Runs.textReach(floats, i))) return;
    final x = floats[i + 4];
    final text = layout.textOf(item);
    final _TextKey key = (text, ints[i + 1], floats[i + 7]);
    if (_fromSheet(key, x, floats[i + 5], ints[i])) return;
    final p = texts.paragraph(
      text,
      ScoreTextStyle.values[ints[i + 1]],
      floats[i + 7] * space,
      colorOf(ints[i]),
    );
    canvas.drawParagraph(
      p,
      Offset(x * space, floats[i + 5] * space - p.alphabeticBaseline),
    );
  }
}

/// Draws [region], in staff spaces, of the systems from [first] to before
/// [end], at [space] pixels to a staff space.
abstract class _PiecePainter extends CustomPainter {
  _PiecePainter({
    required this.layout,
    required this.texts,
    required this.space,
    required this.region,
    required this.first,
    required this.end,
    this.pixelRatio,
    super.repaint,
  });

  final ScoreLayout layout;
  final ScoreTexts texts;
  final double space;
  final Rect region;
  final int first, end;

  /// Pixels of the screen to one of [space], for a picture that is made for a
  /// screen and need not be sharp when it is made larger. Drawing is faster with
  /// it. Null while the app is out of sight, where iOS makes no images.
  final double? pixelRatio;

  @override
  bool shouldRepaint(covariant _PiecePainter old) =>
      old.pixelRatio != pixelRatio ||
      old.layout != layout ||
      old.texts != texts ||
      old.space != space ||
      old.region != region ||
      old.first != first ||
      old.end != end;
}

/// Draws the score itself.
class ScorePainter extends _PiecePainter {
  ScorePainter({
    required super.layout,
    required super.texts,
    required super.space,
    required super.region,
    required super.first,
    required super.end,
    super.pixelRatio,
    this.selected = const {},
  });

  final Set<int> selected;

  @override
  void paint(Canvas canvas, Size size) {
    final ScoreTheme(:color, selected: picked) = texts.theme;
    final items = _ItemPainter(
      canvas,
      layout,
      texts,
      space,
      region,
      (note) => selected.contains(note) ? picked : color,
      pixelRatio: pixelRatio,
    );
    // The title goes with the first system.
    final from = first == 0 ? null : layout.startsOf(first);
    final to = layout.startsOf(end);
    // Systems are drawn as wide as they are.
    final runs = layout.endless ? _Runs.of(layout) : null;
    void paintAll(
      int? from,
      int to,
      List<_Reach>? runs,
      void Function(int item) paint,
    ) {
      var i = from ?? 0;
      while (i < to) {
        if (runs != null &&
            i % _Runs.length == 0 &&
            items.isOutside(runs[i ~/ _Runs.length])) {
          i += _Runs.length;
        } else {
          paint(i++);
        }
      }
    }

    paintAll(from?.line, to.line, runs?.lines, items.line);
    paintAll(from?.beam, to.beam, runs?.beams, items.beam);
    items.flush();
    paintAll(from?.curve, to.curve, runs?.curves, items.curve);
    paintAll(from?.glyph, to.glyph, runs?.glyphs, items.glyph);
    paintAll(from?.text, to.text, runs?.texts, items.text);
    items.flushSheet();
  }

  @override
  bool shouldRepaint(ScorePainter old) =>
      super.shouldRepaint(old) || !setEquals(old.selected, selected);
}

/// Draws the notes that have a colour of their own over the score, as
/// [ScoreView.colors] says.
class ColorsPainter extends _PiecePainter {
  ColorsPainter({
    required super.layout,
    required super.texts,
    required super.space,
    required super.region,
    required super.first,
    required super.end,
    required this.colors,
    super.pixelRatio,
  }) : super(repaint: colors);

  final ValueListenable<Map<int, Color>> colors;

  @override
  void paint(Canvas canvas, Size size) {
    final colors = this.colors.value;
    final byAlpha = <double, List<int>>{};
    colors.forEach((note, color) {
      if (color.a > 0) byAlpha.putIfAbsent(color.a, () => []).add(note);
    });
    if (byAlpha.isEmpty) return;
    final items = _ItemPainter(
      canvas,
      layout,
      texts,
      space,
      region,
      (note) => (colors[note] ?? texts.theme.color).withValues(alpha: 1),
      pixelRatio: pixelRatio,
    );
    final index = layout.itemsByNote;
    final from = layout.startsOf(first), to = layout.startsOf(end);
    void paintAll(
      Iterable<int> all,
      int from,
      int to,
      void Function(int item) paint,
    ) {
      for (final i in all) {
        if (i >= from && i < to) paint(i);
      }
    }

    byAlpha.forEach((alpha, notes) {
      // The items of a note lie over each other: only all of them together may
      // be seen through.
      if (alpha < 1) {
        canvas.saveLayer(null, Paint()..color = Color.fromRGBO(0, 0, 0, alpha));
      }
      for (final note in notes) {
        paintAll(index.lines.of(note), from.line, to.line, items.line);
        paintAll(index.beams.of(note), from.beam, to.beam, items.beam);
      }
      items.flush();
      for (final note in notes) {
        paintAll(index.curves.of(note), from.curve, to.curve, items.curve);
        paintAll(index.glyphs.of(note), from.glyph, to.glyph, items.glyph);
        paintAll(index.texts.of(note), from.text, to.text, items.text);
      }
      items.flushSheet();
      if (alpha < 1) canvas.restore();
    });
  }

  @override
  bool shouldRepaint(ColorsPainter old) =>
      super.shouldRepaint(old) || old.colors != colors;
}

void _paintGlyph(
  Canvas canvas,
  ScoreTexts texts,
  Items glyphs,
  int glyph,
  double space,
  Color color,
) {
  final i = glyph * ScoreLayout.glyphFields;
  final floats = glyphs.floats;
  final p = texts.paragraph(
    String.fromCharCode(glyphs.ints[i]),
    null,
    4 * floats[i + 4] * space,
    color,
  );
  canvas.drawParagraph(
    p,
    Offset(floats[i + 2] * space, floats[i + 3] * space - p.alphabeticBaseline),
  );
}

/// Draws the part of a score in [region] onto any canvas, its top left corner
/// at the origin: a page of a document, or a frame of a video. What is outside
/// is not cut off. The [layers] and a [cursor] go under and over it.
void paintScore(
  Canvas canvas, {
  required ScoreLayout layout,
  required ScoreTexts texts,
  required double space,
  required Rect region,
  Set<int> selected = const {},
  Map<int, Color> colors = const {},
  List<ScoreLayer> layers = const [],
  ScoreCursor? cursor,
  ScoreCursorShape cursorShape = ScoreCursorShape.line,
  Color? cursorColor,
}) {
  if (layout.systemCount == 0) return;
  final size = region.size * space;
  // What stands around one system may reach in between that of the next.
  final first = max(layout.systemAt(region.top) - 1, 0);
  final end = min(layout.systemAt(region.bottom) + 2, layout.systemCount);
  void paint(CustomPainter painter) {
    canvas.save();
    painter.paint(canvas, size);
    canvas.restore();
  }

  void paintLayers({required bool below}) => paint(
    LayersPainter(
      layers: layers.where((layer) => layer.below == below).toList(),
      layout: layout,
      space: space,
      region: region,
    ),
  );

  paintLayers(below: true);
  paint(
    ScorePainter(
      layout: layout,
      texts: texts,
      space: space,
      region: region,
      first: first,
      end: end,
      selected: selected,
    ),
  );
  if (colors.isNotEmpty) {
    paint(
      ColorsPainter(
        layout: layout,
        texts: texts,
        space: space,
        region: region,
        first: first,
        end: end,
        colors: AlwaysStoppedAnimation(colors),
      ),
    );
  }
  if (cursor != null) {
    paint(
      CursorPainter(
        layout: layout,
        cursor: AlwaysStoppedAnimation(cursor),
        shape: cursorShape,
        color: cursorColor ?? texts.theme.cursor,
        space: space,
        region: region,
      ),
    );
  }
  paintLayers(below: false);
}

/// Something of the host's own drawn with a score.
abstract class ScoreLayer {
  const ScoreLayer({this.below = false, this.repaint});

  /// Whether it is under the notes, or over them and the cursor.
  final bool below;

  /// Tells when it has to be painted again. The score is not then.
  final Listenable? repaint;

  /// Paints what of it is in [region]. The canvas is in the layout's staff
  /// spaces.
  void paint(Canvas canvas, ScoreLayout layout, Rect region);

  /// Whether it differs from the one in its place before.
  bool shouldRepaint(covariant ScoreLayer old) => true;
}

/// Rectangles in one colour: the stretch that is looped, or the staves of one's
/// own part. See [ScorePlaces.bandsOf] and [ScorePlaces.partBands].
class BandsLayer extends ScoreLayer {
  const BandsLayer(this.bands, this.color, {super.below = true});

  final List<Rect> bands;
  final Color color;

  @override
  void paint(Canvas canvas, ScoreLayout layout, Rect region) {
    final paint = Paint()..color = color;
    for (final band in bands) {
      if (band.overlaps(region)) canvas.drawRect(band, paint);
    }
  }

  @override
  bool shouldRepaint(ScoreLayer old) =>
      old is! BandsLayer || old.color != color || !listEquals(old.bands, bands);
}

/// Draws [layers] where they are in [region].
class LayersPainter extends CustomPainter {
  LayersPainter({
    required this.layers,
    required this.layout,
    required this.space,
    required this.region,
  }) : super(
         repaint: Listenable.merge([for (final layer in layers) layer.repaint]),
       );

  final List<ScoreLayer> layers;
  final ScoreLayout layout;
  final double space;
  final Rect region;

  @override
  void paint(Canvas canvas, Size size) {
    canvas
      ..scale(space)
      ..translate(-region.left, -region.top);
    for (final layer in layers) {
      canvas.save();
      layer.paint(canvas, layout, region);
      canvas.restore();
    }
  }

  @override
  bool shouldRepaint(LayersPainter old) {
    if (old.layout != layout ||
        old.space != space ||
        old.region != region ||
        old.layers.length != layers.length) {
      return true;
    }
    for (var i = 0; i < layers.length; i++) {
      final a = old.layers[i], b = layers[i];
      if (identical(a, b)) continue;
      if (a.runtimeType != b.runtimeType ||
          a.repaint != b.repaint ||
          b.shouldRepaint(a)) {
        return true;
      }
    }
    return false;
  }
}

/// What is played.
class ScoreCursor {
  const ScoreCursor(this.time, {this.x});

  final ScoreTime time;

  /// Where it is drawn along the system, if not where [time] is: see
  /// [FollowPath].
  final double? x;

  @override
  bool operator ==(Object other) =>
      other is ScoreCursor && other.time == time && other.x == x;

  @override
  int get hashCode => Object.hash(time, x);
}

enum ScoreCursorShape {
  /// Over the notes that are played.
  line,

  /// Thin, for a cursor that also goes between the notes
  /// ([ScoreFollow.line]).
  hairline,

  /// Around the measure, for reading along.
  measure,
}

/// Draws what is held at the left edge of an endless score: the clef and key of
/// each staff where the ones written are out of sight, all on paper as wide as
/// the widest needs. They are faint, not to be taken for signs of the measure
/// they stand in, and the [layers] go on over them.
class HeldPainter extends CustomPainter {
  HeldPainter({
    required this.layout,
    required this.texts,
    required this.space,
    required this.leftEdge,
    this.layers = const [],
    Listenable? repaint,
  }) : super(
         repaint: Listenable.merge([
           repaint,
           for (final layer in layers) layer.repaint,
         ]),
       );

  final ScoreLayout layout;
  final ScoreTexts texts;
  final double space;

  /// Where in the layout the edge is.
  final double Function() leftEdge;
  final List<ScoreLayer> layers;

  @override
  void paint(Canvas canvas, Size size) {
    final left = leftEdge();
    final shown = heldAt(layout, left);
    if (shown.items.isEmpty) return;
    final staves = layout.stavesOf(0);
    final paper = Paint()..color = texts.theme.paper.withValues(alpha: 0.85);
    final ints = layout.held.ints;
    const fields = ScoreLayout.heldFields;
    final ink = texts.theme.color.withValues(alpha: texts.theme.color.a * 0.5);
    final strips = [
      for (final item in shown.items)
        if (staves[ints[item * fields]] case final staff)
          Rect.fromLTRB(
            left,
            staff.y - 1.5,
            left + shown.width,
            staff.y + staff.height + 1.5,
          ),
    ];
    for (final strip in strips) {
      canvas.drawRect(
        Rect.fromLTRB(
          0,
          strip.top * space,
          strip.width * space,
          strip.bottom * space,
        ),
        paper,
      );
    }
    _paintLayers(canvas, strips, left, below: true);
    for (final item in shown.items) {
      final staff = staves[ints[item * fields]];
      for (final line in layout.heldStaffLines) {
        if (line.y < staff.y - 0.1 || line.y > staff.y + staff.height + 0.1) {
          continue;
        }
        canvas.drawLine(
          Offset(0, line.y * space),
          Offset(shown.width * space, line.y * space),
          Paint()
            ..color = ink
            ..strokeWidth = line.width * space,
        );
      }
      final next = (item + 1) * fields;
      final end = next < ints.length
          ? ints[next + 1]
          : layout.heldGlyphs.ints.length ~/ ScoreLayout.glyphFields;
      for (var glyph = ints[item * fields + 1]; glyph < end; glyph++) {
        _paintGlyph(canvas, texts, layout.heldGlyphs, glyph, space, ink);
      }
    }
    _paintLayers(canvas, strips, left, below: false);
  }

  void _paintLayers(
    Canvas canvas,
    List<Rect> strips,
    double left, {
    required bool below,
  }) {
    if (!layers.any((layer) => layer.below == below)) return;
    // One after the other: what spans the staves would else be stronger where
    // two strips meet.
    var bottom = double.negativeInfinity;
    for (final strip in strips) {
      final region = Rect.fromLTRB(
        strip.left,
        max(strip.top, bottom),
        strip.right,
        strip.bottom,
      );
      bottom = strip.bottom;
      canvas
        ..save()
        ..scale(space)
        ..translate(-left, 0)
        ..clipRect(region);
      for (final layer in layers) {
        if (layer.below != below) continue;
        canvas.save();
        layer.paint(canvas, layout, region);
        canvas.restore();
      }
      canvas.restore();
    }
  }

  /// Which of [ScoreLayout.held] show when the left edge is at [left], and how
  /// wide the strip under them is.
  static ({List<int> items, double width}) heldAt(
    ScoreLayout layout,
    double left,
  ) {
    final (:ints, :floats) = layout.held;
    const fields = ScoreLayout.heldFields;
    final count = ints.length ~/ fields;
    double widthOf(int i) => floats[i * fields + 4];
    // Not where the ones that come next are still in sight beneath it.
    bool isClear(int i, double width) =>
        i + 1 == count ||
        ints[(i + 1) * fields] != ints[i * fields] ||
        floats[(i + 1) * fields + 2] >= left + width;

    final items = <int>[];
    int? current;
    for (var i = 0; i < count; i++) {
      // Once they are out of sight themselves.
      if (floats[i * fields + 3] <= left) current = i;
      if (i + 1 < count && ints[(i + 1) * fields] == ints[i * fields]) continue;
      if (current != null && isClear(current, widthOf(current))) {
        items.add(current);
      }
      current = null;
    }
    // As wide as the widest that shows. That one stays, so the width does.
    final width = items.fold(0.0, (most, i) => max(most, widthOf(i)));
    items.removeWhere((i) => !isClear(i, width));
    return (items: items, width: width);
  }

  @override
  bool shouldRepaint(HeldPainter old) =>
      old.layout != layout ||
      old.texts != texts ||
      old.space != space ||
      old.leftEdge != leftEdge ||
      !listEquals(old.layers, layers);
}

/// Draws the cursor where it is in [region], over a [ScorePainter]'s picture,
/// which need not be painted again when it moves.
class CursorPainter extends CustomPainter {
  CursorPainter({
    required this.layout,
    required this.cursor,
    required this.color,
    required this.space,
    required this.region,
    this.shape = ScoreCursorShape.line,
  }) : super(repaint: cursor);

  final ScoreLayout layout;
  final ValueListenable<ScoreCursor?> cursor;
  final ScoreCursorShape shape;
  final Color color;
  final double space;
  final Rect region;

  static const _width = 1.2;

  /// In pixels.
  static const _hairline = 2.0;

  @override
  void paint(Canvas canvas, Size size) {
    final at = cursor.value;
    if (at == null) return;
    final Rect mark;
    switch (shape) {
      case ScoreCursorShape.line || ScoreCursorShape.hairline:
        final place = layout.placeOf(at.time);
        if (place == null) return;
        final staves = layout.systemStaves(place.system);
        // Over the head that starts there.
        final x = (at.x ?? place.x) + _width / 2;
        final half = shape == ScoreCursorShape.line
            ? _width / 2
            : _hairline / space / 2;
        mark = Rect.fromLTRB(
          x - half,
          staves.top - 1,
          x + half,
          staves.bottom + 1,
        );
      case ScoreCursorShape.measure:
        final box = layout.measureBox(at.time.measure)?.box;
        if (box == null) return;
        mark = Rect.fromLTRB(box.left, box.top - 1, box.right, box.bottom + 1);
    }
    if (!mark.inflate(1).overlaps(region)) return;
    final rect = Rect.fromPoints(
      (mark.topLeft - region.topLeft) * space,
      (mark.bottomRight - region.topLeft) * space,
    );
    final paint = Paint()..color = color;
    if (shape != ScoreCursorShape.measure) {
      canvas.drawRect(rect, paint);
      return;
    }
    final around = RRect.fromRectAndRadius(rect, Radius.circular(space / 2));
    canvas
      ..drawRRect(around, Paint()..color = color.withValues(alpha: color.a / 4))
      ..drawRRect(
        around,
        paint
          ..style = PaintingStyle.stroke
          ..strokeWidth = max(space * 0.4, 1.5),
      );
  }

  @override
  bool shouldRepaint(CursorPainter old) =>
      old.layout != layout ||
      old.cursor != cursor ||
      old.shape != shape ||
      old.color != color ||
      old.space != space ||
      old.region != region;
}
