import 'dart:io';
import 'dart:ui';

import 'package:flutter_test/flutter_test.dart';
import 'package:ismel_flutter/ismel_flutter.dart';

void main() {
  final score = Score.parse(
    File('../tests/fixtures/auld_lang_syne.musicxml').readAsBytesSync(),
  );
  final column = ScoreLayout(score, width: 60);

  test('lays a score out on pages', () {
    expect(score.pageSize, isNull);
    const page = PageSize(width: 60, height: 80, left: 7);
    final layout = ScoreLayout(score, page: page);
    expect(layout.endless, isFalse);
    expect(layout.pageCount, greaterThan(1));
    expect(layout.width, 60);
    expect(layout.height, 80.0 * layout.pageCount);
    var next = 0;
    for (var i = 0; i < layout.pageCount; i++) {
      expect(layout.pageRect(i), Rect.fromLTWH(0, 80.0 * i, 60, 80));
      final (:first, :end) = layout.systemsOf(i);
      expect(first, next);
      expect(end, greaterThan(first));
      for (var s = first; s < end; s++) {
        expect(layout.pageOf(s), i);
        expect(layout.systemStaves(s).left, greaterThanOrEqualTo(7));
      }
      next = end;
    }
    expect(next, layout.systemCount);
    expect(layout.pageAt(-5), 0);
    expect(layout.pageAt(80), 1);
    expect(layout.pageAt(1e9), layout.pageCount - 1);
    const fields = ScoreLayout.textFields;
    final numbers = [
      for (var i = 0; i < layout.texts.ints.length ~/ fields; i++)
        if (layout.texts.ints[i * fields + 1] ==
            ScoreTextStyle.pageNumber.index)
          layout.textOf(i),
    ];
    expect(numbers.first, '1');
    expect(numbers, hasLength(layout.pageCount));

    expect(column.pageCount, 0);
    expect(column.pageOf(1), isNull);
    for (var s = 0; s < column.systemCount; s++) {
      expect(column.systemAt(column.systemStaves(s).center.dy), s);
    }
  });

  test('finds the lyrics', () {
    final lyrics = column.lyrics;
    expect(lyrics.first.text, 'Should');
    expect(lyrics.first.lyric, 0);
    expect(score.note(lyrics.first.note)?.part, 0);
    expect(lyrics.first.box.height, closeTo(2.3 * 1.05, 0.01));
    expect(score.verseOf(lyrics.first.note, 0), 'part1verse1');
    expect(score.verseOf(lyrics.first.note, 7), isNull);
  });

  test('marks a stretch of time, and a part', () {
    const from = (measure: 1, at: 0.25), to = (measure: 9, at: 0.5);
    final last = column.placeOf(to);
    final bands = column.bandsOf(from, to);
    expect(bands, hasLength((last?.system ?? 0) + 1));
    expect(bands.first.left, closeTo(column.placeOf(from)?.x ?? 0, 1e-3));
    expect(bands.first.right, column.systemStaves(0).right);
    expect(bands[1].left, column.systemStaves(1).left);
    expect(bands.last.right, closeTo(last?.x ?? 0, 1e-3));
    expect(column.bandsOf(to, from), isEmpty);
    expect(column.bandsOf(from, (measure: 999, at: 0)), isEmpty);

    final own = column.partBands(2);
    expect(own, hasLength(column.systemCount));
    final staff = column.stavesOf(0)[2];
    expect(own.first.top, staff.y - 0.5);
    expect(own.first.bottom, staff.y + 4.5);
    expect(column.partBands(9), isEmpty);
  });

  test('finds the part at the head of a system', () {
    final left = column.systemStaves(1).left;
    for (final staff in column.stavesOf(1)) {
      expect(column.staffHeadAt(Offset(left + 1, staff.y + 2)), staff.part);
      expect(column.staffHeadAt(Offset(0, staff.y - 1)), staff.part);
      expect(column.staffHeadAt(Offset(left + 5, staff.y + 2)), isNull);
      expect(column.staffHeadAt(Offset(left + 1, staff.y - 2.5)), isNull);
    }
  });

  test('ties a point to its music', () {
    final wide = ScoreLayout(score, width: 100);
    final narrow = ScoreLayout(score, width: 45);
    for (var i = 0; i < score.noteCount; i += 7) {
      final box = wide.boxOf(i)?.box;
      // Not every rest is drawn.
      if (box == null) continue;
      for (final point in [
        box.center,
        box.topLeft - const Offset(0, 3),
        box.centerLeft - const Offset(3, 0),
      ]) {
        final anchor = wide.anchorAt(point);
        final back = anchor == null ? null : wide.offsetOf(anchor);
        expect(back, isNotNull);
        expect(((back ?? Offset.zero) - point).distance, lessThan(1e-3));
      }
      // At the note in another layout too, where a measure may begin with
      // signs that it had not.
      final anchor = wide.anchorAt(box.centerLeft);
      final there = anchor == null ? null : narrow.offsetOf(anchor);
      final note = narrow.boxOf(i)?.box ?? Rect.zero;
      expect(((there ?? Offset.zero) - note.centerLeft).distance, lessThan(4));
      final first = wide.placeOf((measure: score.note(i)?.measure ?? 0, at: 0));
      if (((first?.x ?? 0) - box.left).abs() < 1e-3) {
        expect(there?.dx, closeTo(note.left, 0.01));
      }
    }
    final alto = wide.anchorAt(
      wide.partBands(1).first.center + const Offset(0, 1),
    );
    expect(alto?.part, 1);
    final without = ScoreLayout(
      score,
      width: 100,
      parts: [true, false, true, true],
    );
    if (alto != null) expect(without.offsetOf(alto), isNull);
    expect(wide.offsetOf(const ScoreAnchor(measure: 999, x: 0, y: 0)), isNull);
    // Several at once; without a lead they are of the measure as it is.
    final box = narrow.measureBox(0)?.box ?? Rect.zero;
    const share = [Offset(0.25, 0), Offset(0.5, 1), Offset(1.5, 2)];
    expect(
      narrow
          .offsetsOf(const ScoreAnchor(measure: 0, x: 0, y: 0), share)
          ?.map((at) => (at.dx - box.left) / box.width),
      [for (final at in share) closeTo(at.dx, 1e-4)],
    );
    expect(score.staffCountOf(0), 1);
    expect(score.staffCountOf(99), 0);
    // Of no part, on the first staff.
    expect(
      wide.offsetOf(const ScoreAnchor(measure: 0, x: 0, y: 0))?.dy,
      wide.systemStaves(0).top,
    );
  });

  test('goes evenly along a row, but over a jump', () {
    final row = ScoreLayout(score);
    // Eight measures twice, a whole note to a second.
    ScoreTime timeAt(double ms) {
      final whole = ms / 1000 % 8;
      return (measure: whole.floor(), at: whole % 1);
    }

    double raw(double ms) => row.placeOf(timeAt(ms))?.x ?? 0;
    double unevenness(double Function(double) at) {
      var most = 0.0;
      for (var ms = 1000.0; ms < 6000; ms += 40) {
        final change = (at(ms + 80) - 2 * at(ms + 40) + at(ms)).abs();
        if (change > most) most = change;
      }
      return most;
    }

    final path = FollowPath(row, duration: 15999, timeAt: timeAt, beat: 250);
    expect(unevenness(path.xAt), lessThan(unevenness(raw) * 0.7));
    expect(path.xAt(-100), closeTo(raw(0), 1e-6));
    expect(path.xAt(1e9), closeTo(raw(15999), 1));
    // Near the music all the time, and at once back at the repeat.
    for (var ms = 0.0; ms < 15999; ms += 130) {
      expect(path.xAt(ms), closeTo(raw(ms), 4));
    }
    expect(path.xAt(7900), greaterThan(path.xAt(8001) + 50));
    expect(FollowPath(row, duration: 0, timeAt: timeAt).xAt(10), raw(0));
  });

  test('goes evenly over bar lines, however wide', () {
    final row = ScoreLayout(score);
    // At 84 beats a minute.
    const beat = 60000 / 84;
    final starts = [0.0];
    for (var m = 0; m < score.measureCount; m++) {
      starts.add(starts.last + score.measureLength(m) * 4 * beat);
    }
    ScoreTime timeAt(double ms) {
      final next = starts.indexWhere((s) => s > ms);
      final m = (next < 0 ? starts.length - 1 : next) - 1;
      return (measure: m, at: (ms - starts[m]) / 4 / beat);
    }

    final path = FollowPath(
      row,
      duration: starts.last - 1,
      timeAt: timeAt,
      beat: beat,
    );
    const frame = 1000 / 60;
    final mean = path.xAt(starts.last) / starts.last * frame;
    for (var ms = 0.0; ms + frame < starts.last; ms += frame) {
      expect(path.xAt(ms + frame) - path.xAt(ms), lessThan(4 * mean));
    }
  });

  test('has a playhead that is even and does not drift', () {
    final head = Playhead();
    expect(head.advance(const Duration(milliseconds: 900), 500), 500);
    // Told only in steps of 50.
    var last = 500.0;
    for (var ms = 16; ms < 3000; ms += 16) {
      final at = head.advance(
        Duration(milliseconds: 900 + ms),
        500 + (ms ~/ 50) * 50,
      );
      expect(at - last, inInclusiveRange(3, 30));
      expect(at, closeTo(500 + ms, 50));
      last = at;
    }
    expect(head.advance(const Duration(milliseconds: 4000), 100), 100);
    head.set(700);
    expect(head.ms, 700);
    // The time it stood still does not count.
    expect(head.advance(const Duration(seconds: 60), 710), 710);
    final fast = Playhead()..advance(Duration.zero, 0, speed: 2);
    expect(
      fast.advance(const Duration(milliseconds: 20), 40, speed: 2),
      closeTo(40, 1e-9),
    );
  });
}
