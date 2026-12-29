import 'dart:io';

import 'package:flutter_test/flutter_test.dart';
import 'package:ismel_flutter/ismel_flutter.dart';

/// The bindings are written by hand. Here they are read beside the header.
void main() {
  String read(String path) => File(path)
      .readAsStringSync()
      .replaceAll(RegExp(r'/\*.*?\*/', dotAll: true), '')
      .replaceAll(RegExp('^ *//.*', multiLine: true), '');
  final header = read('../include/ismel/c_api.h');
  final bindings = read('lib/src/bindings.dart');

  String kindOf(String type) => switch (type.replaceAll('const ', '').trim()) {
    'float' => 'Float',
    'double' => 'Double',
    'int32_t' => 'Int32',
    'int64_t' => 'Int64',
    'uint32_t' => 'Uint32',
    'void' => 'Void',
    'ismel_measure_text' || 'ismel_lyric_text' => 'Pointer',
    final t when t.contains('*') => 'Pointer',
    final t => fail('What is $t?'),
  };

  final structs = {
    for (final m in RegExp(
      r'typedef struct \{(.*?)\} (\w+);',
      dotAll: true,
    ).allMatches(header))
      '${m[2]}': [
        for (final field in '${m[1]}'.split(';').map((f) => f.trim()))
          if (RegExp(
                r'^(.*?[ *])(\w+(?:, \w+)*)$',
                dotAll: true,
              ).firstMatch(field)
              case final f?)
            for (final name in '${f[2]}'.split(', '))
              '${kindOf('${f[1]}')} $name',
      ],
  };

  test('structs have the fields of the header', () {
    final bound = {
      for (final m in RegExp(
        r'final class (\w+) extends Struct \{(.*?)\n\}',
        dotAll: true,
      ).allMatches(bindings))
        '${m[1]}': [
          for (final f in RegExp(
            r'(?:@(\w+)\(\)\s+)?external ([\w<>]+) (\w+);',
          ).allMatches('${m[2]}'))
            '${f[1] ?? 'Pointer'} ${f[3]}',
        ],
    };
    expect(bound, hasLength(4));
    bound.forEach(
      (name, fields) => expect(fields, structs[name], reason: name),
    );
  });

  test('items have their numbers where layout.dart reads them', () {
    final layout = read('lib/src/layout.dart');
    int countIn(String name) => int.parse(
      '${RegExp('static const _?${name}Fields = (\\d+);').firstMatch(layout)?[1]}',
    );
    for (final (name, struct, fields) in const [
      ('glyph', 'ismel_glyph', 'code note x y scale'),
      ('line', 'ismel_line', 'note x1 y1 x2 y2 width dash'),
      ('beam', 'ismel_beam', 'note x1 y1 x2 y2 height'),
      (
        'curve',
        'ismel_curve',
        'note x1 y1 x2 y2 x3 y3 x4 y4 end_width middle_width',
      ),
      ('text', 'ismel_text', 'note style start length x y width size lyric'),
      ('note', 'ismel_note_box', 'note system x y width height'),
      (
        'system',
        'ismel_system_box',
        'x y width height top bottom first_staff first_measure first_glyph '
            'first_line first_beam first_curve first_text first_note',
      ),
      ('staff', 'ismel_staff_box', 'part staff y height'),
      ('measure', 'ismel_measure_box', 'measure x width'),
      ('page', 'ismel_page_box', 'first_system y'),
      ('held', 'ismel_held_signs', 'staff first_glyph from to width'),
    ]) {
      final written = structs[struct]!.map((f) => f.split(' ').last);
      expect(written.join(' '), fields, reason: name);
      expect(countIn(name), written.length, reason: name);
    }
  });

  group('enums have the values of the header:', () {
    String camel(String constant) => constant
        .replaceFirst('ISMEL_', '')
        .toLowerCase()
        .replaceAllMapped(RegExp(r'_(\w)'), (m) => m[1]!.toUpperCase());

    test('text styles', () {
      final all = [
        for (final m in RegExp(
          r'enum \{(.*?)\};',
          dotAll: true,
        ).allMatches(header))
          if (m[1]!.contains('ISMEL_TITLE'))
            for (final c in RegExp(r'ISMEL_\w+').allMatches(m[1]!))
              camel(c[0]!),
      ];
      expect(all, ScoreTextStyle.values.map((v) => v.name));
    });

    test('edit errors', () {
      final all = {
        for (final m in RegExp(r'(ISMEL_\w+) = (\d+),').allMatches(header))
          camel(m[1]!): int.parse(m[2]!),
      };
      expect(all.remove('ok'), 0);
      expect(all.remove('failed'), isNotNull);
      expect(all, {
        for (final e in EditError.values)
          if (e != EditError.failed) e.name: e.index + 1,
      });
    });

    test('articulations', () {
      final bits = RegExp(
        r'enum Articulation : unsigned \{(.*?)\}',
        dotAll: true,
      ).firstMatch(read('../include/ismel/playback.h'))![1]!;
      final all = {
        for (final m in RegExp(r'(\w+) = 1 << (\d+)').allMatches(bits))
          m[1]!: int.parse(m[2]!),
      };
      expect(all, {for (final a in Articulation.values) a.name: a.index});
    });
  });

  test('functions take and return what the header says', () {
    final declared = {
      for (final m in RegExp(
        r'ISMEL_API ([\w ]+?[ *]+)(\w+)\((.*?)\);',
        dotAll: true,
      ).allMatches(header))
        '${m[2]}': [
          kindOf('${m[1]}'),
          for (final p in '${m[3]}'.split(','))
            kindOf(
              '${RegExp(r'^(.*[ *])\w+$', dotAll: true).firstMatch(p.trim())?[1]}',
            ),
        ],
    };
    final bound = {
      for (final m in RegExp(
        r'@Native<\s*(.*?)\s*>\(\)\s*external .*?(ismel_\w+)\(',
        dotAll: true,
      ).allMatches(bindings))
        '${m[2]}': [
          for (final t
              in '${m[1]}'
                  .replaceAll(RegExp(r'<\w+>'), '')
                  .split(RegExp(r'Function\(|[,)]'))
                  .map((t) => t.trim()))
            if (t.isNotEmpty) t,
        ],
    };
    expect(bound, isNotEmpty);
    expect(bound, declared);
  });
}
