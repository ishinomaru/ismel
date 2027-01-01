import 'dart:convert';
import 'dart:io';
import 'dart:math';
import 'dart:ui' as ui;

import 'package:flutter/foundation.dart';
import 'package:flutter/gestures.dart';
import 'package:flutter/rendering.dart';
import 'package:flutter/services.dart';
import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:ismel_flutter/ismel_flutter.dart';

// The view in these tests, in pixels.
const width = 800.0, height = 600.0;

/// The pixels under a [RepaintBoundary].
Future<List<int>> picture(WidgetTester tester, GlobalKey shown) async {
  final boundary = shown.currentContext?.findRenderObject();
  final bytes = await tester.runAsync(() async {
    final image = await (boundary as RenderRepaintBoundary).toImage();
    return (await image.toByteData())?.buffer.asUint8List();
  });
  return bytes ?? const [];
}

Future<void> loadMusicFont() {
  final font = File('fonts/Bravura.otf').readAsBytesSync();
  final loader = FontLoader('packages/ismel_flutter/Bravura')
    ..addFont(Future.value(ByteData.sublistView(font)));
  return loader.load();
}

void main() {
  final texts = ScoreTexts(const ScoreTheme());
  final score = Score.parse(
    File('../tests/fixtures/auld_lang_syne.musicxml').readAsBytesSync(),
  );
  final column = ScoreLayout(score, width: 60, measureText: texts.measure);
  final row = ScoreLayout(score, measureText: texts.measure);
  const paper = PageSize(width: 60, height: 120);
  final pages = ScoreLayout(score, page: paper, measureText: texts.measure);
  const there = (measure: 9, at: 0.0);

  var cursor = ValueNotifier<ScoreCursor?>(null);
  var controller = ScoreViewController();
  final bucket = PageStorageBucket();
  setUp(() {
    cursor = ValueNotifier(null);
    controller = ScoreViewController();
  });
  tearDown(() {
    cursor.dispose();
    controller.dispose();
  });

  Widget view(
    ScoreLayout layout, {
    double space = 12,
    ScoreFollow follow = ScoreFollow.turns,
    bool isPlaying = true,
    EdgeInsets padding = EdgeInsets.zero,
    TextDirection direction = TextDirection.ltr,
    ValueChanged<Offset>? onTap,
    ValueChanged<Offset>? onLongPress,
    ValueChanged<double>? onZoom,
    double leastSpace = 0,
    double mostSpace = double.infinity,
    ValueListenable<Map<int, Color>>? colors,
    Set<int> selected = const {},
    bool fingerScrolls = true,
    List<ScoreLayer> layers = const [],
    bool holdSigns = true,
    double lineAt = 0.5,
    Size size = const Size(width, height),
  }) => Directionality(
    textDirection: direction,
    child: Align(
      alignment: Alignment.topLeft,
      child: SizedBox.fromSize(
        size: size,
        child: ScoreView(
          layout: layout,
          texts: texts,
          space: space,
          cursor: cursor,
          follow: follow,
          isPlaying: isPlaying,
          lineAt: lineAt,
          holdSigns: holdSigns,
          padding: padding,
          onTap: onTap,
          onLongPress: onLongPress,
          onZoom: onZoom,
          leastSpace: leastSpace,
          mostSpace: mostSpace,
          colors: colors,
          selected: selected,
          fingerScrolls: fingerScrolls,
          layers: layers,
          controller: controller,
        ),
      ),
    ),
  );

  Offset at(Offset point) => controller.toView(point) ?? Offset.infinite;
  Offset corner() => controller.toScore(Offset.zero) ?? Offset.infinite;
  int systemOf(ScoreTime time) => column.placeOf(time)?.system ?? -1;
  double xOf(ScoreTime time) => row.placeOf(time)?.x ?? -1;
  Offset centreOf(ScoreLayout layout, int note) =>
      layout.boxOf(note)?.box.center ?? Offset.infinite;

  // ---- Drawing and tapping -------------------------------------------------

  testWidgets('finds what is tapped, however it is laid out', (tester) async {
    for (final layout in [column, row, pages]) {
      Offset? tapped;
      await tester.pumpWidget(view(layout, onTap: (p) => tapped = p));
      await tester.tapAt(at(centreOf(layout, 0)));
      expect(layout.noteAt(tapped ?? Offset.zero), 0);

      // And after scrolling.
      final way = layout.endless
          ? const Offset(-500, 0)
          : const Offset(0, -300);
      await tester.drag(find.byType(ScoreView), way);
      await tester.pumpAndSettle();
      final note = [
        for (var i = 0; i < score.noteCount; i++)
          if ((Offset.zero & const Size(width, height))
              .deflate(20)
              .contains(at(centreOf(layout, i))))
            i,
      ].last;
      await tester.tapAt(at(centreOf(layout, note)));
      expect(layout.noteAt(tapped ?? Offset.zero), note);
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('finds what is tapped beside the score', (tester) async {
    for (final layout in [column, row, pages]) {
      Offset? tapped;
      await tester.pumpWidget(view(layout, space: 5, onTap: (p) => tapped = p));
      const corner = Offset(width - 2, height - 2);
      await tester.tapAt(corner);
      final point = tapped;
      expect(point, isNotNull);
      if (point == null) return;
      expect((at(point) - corner).distance, lessThan(0.1));
      expect(layout.timeAt(point), isNotNull);
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('takes no long touch for a tap', (tester) async {
    var taps = 0;
    await tester.pumpWidget(view(column, onTap: (_) => taps++));
    final finger = await tester.startGesture(const Offset(100, 100));
    await tester.pump(const Duration(milliseconds: 700));
    await finger.up(timeStamp: const Duration(milliseconds: 700));
    expect(taps, 0);
    final quick = await tester.startGesture(const Offset(100, 100));
    await quick.up(timeStamp: const Duration(milliseconds: 100));
    expect(taps, 1);
  });

  testWidgets('takes no touch that stops it for a tap', (tester) async {
    var taps = 0;
    await tester.pumpWidget(view(column, onTap: (_) => taps++));
    await tester.fling(find.byType(ScoreView), const Offset(0, -200), 2000);
    await tester.pump(const Duration(milliseconds: 100));
    await tester.tapAt(const Offset(100, 100));
    expect(taps, 0);
    await tester.pumpAndSettle();
    await tester.pump(const Duration(milliseconds: 200));
    await tester.tapAt(const Offset(100, 100));
    expect(taps, 1);
    // One that the view makes by itself does not count.
    cursor.value = const ScoreCursor((measure: 20, at: 0));
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 50));
    await tester.tapAt(const Offset(100, 100));
    expect(taps, 2);
    await tester.pumpAndSettle();
  });

  testWidgets('takes the tap of a screen reader', (tester) async {
    final semantics = tester.ensureSemantics();
    var taps = 0, holds = 0;
    await tester.pumpWidget(
      view(column, onTap: (_) => taps++, onLongPress: (_) => holds++),
    );
    tester.semantics.tap(find.semantics.byAction(SemanticsAction.tap));
    expect(taps, 1);
    // Also after two fingers.
    final one = await tester.startGesture(const Offset(100, 100));
    final two = await tester.startGesture(const Offset(300, 100));
    await one.up();
    await two.up();
    expect(taps, 1);
    tester.semantics.tap(find.semantics.byAction(SemanticsAction.tap));
    expect(taps, 2);
    tester.semantics.longPress(
      find.semantics.byAction(SemanticsAction.longPress),
    );
    expect(holds, 1);
    semantics.dispose();
  });

  testWidgets('lets a finger stop it both ways', (tester) async {
    var taps = 0;
    await tester.pumpWidget(view(row, space: 60, onTap: (_) => taps++));
    // Down first, so that it is across that goes on by itself.
    Future<void> fling(int steps) async {
      final finger = await tester.startGesture(const Offset(400, 350));
      await finger.moveBy(const Offset(0, -25), timeStamp: Duration.zero);
      for (var i = 1; i <= steps; i++) {
        await finger.moveBy(
          const Offset(-25, -12),
          timeStamp: Duration(milliseconds: 16 * i),
        );
        await tester.pump(const Duration(milliseconds: 16));
      }
      await finger.up(timeStamp: Duration(milliseconds: 16 * (steps + 1)));
      await tester.pump(const Duration(milliseconds: 16));
    }

    await fling(5);
    final going = corner();
    await tester.pump(const Duration(milliseconds: 50));
    expect(corner().dx, greaterThan(going.dx));
    expect(corner().dy, greaterThan(going.dy));
    final finger = await tester.startGesture(const Offset(100, 100));
    final stopped = corner();
    await tester.pump(const Duration(milliseconds: 100));
    expect(corner(), stopped);
    await finger.up();
    expect(taps, 0);
    await tester.pumpAndSettle();

    // Also once it has come to its end one of the ways. Till then it is the
    // user's.
    controller.reveal((measure: 0, at: 0), animate: false);
    await tester.pumpWidget(view(row, space: 10, onTap: (_) => taps++));
    await fling(12);
    final down = corner().dy;
    await tester.pump(const Duration(milliseconds: 200));
    await tester.pump(const Duration(milliseconds: 200));
    expect(corner().dy, down);
    cursor.value = const ScoreCursor((measure: 0, at: 0));
    final gliding = corner();
    await tester.pump(const Duration(milliseconds: 50));
    expect(corner().dx, greaterThan(gliding.dx));
    await tester.tapAt(const Offset(100, 100));
    expect(taps, 0);
    await tester.pumpAndSettle();
    await tester.pump(const Duration(milliseconds: 200));
    await tester.tapAt(const Offset(100, 100));
    expect(taps, 1);
  });

  testWidgets('follows after a host has stopped it going on across', (
    tester,
  ) async {
    await tester.pumpWidget(view(pages, space: 40));
    final finger = await tester.startGesture(const Offset(400, 350));
    await finger.moveBy(const Offset(0, -25), timeStamp: Duration.zero);
    for (var i = 1; i <= 6; i++) {
      await finger.moveBy(
        const Offset(-25, -12),
        timeStamp: Duration(milliseconds: 16 * i),
      );
      await tester.pump(const Duration(milliseconds: 16));
    }
    await finger.up(timeStamp: const Duration(milliseconds: 112));
    await tester.pump(const Duration(milliseconds: 16));
    controller.revealRect(pages.systemStaves(0), animate: false);
    await tester.pumpAndSettle();
    final there = (measure: score.measureCount - 1, at: 0.0);
    final place = pages.placeOf(there);
    expect(place?.system, greaterThan(0));
    cursor.value = ScoreCursor(there);
    await tester.pumpAndSettle();
    final y = pages.systemStaves(place?.system ?? 0).top;
    expect(at(Offset(place?.x ?? 0, y)).dy, inInclusiveRange(0, height));
  });

  // What goes on across ends without a word when the view is moved across.
  testWidgets('follows after what went on across was moved', (tester) async {
    Future<void> fling(Offset by) async {
      final finger = await tester.startGesture(const Offset(400, 350));
      var before = corner();
      for (var i = 0; i < 5; i++) {
        // The finger's from here on, whatever moved it before.
        if (i == 4) before = corner();
        await finger.moveBy(by, timeStamp: Duration(milliseconds: 16 * i));
        await tester.pump(const Duration(milliseconds: 16));
      }
      expect((corner() - before).dx * 40, moreOrLessEquals(-by.dx, epsilon: 1));
      await finger.up(timeStamp: const Duration(milliseconds: 80));
      await tester.pump(const Duration(milliseconds: 16));
    }

    Future<void> follows() async {
      await tester.pumpAndSettle(const Duration(milliseconds: 50));
      for (final measure in [3, 8, score.measureCount - 1]) {
        final time = (measure: measure, at: 0.0);
        cursor.value = ScoreCursor(time);
        await tester.pumpAndSettle();
        final place = pages.placeOf(time)!;
        final y = pages.systemStaves(place.system).top;
        expect(at(Offset(place.x, y)).dy, inInclusiveRange(0, height));
      }
      await tester.pumpWidget(const SizedBox());
      cursor.value = null;
    }

    // While it turns across.
    await tester.pumpWidget(view(pages, space: 40));
    cursor.value = const ScoreCursor((measure: 0, at: 0));
    await tester.pump(const Duration(milliseconds: 16));
    await fling(const Offset(20, -25));
    await follows();

    // By the host.
    for (final (by, animate) in [
      (const Offset(-25, 0), true),
      (const Offset(-25, 0), false),
      // Across as the way that is not dragged.
      (const Offset(-17, -30), true),
      (const Offset(-17, -30), false),
    ]) {
      await tester.pumpWidget(view(pages, space: 40));
      await fling(by);
      final top = corner();
      controller.revealRect(
        Offset(0, top.dy + 1) & Size.zero,
        animate: animate,
      );
      await follows();
    }
  });

  testWidgets('goes where the host wants, also when it is not to follow', (
    tester,
  ) async {
    await tester.pumpWidget(view(row));
    controller.reveal(there);
    await tester.pumpWidget(view(row, follow: ScoreFollow.none));
    await tester.pumpAndSettle();
    expect(at(Offset(xOf(there), 0)).dx, inInclusiveRange(0, width));

    // Where a turn is already going to.
    for (final reveal in [
      () => controller.reveal(there),
      () => controller.revealRect(Offset(xOf(there), 1) & Size.zero),
    ]) {
      cursor.value = null;
      await tester.pumpWidget(const SizedBox());
      await tester.pumpWidget(view(row));
      cursor.value = const ScoreCursor(there);
      await tester.pump();
      await tester.pump(const Duration(milliseconds: 50));
      reveal();
      await tester.pumpWidget(view(row, follow: ScoreFollow.none));
      await tester.pumpAndSettle();
      expect(at(Offset(xOf(there), 0)).dx, inInclusiveRange(0, width));
    }
    cursor.value = null;
  });

  testWidgets('stops a turn when it is not to follow any more', (tester) async {
    await tester.pumpWidget(view(row));
    cursor.value = const ScoreCursor(there);
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 50));
    final going = corner();
    expect(going.dx, greaterThan(0));
    await tester.pumpWidget(view(row, follow: ScoreFollow.none));
    await tester.pump();
    final stopped = corner();
    await tester.pumpAndSettle();
    expect(corner(), stopped);
  });

  testWidgets('goes both ways with one finger', (tester) async {
    for (final layout in [row, pages]) {
      await tester.pumpWidget(view(layout, space: 40));
      final finger = await tester.startGesture(const Offset(400, 300));
      final start = corner();
      for (var i = 0; i < 20; i++) {
        await finger.moveBy(
          const Offset(-10, -10),
          timeStamp: Duration(milliseconds: 16 * i),
        );
        await tester.pump(const Duration(milliseconds: 16));
      }
      final gone = (corner() - start) * 40;
      expect(gone.dx, inInclusiveRange(150, 200));
      expect(gone.dy, inInclusiveRange(150, 200));
      final let = corner();
      await finger.up(timeStamp: const Duration(milliseconds: 320));
      await tester.pumpAndSettle();
      expect(corner().dx, greaterThan(let.dx + 0.5));
      expect(corner().dy, greaterThan(let.dy + 0.5));

      // Straight on is straight on.
      final along = layout.endless ? const Offset(12, 2) : const Offset(2, 12);
      final before = corner();
      final other = await tester.startGesture(const Offset(400, 300));
      for (var i = 0; i < 12; i++) {
        await other.moveBy(along);
      }
      await other.up();
      await tester.pumpAndSettle();
      if (layout.endless) {
        expect(corner().dy, before.dy);
        expect(corner().dx, lessThan(before.dx));
      } else {
        expect(corner().dx, before.dx);
        expect(corner().dy, lessThan(before.dy));
      }
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('keeps the top of an endless score made larger', (tester) async {
    await tester.pumpWidget(view(row, space: 12));
    await tester.drag(find.byType(ScoreView), const Offset(-500, 0));
    await tester.pumpAndSettle();
    await tester.pumpWidget(view(row, space: 40));
    await tester.pumpAndSettle();
    expect(corner().dy, 0);
    expect(corner().dx, greaterThan(10));
  });

  testWidgets('zooms no further than it may', (tester) async {
    final asked = <double>[];
    await tester.pumpWidget(
      view(row, space: 10, onZoom: asked.add, leastSpace: 8, mostSpace: 15),
    );
    for (final (from, by) in [(50.0, 200.0), (250.0, -200.0)]) {
      final a = await tester.startGesture(Offset(400 - from, 300));
      final b = await tester.startGesture(Offset(400 + from, 300), pointer: 7);
      final wide = controller.toScore(const Offset(width, 0))!.dx - corner().dx;
      await a.moveBy(Offset(-by, 0));
      await b.moveBy(Offset(by, 0));
      await tester.pump();
      final now = controller.toScore(const Offset(width, 0))!.dx - corner().dx;
      expect(wide / now, closeTo(by > 0 ? 1.5 : 0.8, 0.01));
      await a.up();
      await b.up();
      await tester.pumpAndSettle();
    }
    expect(asked, [closeTo(15, 0.01), closeTo(8, 0.01)]);
  });

  test('has pieces without gaps or overlaps', () {
    for (var i = 1; i < column.systemCount; i++) {
      expect(column.systemRegion(i).top, column.systemRegion(i - 1).bottom);
    }
  });

  testWidgets('scrolls down an endless system higher than the view', (
    tester,
  ) async {
    const space = 16.0;
    expect(row.height * space, greaterThan(height));
    await tester.pumpWidget(view(row, space: space));
    await tester.drag(find.byType(ScoreView), const Offset(0, -5000));
    await tester.pumpAndSettle();
    expect(at(Offset(0, row.height)).dy, closeTo(height, 0.1));
  });

  testWidgets('scrolls across pages wider than the view', (tester) async {
    await tester.pumpWidget(view(pages, space: 20));
    await tester.drag(find.byType(ScoreView), const Offset(-5000, 0));
    await tester.pumpAndSettle();
    expect(at(Offset(pages.width, 0)).dx, closeTo(width, 0.1));
    // Smaller ones stand in the middle.
    await tester.pumpWidget(view(pages, space: 5));
    await tester.pumpAndSettle();
    expect(at(Offset.zero).dx, closeTo((width - 300) / 2, 0.1));
  });

  testWidgets('leaves a gap between pages', (tester) async {
    await tester.pumpWidget(view(pages, space: 5));
    final second = pages.pageRect(1).topLeft;
    expect(at(second).dy, 120 * 5 + 12);
    expect(controller.toScore(at(second)), second);
    // Within the gap is the end of the page before.
    expect(
      controller.toScore(at(second) - const Offset(0, 13))?.dy,
      lessThan(second.dy),
    );
  });

  testWidgets('runs from the left in any language', (tester) async {
    for (final layout in [column, row]) {
      await tester.pumpWidget(view(layout, direction: TextDirection.rtl));
      await tester.pumpAndSettle();
      final drawn = find
          .byWidgetPredicate(
            (w) => w is CustomPaint && w.painter is ScorePainter,
          )
          .first;
      final painter = tester.widget<CustomPaint>(drawn).painter as ScorePainter;
      expect(painter.pixelRatio, tester.view.devicePixelRatio);
      expect(
        tester.getTopLeft(drawn) - painter.region.topLeft * painter.space,
        Offset(layout.endless ? 0 : (width - 60 * 12) / 2, 0),
      );
    }
  });

  // ---- Following -----------------------------------------------------------

  testWidgets('turns a column when its last system in sight begins', (
    tester,
  ) async {
    cursor.value = const ScoreCursor((measure: 0, at: 0));
    await tester.pumpWidget(view(column, space: 5));
    await tester.pumpAndSettle();
    expect(corner().dy, 0);
    final last = [
      for (var i = 0; i < column.systemCount; i++)
        if (at(column.systemExtent(i).bottomLeft).dy <= height) i,
    ].last;
    expect(last, greaterThan(0));
    ScoreCursor startOf(int system) =>
        ScoreCursor((measure: column.measuresOf(system).first.measure, at: 0));
    cursor.value = startOf(last - 1);
    await tester.pumpAndSettle();
    expect(corner().dy, 0);
    cursor.value = startOf(last);
    await tester.pumpAndSettle();
    expect(corner().dy, closeTo(column.systemRegion(last).top, 0.1));
  });

  testWidgets('leaves who reads a system higher than the view', (tester) async {
    await tester.pumpWidget(view(column, space: 40));
    await tester.drag(find.byType(ScoreView), const Offset(0, -500));
    await tester.pumpAndSettle();
    final before = corner();
    cursor.value = const ScoreCursor((measure: 0, at: 0));
    await tester.pumpAndSettle();
    expect(corner(), before);
    cursor.value = ScoreCursor((
      measure: column.measuresOf(1).first.measure,
      at: 0,
    ));
    await tester.pumpAndSettle();
    expect(corner().dy, closeTo(column.systemRegion(1).top, 0.1));
  });

  testWidgets('turns whole pages that fit', (tester) async {
    await tester.pumpWidget(view(pages, space: 5));
    final (:first, :end) = pages.systemsOf(1);
    expect(end - first, greaterThan(1));
    cursor.value = ScoreCursor((
      measure: pages.measuresOf(first).first.measure,
      at: 0,
    ));
    await tester.pumpAndSettle();
    expect(at(pages.pageRect(1).topLeft).dy, closeTo(0, 0.1));
  });

  testWidgets('goes across pages wider than the view', (tester) async {
    // At 60 a measure is wider itself.
    for (final space in [20.0, 60.0]) {
      cursor.value = const ScoreCursor((measure: 0, at: 0));
      await tester.pumpWidget(view(pages, space: space));
      await tester.pumpAndSettle();
      var turns = 0;
      for (var measure = 0; measure < score.measureCount; measure++) {
        final box = pages.measureBox(measure)?.box ?? Rect.zero;
        final isWide = box.width * space > width;
        for (var i = 0; i < 8; i++) {
          final time = (measure: measure, at: i / 8);
          final before = corner().dx;
          cursor.value = ScoreCursor(time);
          await tester.pumpAndSettle();
          if ((corner().dx - before).abs() > 1) {
            turns++;
            expect(i == 0 || isWide, isTrue, reason: '$time');
          }
          final x = at(Offset(pages.placeOf(time)?.x ?? -1, 0)).dx;
          expect(x, inInclusiveRange(0, width), reason: '$time');
          if (!isWide) {
            expect(at(box.topLeft).dx, greaterThan(-0.6), reason: '$time');
            expect(at(box.topRight).dx, lessThan(width + 0.6), reason: '$time');
          }
        }
      }
      expect(turns, greaterThan(4));
      // Back to the clefs with a system that begins.
      final head = pages.measuresOf(1).first;
      cursor.value = ScoreCursor((measure: head.measure, at: 0));
      await tester.pumpAndSettle();
      if (space == 20) expect(corner().dx, 0);
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('leaves the fingers their way while it goes across', (
    tester,
  ) async {
    Future<void> play(int measure, [double at = 0]) async {
      cursor.value = ScoreCursor((measure: measure, at: at));
      await tester.pump();
    }

    // To where a measure is reached across.
    await tester.pumpWidget(view(pages, space: 20));
    var next = 1;
    var left = 0.0;
    while (true) {
      await play(next - 1);
      await tester.pumpAndSettle();
      final before = corner();
      await play(next);
      await tester.pumpAndSettle();
      left = corner().dx;
      if (left > before.dx + 5 && corner().dy == before.dy) break;
      next++;
    }
    Future<void> begin() async {
      await play(next - 1);
      await tester.pumpAndSettle();
      expect(corner().dx, lessThan(left - 5));
      await play(next);
      await tester.pump(const Duration(milliseconds: 50));
      expect(corner().dx, lessThan(left - 1));
    }

    // A drag down has hold of it at once, and it arrives all the same.
    await begin();
    final top = corner().dy;
    final finger = await tester.startGesture(const Offset(400, 300));
    for (var i = 0; i < 10; i++) {
      await finger.moveBy(const Offset(0, -15));
      await tester.pump(const Duration(milliseconds: 16));
    }
    expect(corner().dy, greaterThan(top + 4));
    await finger.up();
    await tester.pumpAndSettle();
    expect(corner().dx, closeTo(left, 0.1));

    // One across takes it over.
    await begin();
    await tester.drag(find.byType(ScoreView), const Offset(400, 0));
    await tester.pumpAndSettle();
    expect(corner().dx, lessThan(left - 5));

    // A tap does not strand it.
    await begin();
    await tester.tapAt(const Offset(400, 300));
    await play(next, 0.1);
    await tester.pumpAndSettle();
    expect(corner().dx, closeTo(left, 0.1));

    // What goes somewhere at once does not forget it.
    await begin();
    controller.reveal((measure: 16, at: 0), animate: false);
    await tester.pump();
    final there = corner();
    expect(there.dy, greaterThan(top + 10));
    await tester.pumpAndSettle();
    expect(corner(), there);
  });

  testWidgets('leaves who scrolls away in a measure wider than the view', (
    tester,
  ) async {
    cursor.value = const ScoreCursor((measure: 9, at: 0.6));
    await tester.pumpWidget(view(pages, space: 60));
    await tester.pumpAndSettle();
    await tester.drag(find.byType(ScoreView), const Offset(600, 0));
    await tester.pumpAndSettle();
    final away = corner().dx;
    cursor.value = const ScoreCursor((measure: 9, at: 0.61));
    await tester.pumpAndSettle();
    expect(corner().dx, away);
    cursor.value = const ScoreCursor((measure: 10, at: 0));
    await tester.pumpAndSettle();
    final x = pages.placeOf((measure: 10, at: 0))?.x ?? -1;
    expect(at(Offset(x, 0)).dx, inInclusiveRange(0, width));
  });

  testWidgets('shows all of a measure that only just fits', (tester) async {
    final box = pages.measureBox(9)?.box ?? Rect.zero;
    cursor.value = const ScoreCursor((measure: 9, at: 0));
    await tester.pumpWidget(view(pages, space: width / (box.width + 0.3)));
    await tester.pumpAndSettle();
    expect(at(box.topLeft).dx, greaterThan(-0.1));
    expect(at(box.topRight).dx, lessThan(width + 0.1));
  });

  testWidgets('turns a row, to right of the signs it holds', (tester) async {
    await tester.pumpWidget(view(row));
    var turns = 0;
    double? last;
    for (var m = 0; m < 9; m++) {
      cursor.value = ScoreCursor((measure: m, at: 0));
      await tester.pumpAndSettle();
      final x = at(Offset(xOf((measure: m, at: 0)), 0)).dx;
      final held = HeldPainter.heldAt(row, corner().dx).width * 12;
      expect(x, inInclusiveRange(held, width * 0.8));
      if (last != null && corner().dx != last) {
        turns++;
        expect(held, greaterThan(0));
        expect(x, closeTo(held + 12, 0.5));
      }
      last = corner().dx;
    }
    expect(turns, greaterThan(1));
    // Back at once.
    cursor.value = const ScoreCursor((measure: 0, at: 0));
    await tester.pumpAndSettle();
    expect(at(Offset(xOf((measure: 0, at: 0)), 0)).dx, greaterThan(0));
  });

  testWidgets('lets a row flow past a line, but at its ends', (tester) async {
    await tester.pumpWidget(view(row, follow: ScoreFollow.line, lineAt: 0.2));
    cursor.value = ScoreCursor(there, x: xOf(there) + 1);
    await tester.pump();
    // In the same frame, and where it was said to be.
    expect(at(Offset(xOf(there) + 1, 0)).dx, closeTo(160, 0.1));
    await tester.pumpWidget(view(row, follow: ScoreFollow.line));
    cursor.value = const ScoreCursor((measure: 0, at: 0));
    await tester.pump();
    expect(corner().dx, 0);
    cursor.value = ScoreCursor((measure: score.measureCount - 1, at: 0.5));
    await tester.pump();
    expect(at(Offset(row.width + 1, 0)).dx, closeTo(width, 0.1));
  });

  testWidgets('leaves a stopped score alone until it is to show a time', (
    tester,
  ) async {
    for (final layout in [row, column]) {
      cursor.value = const ScoreCursor(there);
      await tester.pumpWidget(
        view(layout, space: 16, follow: ScoreFollow.none),
      );
      await tester.pumpAndSettle();
      expect(corner(), Offset.zero);
      controller.reveal(there);
      await tester.pumpAndSettle();
      final place = layout.placeOf(there);
      final staves = layout.systemStaves(place?.system ?? 0);
      final shown = at(Offset(place?.x ?? 0, staves.top));
      expect(shown.dx, inInclusiveRange(0, width));
      expect(shown.dy, inInclusiveRange(0, height));
      final before = corner();
      controller.reveal(there);
      await tester.pumpAndSettle();
      expect(corner(), before);
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('does not go with a cursor that is only put somewhere', (
    tester,
  ) async {
    Widget shown({required bool isPlaying}) =>
        view(row, follow: ScoreFollow.line, isPlaying: isPlaying);
    await tester.pumpWidget(shown(isPlaying: false));
    cursor.value = const ScoreCursor(there);
    await tester.pumpAndSettle();
    expect(corner(), Offset.zero);
    controller.reveal(there);
    await tester.pumpAndSettle();
    expect(at(Offset(xOf(there), 0)).dx, closeTo(width / 2, 0.1));

    await tester.drag(find.byType(ScoreView), const Offset(300, 0));
    await tester.pumpAndSettle();
    expect(at(Offset(xOf(there), 0)).dx, greaterThan(width / 2 + 100));
    await tester.pumpWidget(shown(isPlaying: true));
    await tester.pumpAndSettle();
    expect(at(Offset(xOf(there), 0)).dx, closeTo(width / 2, 0.1));
  });

  testWidgets('opens at the cursor, and goes back when it follows again', (
    tester,
  ) async {
    cursor.value = const ScoreCursor(there);
    await tester.pumpWidget(view(column));
    await tester.pumpAndSettle();
    final top = column.systemRegion(systemOf(there)).top;
    expect(corner().dy, closeTo(top, 0.1));
    await tester.pumpWidget(view(column, follow: ScoreFollow.none));
    await tester.drag(find.byType(ScoreView), const Offset(0, 5000));
    await tester.pumpAndSettle();
    expect(corner().dy, 0);
    await tester.pumpWidget(view(column));
    await tester.pumpAndSettle();
    expect(corner().dy, closeTo(top, 0.1));
  });

  testWidgets('does not scroll against a finger', (tester) async {
    for (final layout in [row, column]) {
      cursor.value = const ScoreCursor(there);
      await tester.pumpWidget(view(layout));
      await tester.pumpAndSettle();
      final before = corner();
      final finger = await tester.startGesture(const Offset(400, 300));
      final way = layout.endless ? const Offset(40, 0) : const Offset(0, 40);
      await finger.moveBy(way);
      await finger.moveBy(way);
      await tester.pump();
      final dragged = corner();
      expect(dragged, isNot(before));
      cursor.value = const ScoreCursor((measure: 14, at: 0.5));
      await tester.pump();
      await tester.pump(const Duration(milliseconds: 100));
      expect(corner(), dragged);
      await finger.up();
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('follows after a fling the layout has cut off', (tester) async {
    await tester.pumpWidget(view(column));
    await tester.fling(find.byType(ScoreView), const Offset(0, -200), 3000);
    await tester.pump(const Duration(milliseconds: 50));
    await tester.pumpWidget(view(row, follow: ScoreFollow.line));
    await tester.pump();
    cursor.value = const ScoreCursor(there);
    await tester.pump();
    expect(at(Offset(xOf(there), 0)).dx, closeTo(width / 2, 0.1));
  });

  // ---- To a place ----------------------------------------------------------

  Rect seen(Rect rect) =>
      Rect.fromPoints(at(rect.topLeft), at(rect.bottomRight));
  bool isIn(Rect outer, Rect rect) =>
      outer.inflate(0.6).contains(rect.topLeft) &&
      outer.inflate(0.6).contains(rect.bottomRight);

  testWidgets('shows a place, moving no further than it takes', (tester) async {
    const covered = EdgeInsets.only(bottom: 250, top: 40);
    for (final (layout, space) in [
      (column, 12.0),
      (column, 30.0),
      (pages, 20.0),
      (pages, 5.0),
      (row, 12.0),
      (row, 40.0),
    ]) {
      await tester.pumpWidget(view(layout, space: space));
      await tester.pumpAndSettle();
      for (final cover in [EdgeInsets.zero, covered]) {
        final free = cover.deflateRect(
          const Offset(0, 0) & const Size(width, height),
        );
        for (final note in [60, 20, 45, 46, 0]) {
          final box = layout.boxOf(note)?.box ?? Rect.zero;
          final before = seen(box);
          controller.revealRect(box, covered: cover);
          await tester.pumpAndSettle();
          final now = seen(box);
          final reason = 'note $note of ${layout.width} at $space, $cover';
          expect(isIn(free, now), isTrue, reason: '$reason: $now');
          // One in sight stays, but for the signs held over it.
          if (isIn(free, before) && !layout.endless) {
            expect(now, before, reason: reason);
          }
          if (layout.endless) {
            final left = corner().dx;
            final held = HeldPainter.heldAt(layout, left).width;
            expect(box.left, greaterThanOrEqualTo(left + held - 0.1));
          }
        }
      }
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('shows the start of a place too large for the view', (
    tester,
  ) async {
    await tester.pumpWidget(view(column, space: 12));
    final extent = column.systemExtent(2);
    final place = Rect.fromLTRB(0, extent.top, 10, extent.top + 100);
    controller.revealRect(place, animate: false);
    await tester.pump();
    expect(seen(place).top, closeTo(0, 0.6));
    // And stays where it fills the view.
    await tester.drag(find.byType(ScoreView), const Offset(0, -200));
    await tester.pumpAndSettle();
    final there = corner();
    controller.revealRect(place);
    await tester.pumpAndSettle();
    expect(corner(), there);
    // To the end of the score and no further.
    controller.revealRect(
      Rect.fromLTWH(0, column.height, 1, 1),
      covered: const EdgeInsets.only(bottom: 300),
      animate: false,
    );
    await tester.pump();
    expect(at(Offset(0, column.height)).dy, closeTo(height, 0.1));
  });

  testWidgets('leaves one finger to the host', (tester) async {
    double? asked;
    for (final layout in [column, row, pages]) {
      await tester.pumpWidget(
        view(layout, fingerScrolls: false, onZoom: (space) => asked = space),
      );
      final start = corner();
      for (final by in const [Offset(0, -300), Offset(-300, 0)]) {
        await tester.fling(find.byType(ScoreView), by, 2000);
        await tester.pumpAndSettle();
        expect(corner(), start);
      }
      // Two have it, and so has a wheel.
      final way = layout.endless
          ? const Offset(-100, 0)
          : const Offset(0, -100);
      final a = await tester.startGesture(const Offset(300, 300));
      final b = await tester.startGesture(const Offset(500, 300), pointer: 7);
      await a.moveBy(way);
      await b.moveBy(way);
      await tester.pump();
      final moved = corner();
      expect((moved - start).distance, greaterThan(5));
      await b.moveBy(const Offset(100, 0));
      await a.up();
      await b.up();
      await tester.pumpAndSettle();
      expect(asked, isNotNull);
      final there = corner();
      final wheel = TestPointer(9, PointerDeviceKind.mouse)
        ..hover(const Offset(400, 300));
      await tester.sendEventToBinding(wheel.scroll(way * -2));
      await tester.pumpAndSettle();
      expect((corner() - there).distance, greaterThan(5));
      asked = null;
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('takes one finger from the score and gives it back', (
    tester,
  ) async {
    for (final layout in [column, row, pages]) {
      final way = layout.endless
          ? const Offset(-200, 0)
          : const Offset(0, -200);
      Future<void> show({required bool fingerScrolls}) async {
        await tester.pumpWidget(view(layout, fingerScrolls: fingerScrolls));
        await tester.pump();
      }

      cursor.value = const ScoreCursor((measure: 0, at: 0));
      await show(fingerScrolls: true);
      await tester.drag(find.byType(ScoreView), way);
      await tester.pumpAndSettle();
      final there = corner();
      expect(there.distance, greaterThan(5));
      // In the middle of a drag.
      final finger = await tester.startGesture(const Offset(400, 300));
      await finger.moveBy(way / 10);
      await finger.moveBy(way / 10);
      await tester.pump();
      final dragged = corner();
      await show(fingerScrolls: false);
      expect(corner(), dragged);
      await finger.up();
      await tester.pumpAndSettle();
      final here = corner();
      await tester.drag(find.byType(ScoreView), way);
      await tester.pumpAndSettle();
      expect(corner(), here);
      // It follows again.
      cursor.value = ScoreCursor((measure: score.measureCount - 1, at: 0));
      await tester.pumpAndSettle();
      expect(corner(), isNot(here));
      cursor.value = null;
      final end = corner();
      await show(fingerScrolls: true);
      expect(corner(), end);
      await tester.drag(find.byType(ScoreView), way * -1);
      await tester.pumpAndSettle();
      expect((corner() - end).distance, greaterThan(5));
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('lifts the last note over a keyboard with padding there', (
    tester,
  ) async {
    const keyboard = EdgeInsets.only(bottom: 400);
    for (final (layout, space) in [(column, 12.0), (row, 8.0), (pages, 10.0)]) {
      await tester.pumpWidget(view(layout, space: space, padding: keyboard));
      final box = layout.boxOf(score.noteCount - 1)?.box ?? Rect.zero;
      controller.revealRect(box);
      await tester.pumpAndSettle();
      final now = seen(box);
      expect(now.bottom, lessThanOrEqualTo(height - 400 + 0.6));
      expect(now.top, greaterThanOrEqualTo(-0.6));
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('leaves a mouse wheel its way for a while', (tester) async {
    cursor.value = const ScoreCursor(there);
    await tester.pumpWidget(view(row, follow: ScoreFollow.line));
    await tester.pumpAndSettle();
    final wheel = TestPointer(1, PointerDeviceKind.mouse);
    wheel.hover(const Offset(400, 300));
    await tester.sendEventToBinding(wheel.scroll(const Offset(-300, 0)));
    await tester.pump();
    cursor.value = const ScoreCursor((measure: 9, at: 0.01));
    await tester.pump();
    expect(at(Offset(xOf(there), 0)).dx, closeTo(width / 2 + 300, 0.1));
    await tester.pump(const Duration(seconds: 1));
    const next = (measure: 9, at: 0.25);
    cursor.value = const ScoreCursor(next);
    await tester.pump();
    expect(at(Offset(xOf(next), 0)).dx, closeTo(width / 2, 0.1));
  });

  testWidgets('goes back with the next measure to who has scrolled away', (
    tester,
  ) async {
    for (final layout in [column, pages]) {
      final system = layout.placeOf(there)?.system ?? 0;
      final measures = layout.measuresOf(system);
      expect(measures.length, greaterThan(1));
      cursor.value = ScoreCursor((measure: measures[0].measure, at: 0));
      await tester.pumpWidget(view(layout));
      await tester.pumpAndSettle();
      final before = corner();
      await tester.drag(find.byType(ScoreView), const Offset(0, 9000));
      await tester.pumpAndSettle();
      expect(corner().dy, 0);
      cursor.value = ScoreCursor((measure: measures[0].measure, at: 0.5));
      await tester.pumpAndSettle();
      expect(corner().dy, 0);
      cursor.value = ScoreCursor((measure: measures[1].measure, at: 0));
      await tester.pumpAndSettle();
      expect(corner().dy, closeTo(before.dy, 0.1));
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('goes back to a measure shown before it plays', (tester) async {
    await tester.pumpWidget(view(column));
    controller.reveal(there);
    await tester.pumpAndSettle();
    final shown = corner();
    await tester.drag(find.byType(ScoreView), const Offset(0, 9000));
    await tester.pumpAndSettle();
    expect(corner().dy, 0);
    cursor.value = const ScoreCursor(there);
    await tester.pumpAndSettle();
    expect(corner().dy, closeTo(shown.dy, 0.1));
    expect(shown.dy, greaterThan(0));
  });

  testWidgets('shows a system under a title that fills the view', (
    tester,
  ) async {
    for (final layout in [column, pages]) {
      final system = layout.systemExtent(0);
      expect(system.top, greaterThan(3));
      // One that fits, and one that is higher than the view by itself.
      for (final space in [360 / (system.height + 1), 400 / system.top]) {
        await tester.pumpWidget(
          view(layout, space: space, size: const Size(width, 360)),
        );
        cursor.value = const ScoreCursor((measure: 0, at: 0));
        await tester.pumpAndSettle();
        if (system.height * space < 360) {
          expect(at(system.bottomLeft).dy, lessThan(360.1));
        }
        expect(at(system.topLeft).dy, inInclusiveRange(-0.1, 180));
        await tester.pumpWidget(const SizedBox());
        cursor.value = null;
      }
    }
  });

  // Of two staves, whose signs differ in width and change in measure 10.
  final changing = ScoreLayout(
    Score.parse(utf8.encode(_changing(-7, 0, -5, 2))),
    measureText: texts.measure,
  );

  testWidgets('has no place under the signs it holds', (tester) async {
    for (final size in const [Size(width, 400), Size(400, 700)]) {
      for (var m = 8; m < 13; m++) {
        for (var beat = 0; beat < 32; beat++) {
          final ScoreTime time = (measure: m, at: beat / 32);
          cursor.value = const ScoreCursor((measure: 0, at: 0));
          await tester.pumpWidget(view(changing, size: size));
          await tester.pumpAndSettle();
          cursor.value = ScoreCursor(time);
          await tester.pumpAndSettle();
          final x = changing.placeOf(time)?.x ?? -1;
          expect(
            x - corner().dx,
            greaterThanOrEqualTo(
              HeldPainter.heldAt(changing, corner().dx).width,
            ),
            reason: '$time in $size',
          );
          await tester.pumpWidget(const SizedBox());
        }
      }
    }
  });

  test('holds a strip as wide as what is in it', () {
    final f = changing.held.floats;
    const fields = ScoreLayout.heldFields;
    for (var left = 0.0; left < changing.width; left += 0.25) {
      final (:items, width: strip) = HeldPainter.heldAt(changing, left);
      expect(strip, items.fold(0.0, (most, i) => max(most, f[i * fields + 4])));
    }
  });

  testWidgets('passes nothing over where the signs change', (tester) async {
    // In one staff before the last note of a measure, in the other after it.
    // So where the next one begins one holds much, and a little to the left the
    // other does.
    final changing = ScoreLayout(
      Score.parse(
        utf8.encode(
          _changing(-7, -7, -5, 2).replaceFirstMapped(
            RegExp(
              '(<note>(?:(?!<note>).)*</note></measure>)'
              '(?=<measure number="11">)',
            ),
            (m) =>
                '<attributes><clef><sign>F</sign></clef></attributes>'
                '${m[1]}',
          ),
        ),
      ),
      measureText: texts.measure,
    );
    // From anywhere before it, with the edge near it.
    final change = changing.measureBox(10)?.box.left ?? 0;
    for (var end = change - 8; end < change + 12; end += 0.5) {
      const space = 12.0, wide = 45.0;
      await tester.pumpWidget(
        view(
          changing,
          follow: ScoreFollow.none,
          size: const Size(wide * space, height),
        ),
      );
      final scrollable = tester
          .stateList<ScrollableState>(find.byType(Scrollable))
          .firstWhere((s) => s.position.maxScrollExtent > 1000);
      scrollable.position.jumpTo((end - wide) * space);
      await tester.pump();
      controller.turnScreen(1);
      await tester.pumpAndSettle();
      final left = corner().dx;
      expect(
        left + HeldPainter.heldAt(changing, left).width,
        lessThanOrEqualTo(end + 0.1),
        reason: 'from $end',
      );
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('keeps its place under a key that stores it', (tester) async {
    Widget stored(ScoreLayout layout) => PageStorage(
      bucket: bucket,
      child: KeyedSubtree(
        key: const PageStorageKey('score'),
        child: view(layout, follow: ScoreFollow.none),
      ),
    );
    final tops = <double>[];
    for (final wrap in [(ScoreLayout l) => view(l), stored]) {
      await tester.pumpWidget(wrap(row));
      await tester.drag(find.byType(ScoreView), const Offset(-2000, 0));
      await tester.pumpAndSettle();
      await tester.pumpWidget(wrap(column));
      await tester.pumpAndSettle();
      tops.add(corner().dy);
      await tester.pumpWidget(const SizedBox());
    }
    expect(tops[1], closeTo(tops[0], 0.1));
  });

  testWidgets('leaves a drag when the score is laid out the other way', (
    tester,
  ) async {
    for (final (from, to) in [(row, column), (column, row)]) {
      await tester.pumpWidget(view(from));
      final way = from.endless ? const Offset(-60, 0) : const Offset(0, -60);
      final finger = await tester.startGesture(const Offset(400, 300));
      for (var i = 0; i < 10; i++) {
        await finger.moveBy(way);
        await tester.pump();
      }
      final measure = from
          .timeAt(controller.toScore(const Offset(400, 300)) ?? Offset.zero)
          ?.measure;
      await tester.pumpWidget(view(to));
      await tester.pump();
      expect(
        to
            .timeAt(controller.toScore(const Offset(400, 300)) ?? Offset.zero)
            ?.measure,
        isNotNull,
      );
      expect(measure, isNotNull);
      await finger.up();
      final before = corner();
      await tester.drag(
        find.byType(ScoreView),
        to.endless ? const Offset(-50, 0) : const Offset(0, -50),
      );
      await tester.pumpAndSettle();
      expect(corner(), isNot(before));
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('shows a time without moving where it is in sight', (
    tester,
  ) async {
    await tester.pumpWidget(view(row, follow: ScoreFollow.none));
    ScoreTime? near;
    for (var m = 0; m < score.measureCount; m++) {
      for (final beat in [0.0, 0.25, 0.5]) {
        final ScoreTime time = (measure: m, at: beat);
        final x = at(Offset(xOf(time), 0)).dx;
        if (x > width * 0.85 && x < width - 20) near = time;
      }
    }
    expect(near, isNotNull);
    if (near == null) return;
    controller.reveal(near);
    await tester.pumpAndSettle();
    expect(corner().dx, 0);
    // Nor does a sliver of it count.
    final x = xOf(near);
    await tester.pumpWidget(
      view(row, follow: ScoreFollow.none, size: Size(x * 12 + 2, height)),
    );
    controller.reveal(near);
    await tester.pumpAndSettle();
    expect(corner().dx, greaterThan(0));
    await tester.pumpWidget(const SizedBox());
    // With one that plays there it is time to turn.
    await tester.pumpWidget(view(row));
    cursor.value = ScoreCursor(near);
    await tester.pumpAndSettle();
    expect(corner().dx, greaterThan(0));
  });

  testWidgets('ends a turn where it was to go when things change on the way', (
    tester,
  ) async {
    const half = Duration(milliseconds: 100);
    // A cursor stays in sight.
    cursor.value = const ScoreCursor((measure: 0, at: 0));
    await tester.pumpWidget(view(row, space: 8));
    await tester.pumpAndSettle();
    cursor.value = const ScoreCursor(there);
    await tester.pump();
    await tester.pump(half);
    await tester.pumpWidget(
      view(row, space: 20, size: const Size(height, width)),
    );
    await tester.pumpAndSettle();
    expect(at(Offset(xOf(there), 0)).dx, inInclusiveRange(0, height));

    // And what was turned to.
    cursor.value = null;
    await tester.pumpWidget(const SizedBox());
    for (final size in const [Size(width, height), Size(width, 500)]) {
      await tester.pumpWidget(view(column));
      controller.turnScreen(1);
      await tester.pumpAndSettle();
      final middle = controller.toScore(const Offset(400, 300));
      await tester.pumpWidget(const SizedBox());
      await tester.pumpWidget(view(column));
      controller.turnScreen(1);
      await tester.pump();
      await tester.pump(half);
      await tester.pumpWidget(view(column, space: 13, size: size));
      await tester.pumpAndSettle();
      expect(
        controller.toScore(size.center(Offset.zero))?.dy,
        closeTo(middle?.dy ?? -1, 0.1),
      );
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('keeps the padding above a system', (tester) async {
    await tester.pumpWidget(
      view(column, padding: const EdgeInsets.only(top: 100)),
    );
    cursor.value = const ScoreCursor((measure: 0, at: 0));
    await tester.pumpAndSettle();
    expect(at(Offset.zero).dy, 100);
    cursor.value = const ScoreCursor(there);
    await tester.pumpAndSettle();
    expect(
      at(column.systemRegion(systemOf(there)).topLeft).dy,
      closeTo(100, 0.1),
    );
  });

  // ---- Screen by screen ----------------------------------------------------

  testWidgets('goes screen by screen without passing anything over', (
    tester,
  ) async {
    for (final layout in [row, column, pages]) {
      await tester.pumpWidget(view(layout, space: 5));
      double end() => layout.endless
          ? controller.toScore(const Offset(width, 0))?.dx ?? 0
          : controller.toScore(const Offset(0, height))?.dy ?? 0;
      double start() => layout.endless
          ? corner().dx + HeldPainter.heldAt(layout, corner().dx).width
          : corner().dy;
      var turns = 0;
      for (; turns < 50; turns++) {
        final was = corner(), wasEnd = end();
        controller.turnScreen(1);
        await tester.pumpAndSettle();
        if (corner() == was) break;
        expect(start(), lessThanOrEqualTo(wasEnd + 0.1));
        // At once, with pages that fit.
        if (layout.pageCount > 0) {
          expect(corner().dy, closeTo(was.dy + 120, 0.1));
        }
        // Where something begins, but at the end.
        if (end() > (layout.endless ? layout.width : layout.height) - 0.5) {
          continue;
        }
        final stops = layout.endless
            ? [for (final m in layout.measuresOf(0)) m.x - 1]
            : layout.pageCount > 0
            ? [
                for (var i = 0; i < layout.pageCount; i++)
                  layout.pageRect(i).top,
              ]
            : [
                for (var i = 0; i < layout.systemCount; i++)
                  layout.systemRegion(i).top,
              ];
        expect(stops, contains(closeTo(start(), 0.1)));
      }
      expect(turns, inInclusiveRange(2, 49));
      for (var i = 0; i < 50; i++) {
        final was = corner(), wasStart = start();
        controller.turnScreen(-1);
        await tester.pumpAndSettle();
        if (corner() == was) break;
        expect(end(), greaterThanOrEqualTo(wasStart - 0.1));
      }
      expect(layout.endless ? corner().dx : corner().dy, 0);
      await tester.pumpWidget(const SizedBox());
    }
  });

  // ---- Keeping the place ---------------------------------------------------

  testWidgets('keeps the music in the middle there', (tester) async {
    final narrow = ScoreLayout(score, width: 40, measureText: texts.measure);
    for (final (from, to) in [
      (row, row),
      (column, column),
      (column, narrow),
      (pages, narrow),
      (row, column),
      (column, row),
    ]) {
      await tester.pumpWidget(view(from));
      await tester.drag(
        find.byType(ScoreView),
        from.endless ? const Offset(-2000, 0) : const Offset(0, -2000),
      );
      await tester.pumpAndSettle();
      const middle = Offset(400, 300);
      final note =
          from.noteAt(
            controller.toScore(middle) ?? Offset.infinite,
            reach: 30,
          ) ??
          -1;
      final before = at(centreOf(from, note));
      await tester.pumpWidget(view(to, space: 16));
      await tester.pump();
      final after = at(centreOf(to, note));
      // That is not in the middle itself, and things are larger. Along the
      // way that is scrolled.
      if (to.endless) {
        expect(after.dx, closeTo(before.dx, 60));
      } else {
        expect(after.dy, closeTo(before.dy, 100));
      }
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('keeps the start and the end when it is turned round', (
    tester,
  ) async {
    await tester.pumpWidget(view(row));
    await tester.pumpWidget(view(row, size: const Size(height, width)));
    await tester.pump();
    expect(corner().dx, 0);
    await tester.drag(find.byType(ScoreView), const Offset(-9000, 0));
    await tester.pumpAndSettle();
    await tester.pumpWidget(view(row, space: 20));
    await tester.pump();
    expect(at(Offset(row.width + 1, 0)).dx, closeTo(width, 0.1));
  });

  test('fits a height', () {
    final space = ScoreView.fitHeight(
      row,
      height,
      padding: const EdgeInsets.all(10),
    );
    expect(row.height * space, closeTo(580, 0.01));
  });

  testWidgets('shows a score without parts, and the whole one again', (
    tester,
  ) async {
    for (final wide in [0.0, 60.0]) {
      final none = ScoreLayout(
        score,
        width: wide,
        parts: List.filled(4, false),
        measureText: texts.measure,
      );
      for (final high in [height, 0.0]) {
        final space = ScoreView.fitHeight(none, high);
        expect(space, inExclusiveRange(0, double.infinity));
        final whole = wide == 0 ? row : column;
        await tester.pumpWidget(view(whole));
        await tester.pumpWidget(view(none, space: space));
        await tester.pump();
        await tester.pumpWidget(view(whole));
        await tester.pumpAndSettle();
        expect(corner().isFinite, isTrue);
      }
      await tester.pumpWidget(const SizedBox());
    }
  });

  // ---- Pinching ------------------------------------------------------------

  testWidgets('zooms around the fingers', (tester) async {
    for (final layout in [row, pages]) {
      var space = 9.0;
      Widget host() => StatefulBuilder(
        builder: (context, setState) => view(
          layout,
          space: space,
          onZoom: (to) => setState(() => space = to),
        ),
      );
      await tester.pumpWidget(host());
      await tester.drag(
        find.byType(ScoreView),
        layout.endless ? const Offset(-700, 0) : const Offset(0, -400),
      );
      await tester.pumpAndSettle();
      const middle = Offset(400, 300);
      final under = controller.toScore(middle);
      expect(under, isNotNull);
      if (under == null) return;
      final a = await tester.startGesture(middle - const Offset(50, 0));
      final b = await tester.startGesture(
        middle + const Offset(50, 0),
        pointer: 7,
      );
      await a.moveBy(const Offset(-50, 0));
      await b.moveBy(const Offset(50, 0));
      await tester.pump();
      // Seen already, and not laid out for it yet.
      expect(space, 9);
      expect((at(under) - middle).distance, lessThan(1));
      expect(
        at(under + const Offset(1, 0)).dx - at(under).dx,
        closeTo(18, 0.1),
      );
      await a.up();
      await tester.pump();
      expect(space, closeTo(18, 0.1));
      expect((at(under) - middle).distance, lessThan(1));
      await b.up();
      await tester.pumpAndSettle();
      expect((at(under) - middle).distance, lessThan(1));

      // Smaller, which shows more than there was room for.
      final c = await tester.startGesture(middle - const Offset(150, 0));
      final d = await tester.startGesture(
        middle + const Offset(150, 0),
        pointer: 9,
      );
      await c.moveBy(const Offset(100, 0));
      await d.moveBy(const Offset(-100, 0));
      await tester.pump();
      expect(
        controller.toScore(const Offset(width, 0))!.dx - corner().dx,
        closeTo(width / 6, 1),
      );
      await c.up();
      await d.up();
      await tester.pumpAndSettle();
      expect(space, closeTo(6, 0.1));
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('takes no pinch for a tap', (tester) async {
    for (final layout in [row, column, pages]) {
      var told = 0;
      await tester.pumpWidget(
        view(
          layout,
          onTap: (_) => told++,
          onLongPress: (_) => told++,
          onZoom: (_) {},
        ),
      );
      Future<TestGesture> finger(double x, int pointer) =>
          tester.startGesture(Offset(x, 300), pointer: pointer);
      // One of them does not move.
      var a = await finger(300, 11);
      var b = await finger(500, 12);
      await b.moveBy(const Offset(60, 0));
      await tester.pump(const Duration(seconds: 1));
      await b.up();
      await a.up();
      // Nor do both.
      a = await finger(300, 13);
      b = await finger(500, 14);
      await a.up();
      await b.up();
      await tester.pumpAndSettle();
      expect(told, 0);
      await tester.tapAt(const Offset(300, 300));
      expect(told, 1);
      await tester.longPressAt(const Offset(300, 300));
      expect(told, 2);
      await tester.pumpAndSettle();
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('ends a turn when a pinch begins', (tester) async {
    await tester.pumpWidget(view(row, onZoom: (_) {}));
    controller.turnScreen(1);
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 100));
    const middle = Offset(400, 300);
    final under = controller.toScore(middle);
    // On a trackpad, which does not hold what scrolls.
    final pad = TestPointer(1, PointerDeviceKind.trackpad);
    await tester.sendEventToBinding(pad.panZoomStart(middle));
    await tester.sendEventToBinding(pad.panZoomUpdate(middle, scale: 1.1));
    for (var i = 0; i < 3; i++) {
      await tester.pump(const Duration(milliseconds: 40));
      expect(controller.toScore(middle)?.dx, closeTo(under?.dx ?? -1, 0.1));
    }
    await tester.sendEventToBinding(pad.panZoomEnd());
    await tester.pumpAndSettle();
    expect(controller.toScore(middle)?.dx, closeTo(under?.dx ?? -1, 0.1));
  });

  testWidgets('forgets where two fingers were', (tester) async {
    await tester.pumpWidget(view(column, onZoom: (_) {}));
    final a = await tester.startGesture(const Offset(300, 300));
    final b = await tester.startGesture(const Offset(500, 300), pointer: 7);
    await a.up();
    await b.up();
    await tester.pumpAndSettle();
    await tester.drag(find.byType(ScoreView), const Offset(0, -500));
    await tester.pumpAndSettle();
    const middle = Offset(400, 300);
    final before = controller.toScore(middle);
    await tester.pumpWidget(view(column, space: 13, onZoom: (_) {}));
    await tester.pumpAndSettle();
    expect(controller.toScore(middle)?.dy, closeTo(before?.dy ?? -1, 0.1));
  });

  testWidgets('goes on down after a tap, though it also goes across', (
    tester,
  ) async {
    Future<Offset> turned({required bool tap}) async {
      cursor.value = const ScoreCursor((measure: 9, at: 0));
      await tester.pumpWidget(view(pages, space: 20));
      await tester.pumpAndSettle();
      cursor.value = const ScoreCursor((measure: 10, at: 0));
      await tester.pump();
      await tester.pump(const Duration(milliseconds: 60));
      if (tap) await tester.tapAt(const Offset(400, 300));
      cursor.value = const ScoreCursor((measure: 10, at: 0.1));
      await tester.pumpAndSettle();
      final to = corner();
      await tester.pumpWidget(const SizedBox());
      return to;
    }

    final to = await turned(tap: false);
    expect((await turned(tap: true)).dy, closeTo(to.dy, 0.1));
  });

  testWidgets('stops a turn that has only just begun', (tester) async {
    for (final layout in [column, row]) {
      // With whole systems in sight.
      await tester.pumpWidget(view(layout, space: 6));
      controller
        ..turnScreen(1)
        ..reveal((measure: 0, at: 0), animate: false);
      await tester.pumpAndSettle();
      expect(layout.endless ? corner().dx : corner().dy, 0);
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('leaves a wheel its way across a turn', (tester) async {
    cursor.value = const ScoreCursor((measure: 9, at: 0));
    await tester.pumpWidget(view(pages, space: 20));
    await tester.pumpAndSettle();
    cursor.value = const ScoreCursor((measure: 10, at: 0));
    await tester.pump();
    await tester.pump(const Duration(milliseconds: 60));
    final mouse = TestPointer(9, PointerDeviceKind.mouse)
      ..hover(const Offset(400, 300));
    await tester.sendEventToBinding(mouse.scroll(const Offset(100, 0)));
    await tester.pump();
    final x = corner().dx;
    expect(x, greaterThan(1));
    await tester.pump(const Duration(milliseconds: 500));
    expect(corner().dx, x);
    await tester.pump(const Duration(seconds: 1));
  });

  testWidgets('goes back to the very start of a row', (tester) async {
    await tester.pumpWidget(view(row));
    await tester.drag(find.byType(ScoreView), const Offset(-400, 0));
    await tester.pumpAndSettle();
    controller.turnScreen(-1);
    await tester.pumpAndSettle();
    expect(corner().dx, 0);
  });

  testWidgets('takes its own size where there is no end of room', (
    tester,
  ) async {
    for (final axis in Axis.values) {
      await tester.pumpWidget(
        Directionality(
          textDirection: TextDirection.ltr,
          child: ListView(
            scrollDirection: axis,
            children: [ScoreView(layout: column, texts: texts, space: 5)],
          ),
        ),
      );
      expect(tester.takeException(), isNull);
      final size = tester.getSize(find.byType(ScoreView));
      expect(
        axis == Axis.vertical ? size.height : size.width,
        closeTo((axis == Axis.vertical ? column.height : column.width) * 5, 1),
      );
    }
  });

  testWidgets('paints what it is put to', (tester) async {
    final shown = GlobalKey();
    Future<void> check() async {
      final now = await picture(tester, shown);
      void repaint(RenderObject object) {
        object
          ..markNeedsPaint()
          ..visitChildren(repaint);
      }

      final root = shown.currentContext?.findRenderObject();
      if (root != null) repaint(root);
      await tester.pump();
      expect(listEquals(now, await picture(tester, shown)), isTrue);
    }

    Widget framed(ScoreLayout layout) => RepaintBoundary(
      key: shown,
      child: view(layout, space: 20, onZoom: (_) {}),
    );

    // Another layout of the same size.
    await tester.pumpWidget(framed(pages));
    await tester.drag(find.byType(ScoreView), const Offset(-100, 0));
    await tester.pumpAndSettle();
    await tester.pumpWidget(
      framed(
        ScoreLayout(
          score.transposed(semitones: 6),
          page: paper,
          measureText: texts.measure,
        ),
      ),
    );
    await tester.pumpAndSettle();
    await check();

    // Two fingers that stay as far apart.
    for (final layout in [pages, row]) {
      await tester.pumpWidget(framed(layout));
      await tester.pumpAndSettle();
      final a = await tester.startGesture(const Offset(300, 300));
      final b = await tester.startGesture(const Offset(500, 300), pointer: 7);
      await tester.pump();
      const by = Offset(-60, -50);
      await a.moveBy(by);
      await b.moveBy(by);
      await tester.pump();
      await check();
      await a.up();
      await b.up();
      await tester.pumpAndSettle();
    }
  });

  testWidgets('goes on zooming when a third finger is lifted', (tester) async {
    double? asked;
    await tester.pumpWidget(view(column, onZoom: (space) => asked = space));
    final a = await tester.startGesture(const Offset(300, 300));
    final b = await tester.startGesture(const Offset(500, 300), pointer: 7);
    final c = await tester.startGesture(const Offset(400, 500), pointer: 8);
    await b.moveBy(const Offset(50, 0));
    await c.up();
    await tester.pump();
    expect(asked, isNull);
    final under = controller.toScore(const Offset(425, 300));
    await a.moveBy(const Offset(-125, 0));
    await b.moveBy(const Offset(125, 0));
    await tester.pump();
    final now = controller.toScore(const Offset(425, 300));
    expect(now?.dy, closeTo(under?.dy ?? -1, 0.1));
    await a.up();
    await b.up();
    await tester.pumpAndSettle();
    // From 250 apart to 500.
    expect(asked, closeTo(24, 1e-6));
  });

  testWidgets('leaves the music under the fingers whatever comes', (
    tester,
  ) async {
    const middle = Offset(400, 300);
    for (final (from, to) in [(column, row), (column, pages), (row, column)]) {
      await tester.pumpWidget(view(from, onZoom: (_) {}));
      await tester.drag(
        find.byType(ScoreView),
        from.endless ? const Offset(-1500, 0) : const Offset(0, -1200),
      );
      await tester.pumpAndSettle();
      final a = await tester.startGesture(const Offset(300, 300));
      final b = await tester.startGesture(const Offset(500, 300), pointer: 7);
      await a.moveBy(const Offset(-20, 0));
      await b.moveBy(const Offset(20, 0));
      await tester.pump();
      final under = controller.toScore(middle);
      final measure = from.timeAt(under ?? Offset.zero)?.measure;
      controller.turnScreen(1);
      controller.reveal((measure: score.measureCount - 1, at: 0));
      await tester.pump();
      await tester.pump(const Duration(milliseconds: 100));
      expect(controller.toScore(middle), under);
      await tester.pumpWidget(view(to, onZoom: (_) {}));
      await tester.pump();
      int? now() =>
          to.timeAt(controller.toScore(middle) ?? Offset.zero)?.measure;
      expect(now(), measure);
      await a.up();
      await b.up();
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('does not zoom without a host for it', (tester) async {
    await tester.pumpWidget(view(row));
    final a = await tester.startGesture(const Offset(300, 300));
    final b = await tester.startGesture(const Offset(500, 300), pointer: 7);
    await a.moveBy(const Offset(-100, 0));
    await tester.pump();
    expect(at(const Offset(10, 0)).dx - at(Offset.zero).dx, closeTo(120, 0.1));
    await a.up();
    await b.up();
  });

  // ---- What is drawn with it -----------------------------------------------

  testWidgets('tells when things have moved', (tester) async {
    var told = 0;
    controller.addListener(() => told++);
    await tester.pumpWidget(view(row));
    // There from the first on.
    expect(told, greaterThan(0));
    controller.dispose();
    controller = ScoreViewController()..addListener(() => told++);
    told = 0;
    await tester.pumpWidget(view(row));
    expect(told, greaterThan(0));
    told = 0;
    await tester.drag(find.byType(ScoreView), const Offset(-100, 0));
    await tester.pumpAndSettle();
    expect(told, greaterThan(0));
    told = 0;
    await tester.pumpWidget(view(row, space: 14));
    await tester.pump();
    expect(told, greaterThan(0));
  });

  testWidgets('paints layers under and over the score', (tester) async {
    final order = <String>[];
    await tester.pumpWidget(
      view(
        column,
        layers: [
          _Logged(order, 'over', below: false),
          _Logged(order, 'under', below: true),
          const BandsLayer([Rect.fromLTWH(0, 0, 5, 5)], Color(0xFFFF0000)),
        ],
      ),
    );
    expect(order.first, 'under');
    expect(order, contains('over'));
    final painters = tester
        .widgetList<CustomPaint>(find.byType(CustomPaint))
        .map((w) => w.painter.runtimeType)
        .where((type) => type != Null)
        .take(4);
    expect(painters, [
      LayersPainter,
      ScorePainter,
      CursorPainter,
      LayersPainter,
    ]);
  });

  testWidgets('keeps its picture while it is pinched', (tester) async {
    for (final layout in [row, column]) {
      final order = <String>[];
      final layers = [_Logged(order, 'over')];
      await tester.pumpWidget(
        view(
          layout,
          space: 6,
          layers: layers,
          holdSigns: false,
          onZoom: (_) {},
        ),
      );
      final a = await tester.startGesture(const Offset(350, 300));
      final b = await tester.startGesture(const Offset(450, 300), pointer: 7);
      await tester.pump();
      ScorePainter painter() => tester
          .widgetList<CustomPaint>(find.byType(CustomPaint))
          .map((w) => w.painter)
          .whereType<ScorePainter>()
          .first;
      final before = painter();
      order.clear();
      // In, so that no other piece comes into sight.
      for (var i = 0; i < 10; i++) {
        await a.moveBy(const Offset(-10, 0));
        await b.moveBy(const Offset(10, 0));
        await tester.pump();
      }
      expect(order, isEmpty);
      expect(painter().shouldRepaint(before), isFalse);
      await a.up();
      await b.up();
      await tester.pumpWidget(const SizedBox());
    }
  });

  // A mark over the highest note, or beside the last measure.
  testWidgets('paints layers over the edge of the score, not of a page', (
    tester,
  ) async {
    const red = Color(0xFFFF0000);
    const all = BandsLayer([Rect.fromLTRB(-999, -999, 9999, 9999)], red);
    final shown = GlobalKey();
    Future<bool Function(double x, double y)> show(
      ScoreLayout layout, {
      double space = 12,
      bool toEnd = false,
    }) async {
      await tester.pumpWidget(
        RepaintBoundary(
          key: shown,
          child: view(
            layout,
            space: space,
            layers: [all],
            holdSigns: false,
            padding: const EdgeInsets.fromLTRB(20, 30, 40, 50),
          ),
        ),
      );
      if (toEnd) {
        controller.revealRect(
          Offset(layout.width, layout.height) & Size.zero,
          animate: false,
        );
      }
      await tester.pumpAndSettle();
      final pixels = await picture(tester, shown);
      return (double x, double y) {
        final i = (y.toInt() * width.toInt() + x.toInt()) * 4;
        return pixels[i] == 255 && pixels[i + 1] == 0;
      };
    }

    const right = width - 2, bottom = height - 2;
    var isRed = await show(row);
    expect(
      [isRed(1, 1), isRed(400, 1), isRed(400, bottom)],
      [true, true, true],
    );
    isRed = await show(row, toEnd: true);
    expect([isRed(right, 1), isRed(right, bottom)], [true, true]);
    // Shorter than the view, and longer.
    for (final space in [1.0, 12.0]) {
      isRed = await show(column, space: space);
      expect([isRed(1, 1), isRed(right, 1), isRed(1, 300)], [true, true, true]);
      isRed = await show(column, space: space, toEnd: true);
      expect([isRed(1, bottom), isRed(right, bottom)], [true, true]);
    }
    await tester.pumpWidget(const SizedBox());
    isRed = await show(pages, space: 10);
    expect(
      [isRed(400, 1), isRed(400, 40), isRed(50, 40)],
      [false, true, false],
    );
  });

  test('marks a time in each shape', () {
    const time = (measure: 1, at: 0.0);
    final place = column.placeOf(time)!;
    final staves = column.systemStaves(place.system);
    final box = column.measureBox(1)!.box;
    List<Rect> marks(ScoreCursorShape shape, {double? x}) {
      final canvas = _Rects();
      CursorPainter(
        layout: column,
        cursor: AlwaysStoppedAnimation(ScoreCursor(time, x: x)),
        shape: shape,
        color: const Color(0x80FF0000),
        space: 10,
        region: Offset.zero & Size(column.width, column.height),
      ).paint(canvas, Size.zero);
      return canvas.rects;
    }

    final line = marks(ScoreCursorShape.line).single;
    expect(line.left, closeTo(place.x * 10, 1e-6));
    expect(line.width, closeTo(12, 1e-6));
    expect(line.top, lessThan(staves.top * 10));
    final thin = marks(ScoreCursorShape.hairline, x: 20).single;
    expect(thin.width, closeTo(2, 1e-6));
    expect(thin.center.dx, closeTo(206, 1e-6));
    // Filled, and around.
    final measure = marks(ScoreCursorShape.measure);
    expect(measure, hasLength(2));
    expect(measure.first.left, closeTo(box.left * 10, 1e-6));
    expect(measure.first.right, closeTo(box.right * 10, 1e-6));
  });

  test('holds the signs that are out of sight', () {
    List<int> at(double left) => HeldPainter.heldAt(row, left).items;
    expect(at(0), isEmpty);
    expect(at(-1), isEmpty);
    final left = row.systemStaves(0).left;
    expect(at(left), isEmpty);
    // Not while a part of them is still seen.
    final f = row.held.floats;
    final ends = [
      for (var i = 0; i < f.length; i += ScoreLayout.heldFields) f[i + 3],
    ];
    expect(at(ends.reduce(min) - 0.1), isEmpty);
    expect(at(ends.reduce(max) + 0.1), hasLength(4));
    expect(at(row.width), hasLength(4));
    expect(
      HeldPainter.heldAt(row, ends.reduce(max) + 1).width,
      inInclusiveRange(3, 10),
    );
    expect(HeldPainter.heldAt(column, 20).items, isEmpty);
  });

  test('holds the signs on a staff that breaks off', () {
    final xml = _changing(-7, 0, -5, 2);
    for (final score in [
      xml,
      xml.replaceAll(
        '<measure number="6">',
        '<measure number="6"><print><measure-layout><measure-distance>80'
            '</measure-distance></measure-layout></print>',
      ),
    ]) {
      final layout = ScoreLayout(
        Score.parse(utf8.encode(score)),
        measureText: texts.measure,
      );
      final painter = HeldPainter(
        layout: layout,
        texts: texts,
        space: 10,
        leftEdge: () => 30,
      );
      expect(
        (Canvas canvas) => painter.paint(canvas, const Size(400, 400)),
        paintsExactlyCountTimes(#drawLine, 10),
      );
    }
  });

  test('paints the layers over the signs it holds', () {
    final order = <String>[];
    final painter = HeldPainter(
      layout: row,
      texts: texts,
      space: 10,
      leftEdge: () => 30,
      layers: [
        _Logged(order, 'over', below: false),
        _Logged(order, 'under', below: true),
      ],
    );
    final recorder = ui.PictureRecorder();
    painter.paint(Canvas(recorder), const Size(400, 400));
    recorder.endRecording().dispose();
    final strips = HeldPainter.heldAt(row, 30).items.length;
    expect(strips, greaterThan(0));
    expect(order, [
      for (var i = 0; i < strips; i++) 'under',
      for (var i = 0; i < strips; i++) 'over',
    ]);
  });

  testWidgets('colours notes without painting the score again', (tester) async {
    const red = Color(0xFFFF0000);
    final colors = ValueNotifier(const <int, Color>{});
    addTearDown(colors.dispose);
    final shown = GlobalKey();
    // How many pixels are redder than they are anything else, by note.
    Future<Map<int, int>> redIn(ScoreLayout layout) async {
      final data = await picture(tester, shown);
      final out = <int, int>{};
      for (var note = 0; note < 4; note++) {
        final box = layout.boxOf(note)?.box ?? Rect.zero;
        final area = Rect.fromPoints(at(box.topLeft), at(box.bottomRight));
        for (var y = area.top.ceil(); y < area.bottom; y++) {
          for (var x = area.left.ceil(); x < area.right; x++) {
            final i = 4 * (y * width.toInt() + x);
            if (data[i] > data[i + 1] + 60) out[note] = (out[note] ?? 0) + 1;
          }
        }
      }
      return out;
    }

    for (final layout in [column, row, pages]) {
      colors.value = const {};
      await tester.pumpWidget(
        RepaintBoundary(
          key: shown,
          child: view(layout, space: 6, colors: colors),
        ),
      );
      expect(await redIn(layout), isEmpty);
      final boundary = tester.renderObject<RenderRepaintBoundary>(
        find
            .ancestor(
              of: find.byWidgetPredicate(
                (w) => w is CustomPaint && w.painter is ScorePainter,
              ),
              matching: find.byType(RepaintBoundary),
            )
            .first,
      );
      int paints() =>
          boundary.debugSymmetricPaintCount +
          boundary.debugAsymmetricPaintCount;
      final before = paints();
      colors.value = const {1: red, 100000: red};
      await tester.pump();
      expect((await redIn(layout)).keys, [1]);
      // Halfway back to black, and there.
      colors.value = {1: red.withValues(alpha: 0.5), 2: red};
      await tester.pump();
      expect((await redIn(layout)).keys, [1, 2]);
      colors.value = {1: red.withValues(alpha: 0)};
      await tester.pump();
      expect(await redIn(layout), isEmpty);
      expect(paints(), before);
      await tester.pumpWidget(const SizedBox());
    }
  });

  testWidgets('fades to the colour below, and only where the score is drawn', (
    tester,
  ) async {
    Future<Set<int>> inks(
      Map<int, Color> colors, {
      Set<int> selected = const {},
      Rect? region,
      double above = 0,
    }) async {
      final recorder = ui.PictureRecorder();
      paintScore(
        Canvas(recorder)..translate(0, above),
        layout: column,
        texts: texts,
        space: 6,
        region: region ?? column.systemRegion(0),
        selected: selected,
        colors: colors,
      );
      final image = recorder.endRecording().toImageSync(360, 400);
      final data = await tester.runAsync(image.toByteData);
      return {
        for (var i = 0; i < (data?.lengthInBytes ?? 0); i += 4)
          if ((data?.getUint8(i + 3) ?? 0) == 255) data?.getUint32(i) ?? 0,
      };
    }

    const red = Color(0xFFFF0000);
    expect(
      await inks({0: red.withValues(alpha: 0.001)}, selected: {0}),
      await inks(const {}, selected: {0}),
    );
    // As in the middle of a head, but for what rounding does.
    final faint = red.withValues(alpha: 1 / 16);
    final nearly = Color.alphaBlend(faint, texts.theme.selected).toARGB32();
    expect(
      (await inks({0: faint}, selected: {0})).any(
        (ink) => [8, 16, 24].every(
          (shift) =>
              ((ink >> shift & 0xFF) - (nearly >> (shift - 8) & 0xFF)).abs() <
              3,
        ),
      ),
      isTrue,
    );
    expect(await inks(const {0: red}), contains(0xFF0000FF));
    // Those of the systems before are not over it.
    final last = column.systemRegion(column.systemCount - 1);
    final early = {
      for (var i = 0; i < score.noteCount; i++)
        if ((column.boxOf(i)?.system ?? 0) < column.systemCount - 2) i: red,
    };
    expect(early, isNotEmpty);
    expect(
      await inks(early, region: last, above: 300),
      isNot(contains(0xFF0000FF)),
    );
  });

  testWidgets('paints a head over the lines of its chord', (tester) async {
    String note(String step, int octave, [String chord = '']) =>
        '<note>$chord<pitch><step>$step</step><octave>$octave</octave></pitch>'
        '<duration>1</duration><type>quarter</type></note>';
    final layout = ScoreLayout(
      Score.parse(
        utf8.encode(
          '<score-partwise><part-list><score-part id="P"><part-name/>'
          '</score-part></part-list><part id="P"><measure number="1">'
          '<attributes><divisions>1</divisions></attributes>'
          '${note('C', 6)}${note('A', 5, '<chord/>')}'
          '</measure></part></score-partwise>',
        ),
      ),
      measureText: texts.measure,
    );
    const blue = Color(0xFF0000FF);
    final recorder = ui.PictureRecorder();
    paintScore(
      Canvas(recorder)..translate(0, 100),
      layout: layout,
      texts: texts,
      space: 10,
      region: layout.systemRegion(0),
      colors: const {0: Color(0xFFFF0000), 1: blue},
    );
    final image = recorder.endRecording().toImageSync(400, 300);
    final data = await tester.runAsync(image.toByteData);
    // A head is a square on its line here, as there is no font. That of the
    // second note goes over a ledger line, all of which the first one has.
    final head = centreOf(layout, 0) * 10 + const Offset(0, 100);
    final pixel = (head.dy.round() * 400 + head.dx.round()) * 4;
    expect(data?.getUint32(pixel), 0x0000FFFF);
  });

  test('knows the items of each note', () {
    for (final layout in [column, row, pages]) {
      final index = layout.itemsByNote;
      for (final (items, fields, at, of) in [
        (layout.lines, ScoreLayout.lineFields, 0, index.lines),
        (layout.beams, ScoreLayout.beamFields, 0, index.beams),
        (layout.curves, ScoreLayout.curveFields, 0, index.curves),
        (layout.glyphs, ScoreLayout.glyphFields, 1, index.glyphs),
        (layout.texts, ScoreLayout.textFields, 0, index.texts),
      ]) {
        final all = <int, List<int>>{};
        for (var i = 0; i * fields < items.ints.length; i++) {
          all.putIfAbsent(items.ints[i * fields + at], () => []).add(i);
        }
        for (var note = 0; note < score.noteCount; note++) {
          expect(of.of(note), all[note] ?? isEmpty);
        }
        expect(of.of(-1), isEmpty);
        expect(of.of(score.noteCount + 5), isEmpty);
      }
    }
  });

  testWidgets('draws onto any canvas', (tester) async {
    Future<int> inkOf(Rect region, {ScoreCursor? cursor}) async {
      final recorder = ui.PictureRecorder();
      paintScore(
        Canvas(recorder),
        layout: pages,
        texts: texts,
        space: 4,
        region: region,
        layers: [
          if (cursor != null)
            BandsLayer(
              pages.partBands(0),
              const Color(0xFF00FF00),
              below: true,
            ),
        ],
        cursor: cursor,
      );
      final picture = recorder.endRecording();
      final image = await picture.toImage(
        (region.width * 4).ceil(),
        (region.height * 4).ceil(),
      );
      final data = await image.toByteData();
      var ink = 0;
      for (var i = 3; i < (data?.lengthInBytes ?? 0); i += 4) {
        if ((data?.getUint8(i) ?? 0) > 0) ink++;
      }
      return ink;
    }

    await tester.runAsync(() async {
      final second = pages.pageRect(1);
      final plain = await inkOf(second);
      expect(plain, greaterThan(500));
      final time = pages.measuresOf(pages.systemsOf(1).first).first.measure;
      expect(
        await inkOf(second, cursor: ScoreCursor((measure: time, at: 0))),
        greaterThan(plain + 1000),
      );
      expect(await inkOf(second.translate(0, 10000)), 0);
    });
  });

  testWidgets('draws the same from a sheet of its signs and texts', (
    tester,
  ) async {
    await loadMusicFont();
    final made = <ui.Image>[], disposed = <ui.Image>[];
    ui.Image.onCreate = made.add;
    ui.Image.onDispose = disposed.add;
    addTearDown(() => ui.Image.onCreate = ui.Image.onDispose = null);
    final texts = ScoreTexts(const ScoreTheme());
    // As large as the screen of a phone, in pixels.
    const width = 1080, height = 1200, ratio = 3.0;
    ui.Picture draw(
      double space, {
      required bool sheet,
      bool coloured = false,
    }) {
      final recorder = ui.PictureRecorder();
      final region = column.systemRegion(0);
      // In the middle: a note, or the clef, which is the largest sign.
      final (:ints, :floats) = column.glyphs;
      final clef = ints.indexOf(0xE050);
      final middle = coloured
          ? centreOf(column, 0)
          : Offset(floats[clef + 2] + 1, floats[clef + 3]);
      final first = (middle - region.topLeft) * space;
      final canvas = Canvas(recorder)
        ..scale(ratio)
        ..translate(180 - first.dx, 200 - first.dy);
      final painter = coloured
          ? ColorsPainter(
              layout: column,
              texts: texts,
              space: space,
              region: region,
              first: 0,
              end: 1,
              pixelRatio: sheet ? ratio : null,
              colors: const AlwaysStoppedAnimation({
                0: Color(0xFFFF0000),
                1: Color(0x8000FF00),
              }),
            )
          : ScorePainter(
              layout: column,
              texts: texts,
              space: space,
              region: region,
              first: 0,
              end: 1,
              pixelRatio: sheet ? ratio : null,
              selected: const {2},
            );
      painter.paint(canvas, Size.infinite);
      return recorder.endRecording();
    }

    Future<Uint8List> pixels(ui.Picture picture) async {
      final image = picture.toImageSync(width, height);
      final data = await tester.runAsync(image.toByteData);
      image.dispose();
      return data!.buffer.asUint8List();
    }

    // The last is too large for some of the signs, though not for all.
    for (final space in [6.0, 20.0, 100.0]) {
      for (final coloured in [false, true]) {
        final apart = await pixels(
          draw(space, sheet: false, coloured: coloured),
        );
        made.clear();
        final picture = draw(space, sheet: true, coloured: coloured);
        // One for a size, whoever draws first.
        expect(made, hasLength(coloured ? 0 : 1));
        final together = await pixels(picture);
        var ink = 0, off = 0;
        for (var i = 0; i < apart.length; i++) {
          ink += apart[i];
          off += (apart[i] - together[i]).abs();
        }
        expect(ink, greaterThan(100000), reason: '$space');
        // Smooth edges are not where they were to a fraction of a pixel, which
        // is more of a few small notes than of all.
        expect(
          off / ink,
          lessThan(coloured ? 0.1 : 0.05),
          reason: '$space $coloured',
        );
      }
    }
    made.clear();
    disposed.clear();
    draw(20, sheet: true);
    expect(made, isEmpty);
    draw(6, sheet: true);
    // That of 100 goes, which was drawn from the longest ago.
    expect(made, hasLength(1));
    expect(disposed, hasLength(1));
    draw(20, sheet: true);
    expect(made, hasLength(1));
    texts.dispose();
    expect(disposed, hasLength(3));
  });

  testWidgets('draws from one sheet until a layout needs more', (tester) async {
    final made = <ui.Image>[];
    ui.Image.onCreate = made.add;
    addTearDown(() => ui.Image.onCreate = null);
    final texts = ScoreTexts(const ScoreTheme());
    addTearDown(texts.dispose);

    /// The images that are made to draw a note of [pitch] sung to [word].
    int imagesFor(String pitch, String word) {
      final layout = ScoreLayout(
        Score.parse(
          utf8.encode(
            '<score-partwise><part-list><score-part id="P"><part-name/>'
            '</score-part></part-list><part id="P"><measure number="1">'
            '<attributes><divisions>1</divisions></attributes>'
            '<note><pitch>$pitch</pitch><duration>4</duration>'
            '<type>whole</type><lyric><text>$word</text></lyric></note>'
            '</measure></part></score-partwise>',
          ),
        ),
      );
      made.clear();
      final recorder = ui.PictureRecorder();
      ScorePainter(
        layout: layout,
        texts: texts,
        space: 10,
        region: layout.systemRegion(0),
        first: 0,
        end: 1,
        pixelRatio: 2,
      ).paint(Canvas(recorder), Size.infinite);
      recorder.endRecording().dispose();
      return made.length;
    }

    const c = '<step>C</step><octave>5</octave>';
    expect(imagesFor(c, 'la'), 1);
    expect(imagesFor('<step>D</step><octave>5</octave>', 'la'), 0);
    expect(imagesFor(c, 'lo'), 1);
    const sharp = '<step>C</step><alter>1</alter><octave>5</octave>';
    expect(imagesFor(sharp, 'la'), 1);
  });

  testWidgets('draws texts with colours of their own by themselves', (
    tester,
  ) async {
    Future<({Set<int> all, int? head})> inks(TextStyle style) async {
      final texts = ScoreTexts(ScoreTheme(text: style));
      final layout = ScoreLayout(
        Score.parse(
          utf8.encode(
            '<score-partwise><part-list><score-part id="P"><part-name/>'
            '</score-part></part-list><part id="P"><measure number="1">'
            '<attributes><divisions>1</divisions></attributes>'
            '<note><rest/><duration>4</duration><lyric><text>la</text>'
            '</lyric></note><note><pitch><step>C</step><octave>5</octave>'
            '</pitch><duration>1</duration><type>quarter</type><lyric><text>la</text></lyric>'
            '</note></measure></part></score-partwise>',
          ),
        ),
        measureText: texts.measure,
      );
      expect(layout.texts.ints, isNotEmpty);
      final region = layout.systemRegion(0);
      final recorder = ui.PictureRecorder();
      ScorePainter(
        layout: layout,
        texts: texts,
        space: 10,
        region: region,
        first: 0,
        end: 1,
        pixelRatio: 1,
      ).paint(Canvas(recorder)..translate(0, 100), Size.infinite);
      final image = recorder.endRecording().toImageSync(600, 500);
      final data = await tester.runAsync(image.toByteData);
      final head = (centreOf(layout, 1) - region.topLeft) * 10;
      final pixel = (head.dy.round() + 100) * 600 + head.dx.round();
      return (
        all: {
          for (var i = 0; i < (data?.lengthInBytes ?? 0); i += 4)
            data?.getUint32(i) ?? 0,
        },
        head: data?.getUint32(4 * pixel),
      );
    }

    const red = Color(0xFFFF0000);
    expect((await inks(const TextStyle())).all, isNot(contains(0xFF0000FF)));
    for (final style in [
      // Letters are boxes here, and hide what is behind them.
      const TextStyle(backgroundColor: red, letterSpacing: 5),
      TextStyle(foreground: Paint()..color = red),
      TextStyle(background: Paint()..color = red, letterSpacing: 5),
      const TextStyle(
        shadows: [Shadow(color: red, offset: Offset(3, 3))],
      ),
      const TextStyle(
        decoration: TextDecoration.underline,
        decorationColor: red,
        decorationThickness: 5,
      ),
    ]) {
      expect((await inks(style)).all, contains(0xFF0000FF), reason: '$style');
    }
    // It hides a head it lies on, which is drawn before it.
    expect((await inks(const TextStyle())).head, 0x000000FF);
    const tall = TextStyle(backgroundColor: red, height: 9);
    expect((await inks(tall)).head, 0xFF0000FF);
  });

  testWidgets('has the other texts on its sheet beside one that is too large', (
    tester,
  ) async {
    final made = <ui.Image>[];
    ui.Image.onCreate = made.add;
    addTearDown(() => ui.Image.onCreate = null);
    void draw(String title, {double ratio = 3, double size = 4}) {
      final layout = ScoreLayout(
        Score.parse(
          utf8.encode(
            '<score-partwise><movement-title>$title</movement-title>'
            '<part-list><score-part id="P"><part-name/></score-part>'
            '</part-list><part id="P"><measure number="1">'
            '<attributes><divisions>1</divisions></attributes>'
            '${[for (var i = 0; i < 80; i++) '<note><pitch><step>C</step>'
                  '<octave>5</octave></pitch><duration>1</duration>'
                  '<type>quarter</type><lyric><text>word$i</text></lyric>'
                  '</note>'].join()}'
            '</measure></part></score-partwise>',
          ),
        ),
        titleSize: size,
        measureText: texts.measure,
      );
      ScorePainter(
        layout: layout,
        texts: texts,
        space: 8,
        region: layout.systemRegion(0),
        first: 0,
        end: 1,
        pixelRatio: ratio,
      ).paint(Canvas(ui.PictureRecorder()), Size.infinite);
    }

    draw('A');
    draw('A' * 200);
    expect(made, hasLength(2));
    expect(made.first.height, greaterThan(500));
    expect(made.last.height, closeTo(made.first.height, 150));
    // Not quite as tall as all of the image, but more than is left of it.
    draw('A', ratio: 4.2, size: 40);
    expect(made.last.height, greaterThan(500));
    made.removeLast();
    // Nothing at all fits.
    draw('A', ratio: 1000);
    expect(made, hasLength(2));
  });

  testWidgets('keeps no image that is made out of sight', (tester) async {
    double? ratio() => tester
        .widgetList<CustomPaint>(find.byType(CustomPaint))
        .map((w) => w.painter)
        .whereType<ScorePainter>()
        .first
        .pixelRatio;
    void go(AppLifecycleState state) =>
        tester.binding.handleAppLifecycleStateChanged(state);
    await tester.pumpWidget(view(row));
    expect(ratio(), isNotNull);
    go(AppLifecycleState.inactive);
    go(AppLifecycleState.hidden);
    await tester.pumpWidget(view(column));
    // No frame comes by itself then.
    tester.binding.scheduleForcedFrame();
    await tester.pump();
    expect(ratio(), isNull);
    go(AppLifecycleState.inactive);
    go(AppLifecycleState.resumed);
    await tester.pump();
    expect(ratio(), isNotNull);
  });

  testWidgets('draws the frets of a tablature on its strings', (tester) async {
    // Without it the signs are boxes, which cover the strings.
    await loadMusicFont();
    final score = Score.parse(
      File('../tests/fixtures/tab.musicxml').readAsBytesSync(),
    );
    final tab = ScoreLayout(score, width: 70, measureText: texts.measure);
    const scale = 40;
    final recorder = ui.PictureRecorder();
    paintScore(
      Canvas(recorder),
      layout: tab,
      texts: texts,
      space: scale.toDouble(),
      region: Rect.fromLTWH(0, 0, tab.width, tab.height),
    );
    final picture = recorder.endRecording();
    await tester.runAsync(() async {
      final width = (tab.width * scale).ceil();
      final image = await picture.toImage(width, (tab.height * scale).ceil());
      final data = await image.toByteData();
      bool isInked(double x, double y) {
        final pixel = (y * scale).round() * width + (x * scale).round();
        return (data?.getUint8(4 * pixel + 3) ?? 0) > 0;
      }

      final (:ints, :floats) = tab.texts;
      var frets = 0;
      for (var i = 0; i < ints.length; i += ScoreLayout.textFields) {
        final text = tab.textOf(i ~/ ScoreLayout.textFields);
        if (ScoreTextStyle.values[ints[i + 1]] != ScoreTextStyle.fret ||
            int.tryParse(text) == null) {
          continue;
        }
        frets++;
        // The font of tests fills the box of a character. The string leaves
        // a gap around it, but a slide may start on one side.
        final x = floats[i + 4];
        final end = x + floats[i + 6];
        final y = floats[i + 5] - 0.36 * floats[i + 7];
        expect(isInked((x + end) / 2, y), isTrue, reason: '$text at $x, $y');
        expect(
          isInked(x - 0.08, y) && isInked(end + 0.08, y),
          isFalse,
          reason: 'beside $text at $x',
        );
      }
      expect(frets, greaterThan(40));
    });
  });

  testWidgets('a piece of a row has all that is in it', (tester) async {
    await tester.runAsync(loadMusicFont);
    const space = 6.0, wide = 30.0;
    final pixels = (row.height * space).ceil();
    Future<Uint8List> draw(double from, double to) async {
      final recorder = ui.PictureRecorder();
      final bounds = Rect.fromLTRB(from, 0, to, row.height);
      ScorePainter(
        layout: row,
        texts: texts,
        space: space,
        region: bounds,
        first: 0,
        end: 1,
      ).paint(Canvas(recorder), bounds.size * space);
      final picture = recorder.endRecording();
      final image = await picture.toImage(
        ((to - from) * space).round(),
        pixels,
      );
      return (await image.toByteData())!.buffer.asUint8List();
    }

    await tester.runAsync(() async {
      final count = row.width ~/ wide;
      final all = await draw(0, count * wide);
      final line = (count * wide * space).round() * 4;
      final part = (wide * space).round() * 4;
      for (var i = 0; i < count; i++) {
        final piece = await draw(i * wide, (i + 1) * wide);
        final same = Uint8List(piece.length);
        for (var y = 0; y < pixels; y++) {
          same.setRange(y * part, (y + 1) * part, all, y * line + i * part);
        }
        // Edges are not smoothed quite the same.
        final off = [
          for (var k = 0; k < same.length; k++) (same[k] - piece[k]).abs(),
        ];
        expect(off.reduce(max), lessThan(100), reason: 'piece $i');
      }
    });
  });
}

/// Two parts of 16 measures, whose keys change in measure 10.
String _changing(int one, int two, int other, int another) {
  const note =
      '<note><pitch><step>B</step><octave>4</octave></pitch>'
      '<duration>1</duration><type>eighth</type></note>';
  String key(int fifths) => '<key><fifths>$fifths</fifths></key>';
  String part(String id, int from, int to) => [
    '<part id="$id">',
    for (var m = 0; m < 16; m++)
      '<measure number="${m + 1}">'
          '${m == 0
              ? '<attributes><divisions>2</divisions>${key(from)}<clef>'
                    '<sign>G</sign><line>2</line></clef></attributes>'
              : m == 10
              ? '<attributes>${key(to)}</attributes>'
              : ''}'
          '${note * 8}</measure>',
    '</part>',
  ].join();
  return '<score-partwise><part-list>'
      '<score-part id="P1"><part-name>A</part-name></score-part>'
      '<score-part id="P2"><part-name>B</part-name></score-part></part-list>'
      '${part('P1', one, two)}${part('P2', other, another)}</score-partwise>';
}

class _Logged extends ScoreLayer {
  const _Logged(this.log, this.name, {super.below});

  final List<String> log;
  final String name;

  @override
  void paint(Canvas canvas, ScoreLayout layout, Rect region) => log.add(name);
}

/// Keeps the rectangles that are drawn.
class _Rects extends Fake implements Canvas {
  final rects = <Rect>[];

  @override
  void drawRect(Rect rect, Paint paint) => rects.add(rect);

  @override
  void drawRRect(RRect rrect, Paint paint) => rects.add(rrect.outerRect);
}
