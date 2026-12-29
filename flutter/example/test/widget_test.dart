import 'dart:convert';

import 'package:archive/archive.dart';
import 'package:flutter/services.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:ismel_example/files.dart';
import 'package:ismel_example/main.dart';
import 'package:material_ui/material_ui.dart';
import 'package:ismel_flutter/ismel_flutter.dart';

void main() {
  testWidgets('selects, edits and undoes', (tester) async {
    await tester.pumpWidget(const ExampleApp());
    await tester.runAsync(
      () => Future<void>.delayed(const Duration(milliseconds: 100)),
    );
    await tester.pumpAndSettle();
    ScoreView view() => tester.widget(find.byType(ScoreView));
    expect(view().layout.systemCount, greaterThan(0));

    await tester.sendKeyEvent(LogicalKeyboardKey.arrowRight);
    await tester.pumpAndSettle();
    expect(view().selected, {0});
    expect(find.textContaining('C4'), findsOneWidget);

    await tester.tap(find.byTooltip('Up a semitone'));
    await tester.pumpAndSettle();
    expect(find.textContaining('C♯4'), findsOneWidget);
    await tester.sendKeyEvent(LogicalKeyboardKey.delete);
    await tester.pumpAndSettle();
    expect(find.textContaining('Rest'), findsOneWidget);
    await tester.tap(find.byTooltip('Undo'));
    await tester.tap(find.byTooltip('Undo'));
    await tester.pumpAndSettle();
    expect(find.textContaining('C4'), findsOneWidget);

    // Undoing brings back the selection too, as the numbers of the notes move.
    await tester.tap(find.byTooltip('Add a third above'));
    await tester.pumpAndSettle();
    expect(view().selected, {1});
    await tester.tap(find.byTooltip('Undo'));
    await tester.pumpAndSettle();
    expect(view().selected, {0});

    // An edit and a step before the next frame.
    await tester.sendKeyEvent(LogicalKeyboardKey.arrowUp);
    await tester.sendKeyEvent(LogicalKeyboardKey.arrowRight);
    await tester.pumpAndSettle();
    expect(view().selected, {1});

    // From the selected note on.
    ScoreTime? cursor() => view().cursor?.value?.time;
    await tester.tap(find.byTooltip('Move the cursor'));
    await tester.pump();
    final start = cursor()?.at ?? -1;
    await tester.pump(const Duration(milliseconds: 100));
    expect(cursor()?.at, greaterThan(start));
    await tester.tap(find.byTooltip('Stop'));
    await tester.pump();
    final stopped = cursor();
    await tester.pump(const Duration(milliseconds: 100));
    expect(cursor(), stopped);
    await tester.pumpAndSettle();

    // A hidden note cannot stay selected.
    await tester.tap(find.byTooltip('Parts'));
    await tester.pumpAndSettle();
    await tester.tap(find.widgetWithText(CheckedPopupMenuItem<int>, 'Soprano'));
    await tester.pumpAndSettle();
    expect(view().selected, isEmpty);

    Future<void> choose(String what) async {
      await tester.tap(find.byTooltip('View'));
      await tester.pumpAndSettle();
      await tester.tap(find.text(what), warnIfMissed: false);
      await tester.pumpAndSettle();
    }

    await choose('Pages');
    expect(view().layout.pageCount, greaterThan(0));
    await choose('One endless system');
    expect(view().layout.systemCount, 1);

    // The first name picks out its staves, and a loop goes under the notes.
    final head = Offset(1, view().layout.stavesOf(0).first.y + 2);
    final at = view().controller?.toView(head) ?? Offset.zero;
    await tester.tapAt(tester.getTopLeft(find.byType(ScoreView)) + at);
    await tester.pumpAndSettle();
    await choose('Loop four measures');
    expect(view().layers, hasLength(2));

    // Along a line, round and round.
    await choose('Line in the middle');
    await tester.tap(find.byTooltip('Move the cursor'));
    await tester.pump();
    var furthest = -1, wentBack = false;
    for (var i = 0; i < 110; i++) {
      await tester.pump(const Duration(milliseconds: 100));
      expect(view().cursor?.value?.x, isNotNull);
      final measure = cursor()?.measure ?? -1;
      if (measure > furthest) furthest = measure;
      if (measure < furthest) wentBack = true;
    }
    expect(furthest, 3);
    expect(wentBack, isTrue);
    await tester.tap(find.byTooltip('Stop'));
    await tester.pumpAndSettle();
  });

  test('takes the score out of an .mxl', () {
    ArchiveFile file(String name, String text) =>
        ArchiveFile.bytes(name, utf8.encode(text));
    final zip = ZipEncoder().encodeBytes(
      Archive()
        ..add(
          file(
            'META-INF/container.xml',
            '<container><rootfiles>'
                "<rootfile full-path = 'a&amp;b.xml'/>"
                '</rootfiles></container>',
          ),
        )
        ..add(file('a&b.xml', '<score-partwise/>')),
    );
    expect(utf8.decode(musicXmlOf(zip)), '<score-partwise/>');
    expect(musicXmlOf(Uint8List.fromList([60, 97])), [60, 97]);
  });
}
