import 'dart:math';
import 'dart:ui';

import 'layout.dart';
import 'score.dart';

/// A point of a score that stays with its music, however it is laid out: for
/// what is drawn on it.
class ScoreAnchor {
  const ScoreAnchor({
    required this.measure,
    required this.x,
    required this.y,
    this.lead,
    this.part,
    this.staff = 1,
  });

  final int measure;

  /// The part, and its staff from 1, that [y] is on. Null for the first staff
  /// of the system.
  final int? part;
  final int staff;

  /// How far through the measure's width, from 0 to 1. Beyond those it is
  /// outside.
  final double x;

  /// In heights of the staff from its top line; of a usual one on a single
  /// line.
  final double y;

  /// Where in the measure's width its first note was, after the signs a
  /// measure may or may not begin with. What is before it stays before it.
  /// Null when that is not known: [x] is then of all of the measure as it is.
  final double? lead;

  @override
  bool operator ==(Object other) =>
      other is ScoreAnchor &&
      other.measure == measure &&
      other.part == part &&
      other.staff == staff &&
      other.x == x &&
      other.y == y &&
      other.lead == lead;

  @override
  int get hashCode => Object.hash(measure, part, staff, x, y, lead);
}

/// A lyric, or what is sung in its place, as drawn.
class LyricBox {
  const LyricBox({
    required this.note,
    required this.lyric,
    required this.text,
    required this.box,
  });

  final int note;

  /// Which of the note's lyrics, for [Score.verseOf].
  final int lyric;
  final String text;
  final Rect box;
}

/// Where the things of a score are in a layout of it, in staff spaces.
extension ScorePlaces on ScoreLayout {
  /// What a stretch of time covers of the staves: a rectangle in each system.
  List<Rect> bandsOf(ScoreTime from, ScoreTime to) {
    final start = placeOf(from), stop = placeOf(to);
    if (start == null || stop == null) return const [];
    return [
      for (var s = start.system; s <= stop.system; s++)
        if (systemStaves(s) case final staves)
          Rect.fromLTRB(
            s == start.system ? start.x : staves.left,
            staves.top,
            s == stop.system ? stop.x : staves.right,
            staves.bottom,
          ),
    ].where((band) => band.width > 0).toList();
  }

  /// The staves of a part, in each system.
  List<Rect> partBands(int part) {
    final bands = <Rect>[];
    for (var s = 0; s < systemCount; s++) {
      final line = systemStaves(s);
      double? top, bottom;
      for (final staff in stavesOf(s)) {
        if (staff.part != part) continue;
        top ??= staff.y;
        bottom = staff.y + staff.height;
      }
      if (top == null || bottom == null) continue;
      bands.add(Rect.fromLTRB(line.left, top, line.right, bottom).inflateY(.5));
    }
    return bands;
  }

  /// The part whose name or clef, at the head of a system, is at a point: that
  /// of the nearest staff within [reach] up or down.
  int? staffHeadAt(Offset point, {double reach = 1.5}) {
    if (systemCount == 0) return null;
    final system = systemAt(point.dy);
    const clef = 3.5;
    if (point.dx > systemStaves(system).left + clef) return null;
    int? part;
    var nearest = reach;
    for (final staff in stavesOf(system)) {
      final distance = max(
        max(staff.y - point.dy, point.dy - staff.y - staff.height),
        0.0,
      );
      if (distance > nearest || (part != null && distance == nearest)) continue;
      nearest = distance;
      part = staff.part;
    }
    return part;
  }

  /// The lyrics, each as wide as its text and as high as its letters reach.
  List<LyricBox> get lyrics {
    final (:ints, :floats) = texts;
    return [
      for (var i = 0; i < ints.length; i += ScoreLayout.textFields)
        if (ints[i + 8] >= 0)
          LyricBox(
            note: ints[i],
            lyric: ints[i + 8],
            text: textOf(i ~/ ScoreLayout.textFields),
            box: Rect.fromLTRB(
              floats[i + 4],
              floats[i + 5] - 0.8 * floats[i + 7],
              floats[i + 4] + floats[i + 6],
              floats[i + 5] + 0.25 * floats[i + 7],
            ),
          ),
    ];
  }

  /// A point tied to its measure, and to the nearest staff there. Null when
  /// nothing is laid out.
  ScoreAnchor? anchorAt(Offset point) {
    final time = timeAt(point);
    final box = time == null ? null : measureBox(time.measure);
    if (time == null || box == null) return null;
    final staves = stavesOf(box.system);
    double from(({int part, int staff, double y, double height}) s) =>
        max(s.y - point.dy, point.dy - s.y - s.height);
    final staff = staves.reduce((a, b) => from(b) < from(a) ? b : a);
    return ScoreAnchor(
      measure: time.measure,
      part: staff.part,
      staff: staff.staff,
      x: (point.dx - box.box.left) / box.box.width,
      y: (point.dy - staff.y) / _unitOf(staff.height),
      lead: _leadOf(time.measure, box.box),
    );
  }

  // One of a single line has no height.
  static double _unitOf(double staffHeight) =>
      staffHeight > 0 ? staffHeight : 4;

  double _leadOf(int measure, Rect box) =>
      (((placeOf((measure: measure, at: 0))?.x ?? box.left) - box.left) /
              box.width)
          .clamp(0.0, 1.0);

  /// Where an anchor is. Null when its measure or its staff is not shown.
  Offset? offsetOf(ScoreAnchor anchor) =>
      offsetsOf(anchor, [Offset(anchor.x, anchor.y)])?.first;

  /// Where points are that are tied to a measure like [anchor], each with an x
  /// and y of its own.
  List<Offset>? offsetsOf(ScoreAnchor anchor, Iterable<Offset> points) {
    final place = measureBox(anchor.measure);
    if (place == null) return null;
    final (:system, :box) = place;
    for (final staff in stavesOf(system)) {
      if (anchor.part != null &&
          (staff.part != anchor.part || staff.staff != anchor.staff)) {
        continue;
      }
      final lead = _leadOf(anchor.measure, box);
      final was = anchor.lead ?? lead;
      return [
        for (final point in points)
          Offset(
            box.left + _ratioIn(point.dx, was, lead) * box.width,
            staff.y + point.dy * _unitOf(staff.height),
          ),
      ];
    }
    return null;
  }

  static double _ratioIn(double x, double was, double lead) {
    if (x <= 0 || x >= 1) return x;
    return x < was
        ? x / was * lead
        : was >= 1
        ? lead
        : lead + (x - was) / (1 - was) * (1 - lead);
  }
}

extension on Rect {
  Rect inflateY(double by) => Rect.fromLTRB(left, top - by, right, bottom + by);
}
