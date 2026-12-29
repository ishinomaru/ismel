import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:flutter/widgets.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:ismel_flutter/ismel_flutter.dart';

Uint8List fixture(String name) =>
    File('../tests/fixtures/$name.musicxml').readAsBytesSync();

void main() {
  test('reads a score and its notes', () {
    final score = Score.parse(fixture('auld_lang_syne'));
    expect(score.partNames, ['Soprano', 'Alto', 'Tenor', 'Bass']);
    expect(score.noteCount, 218);
    final note = score.note(0);
    expect(note?.pitch.toString(), 'C4');
    expect(note?.midi, 60);
    expect(note?.start, 0);
    expect(score.note(218), isNull);
    score.dispose();
  });

  test('tells what a score is called and in what time it is', () {
    final score = Score.parse(fixture('auld_lang_syne'));
    expect(score.title, 'Auld Lang Syne');
    expect(score.composer, isNotEmpty);
    expect(score.timeSignatureOf(0), (beats: 4, beatType: 4));
    expect(score.timeSignatureOf(score.measureCount), isNull);
    final notes = score.notes();
    expect(notes, hasLength(score.noteCount));
    for (final n in notes) {
      expect(
        score.measureStart(n.measure) + n.onset.numerator / n.onset.denominator,
        n.start,
      );
    }
  });

  test('draws other lyrics than are written', () {
    final score = Score.parse(fixture('auld_lang_syne'));
    final words = score.playback().syllables;
    final layout = ScoreLayout(
      score,
      lyricText: (note, lyric, text) => note == 0 ? '歌' : null,
    );
    final lyrics = [
      for (
        var i = 0;
        i < layout.texts.ints.length ~/ ScoreLayout.textFields;
        i++
      )
        if (layout.texts.ints[i * ScoreLayout.textFields + 1] ==
            ScoreTextStyle.lyric.index)
          layout.textOf(i),
    ];
    expect(lyrics, contains('歌'));
    expect(lyrics, contains(words[1].text));
    expect(score.playback().syllables.first.text, words.first.text);
  });

  test('refuses what is not a score', () {
    expect(
      () => Score.parse(utf8.encode('<html/>')),
      throwsA(isA<FormatException>()),
    );
  });

  test('edits a score', () {
    final score = Score.parse(fixture('sample_2parts'));
    final before = score.noteCount;
    final note = score.note(0);
    final up = score.setPitch(0, Pitch.fromMidi((note?.midi ?? 0) + 1));
    expect(up.error, isNull);
    expect(up.note, 0);
    expect(score.note(0)?.midi, (note?.midi ?? 0) + 1);
    final added = score.addToChord(0, const Pitch('C', 3));
    expect(added.error, isNull);
    expect(score.noteCount, before + 1);
    expect(score.addToChord(0, const Pitch('C', 3)).error, isNotNull);
    expect(score.restToNote(0, const Pitch('C', 3)).error, EditError.notRest);
    expect(Score.parse(score.toXml()).noteCount, before + 1);
  });

  test('says how a score sounds', () {
    final song = Score.parse(fixture('auld_lang_syne')).playback();
    expect(song.instruments, hasLength(4));
    expect(song.tones.first.key, 60);
    expect(song.syllables.first.notes, [0]);
    expect(song.wedges, isNotEmpty);

    final dynamics = Score.parse(fixture('dynamics')).playback();
    expect(dynamics.dynamics.first.text, 'p');
    expect(dynamics.dynamics.first.sound, 54.44);
    expect(dynamics.tones.first.has(Articulation.accent), isTrue);
    expect(dynamics.tones.first.has(Articulation.staccato), isFalse);

    // Every kind of fact is read from one of these.
    for (final name in [
      'arpeggio',
      'flow_tempo',
      'grace',
      'instruments',
      'sample_2parts',
      'japanese_lyrics',
      'mixed_lyrics',
    ]) {
      final score = Score.parse(fixture(name));
      expect(score.playback().flow, hasLength(score.measureCount));
    }
  });

  test('reads what no sample file has', () {
    const note =
        '<note><pitch><step>C</step><octave>5</octave></pitch>'
        '<duration>1</duration><voice>1</voice><type>half</type>';
    String tremolo(String type) =>
        '$note<notations><ornaments><tremolo type="$type">3</tremolo>'
        '</ornaments></notations></note>';
    final facts = Score.parse(
      utf8.encode(
        '<score-partwise><part-list><score-part id="P"><part-name/>'
        '</score-part></part-list><part id="P"><measure>'
        '<attributes><divisions>1</divisions></attributes>'
        '<harmony><root><root-step>C</root-step></root><kind>major</kind>'
        '<degree><degree-value>9</degree-value><degree-alter>1</degree-alter>'
        '<degree-type>add</degree-type></degree></harmony>'
        '${tremolo('start')}${tremolo('stop')}'
        '<direction><direction-type><words>Fine</words></direction-type>'
        '</direction></measure><measure>$note</note><direction>'
        '<direction-type><words>D.C. al Fine</words></direction-type>'
        '</direction></measure></part></score-partwise>',
      ),
    ).playback();
    expect(facts.alternations.single.first, [0]);
    expect(facts.alternations.single.second, [1]);
    final degree = facts.chords.single.degrees.single;
    expect((degree.value, degree.alter, degree.type), (9, 1, 'add'));
    expect(facts.flow[0].fine, isTrue);
    expect(facts.flow[1].jump, Jump.daCapo);
    expect(facts.flow[1].until, JumpUntil.fine);
    expect(facts.order, [0, 1, 0]);
  });

  test('writes the repeats out', () {
    expect(Score.parse(fixture('grace')).unrolled(), isNull);
    final score = Score.parse(fixture('flow_tempo'));
    final order = score.playback().order;
    expect(order.length, greaterThan(score.measureCount));
    final unrolled = score.unrolled();
    expect(unrolled, isNotNull);
    if (unrolled == null) return;
    expect(unrolled.partNames, score.partNames);
    expect([
      for (var i = 0; i < unrolled.measureCount; i++)
        unrolled.sourceOfMeasure(i)?.measure,
    ], order);
    final last = unrolled.noteCount - 1;
    expect(
      score.note(unrolled.sourceOfNote(last) ?? -1)?.midi,
      unrolled.note(last)?.midi,
    );
    expect(unrolled.sourceOfNote(last + 1), isNull);
    expect(unrolled.playback().order, [
      for (var i = 0; i < unrolled.measureCount; i++) i,
    ]);
    unrolled.dispose();
  });

  test('moves a score', () {
    final score = Score.parse(fixture('auld_lang_syne'));
    final up = score.transposed(semitones: 3);
    expect(up.noteCount, score.noteCount);
    expect(up.note(0)?.pitch.toString(), 'E♭4');
    expect(score.note(0)?.pitch.toString(), 'C4');
    expect(up.partNames, score.partNames);
    expect(score.transposed(concertPitch: true).note(0)?.midi, 60);
    // What is written out still knows where it comes from.
    final unrolled = Score.parse(fixture('flow_tempo')).unrolled();
    final last = (unrolled?.measureCount ?? 0) - 1;
    expect(
      unrolled?.transposed(semitones: 1).sourceOfMeasure(last),
      unrolled?.sourceOfMeasure(last),
    );
  });

  test('names the notes', () {
    final score = Score.parse(fixture('auld_lang_syne'));
    List<String> syllables(Score score, Solfege solfege, {double scale = 1}) {
      final layout = ScoreLayout(
        score,
        width: 0,
        parts: [true, false, false, false],
        solfege: solfege,
        lyricScale: scale,
      );
      final (:ints, :floats) = layout.texts;
      return [
        for (var i = 0; i < ints.length ~/ ScoreLayout.textFields; i++)
          if (ints[i * ScoreLayout.textFields + 1] ==
              ScoreTextStyle.solfege.index)
            '${layout.textOf(i)} '
                '${floats[i * ScoreLayout.textFields + 7].toStringAsFixed(2)}',
      ];
    }

    // Auld Lang Syne begins on the fifth below, in F.
    expect(syllables(score, Solfege.latin).take(5), [
      'so 2.30',
      'do 2.30',
      'do 2.30',
      'do 2.30',
      'mi 2.30',
    ]);
    final kana = Solfege.signs('ド レ ミ ファ ソ ラ シ'.split(' '));
    expect(
      syllables(score.transposed(semitones: 2), kana, scale: 1.5).take(2),
      ['ソ 3.45', 'ド 3.45'],
    );
    expect(kana.syllables.sublist(0, 5), ['♭♭ド', '♭ド', 'ド', '♯ド', '♯♯ド']);
    // From ti: la, te, ti, do, di.
    expect(Solfege.latin.syllables.sublist(30), ['la', 'te', 'ti', 'do', 'di']);
  });

  test('spells keys', () {
    expect(Pitch.fromMidi(60).toString(), 'C4');
    expect(Pitch.fromMidi(61).toString(), 'C♯4');
    expect(Pitch.fromMidi(61, flats: true).toString(), 'D♭4');
    expect(Pitch.fromMidi(70, flats: true).toString(), 'B♭4');
  });

  test('lays a score out, measuring in Dart', () {
    final score = Score.parse(fixture('auld_lang_syne'));
    final seen = <String, ScoreTextStyle>{};
    final layout = ScoreLayout(
      score,
      width: 100,
      measureText: (text, style, size) {
        seen[text] = style;
        return text.length * size / 2;
      },
    );
    expect(seen['Auld Lang Syne'], ScoreTextStyle.title);
    expect(seen['auld'], ScoreTextStyle.lyric);
    expect(layout.width, 100);
    expect(layout.systemCount, greaterThan(1));
    expect(layout.textOf(0), 'Auld Lang Syne');
    expect(layout.textOf(1), score.composer);
    final short = ScoreLayout(score, width: 100, composer: false);
    expect(short.textOf(0), 'Auld Lang Syne');
    expect(short.textOf(1), isNot(score.composer));
    short.dispose();
    expect(layout.stavesOf(0).map((s) => s.part), [0, 1, 2, 3]);
    final measures = [
      for (var i = 0; i < layout.systemCount; i++) ...layout.measuresOf(i),
    ];
    expect(measures.map((m) => m.measure), [
      for (var i = 0; i < score.measureCount; i++) i,
    ]);
    final box = layout.boxOf(5)?.box ?? Rect.zero;
    expect(layout.noteAt(box.center), 5);
    expect(layout.noteAt(const Offset(-50, -50)), isNull);

    final one = ScoreLayout(
      score,
      width: 100,
      parts: [false, true, false, false],
    );
    expect(one.stavesOf(0).map((s) => s.part), [1]);
    one.dispose();
    layout.dispose();
  });

  test('finds the place of a time, and the time at a place', () {
    final score = Score.parse(fixture('auld_lang_syne'));
    final layout = ScoreLayout(score, width: 60);
    final place = layout.placeOf((measure: 5, at: 0.25));
    final note = [
      for (var i = 0; i < score.noteCount; i++)
        if (score.note(i)?.measure == 5) i,
    ].first;
    expect(place?.system, layout.boxOf(note)?.system);
    final staves = layout.systemStaves(place?.system ?? 0);
    final time = layout.timeAt(Offset(place?.x ?? 0, staves.top));
    expect(time?.measure, 5);
    expect(time?.at, closeTo(0.25, 1e-6));
    expect(layout.placeOf((measure: 999, at: 0)), isNull);
    expect(score.measureLength(5), 1);
    expect(
      score.measureStart(score.measureCount),
      [
        for (var m = 0; m < score.measureCount; m++) score.measureLength(m),
      ].reduce((a, b) => a + b),
    );
    expect(score.timeAt(score.measureStart(5) + 0.5), (measure: 5, at: 0.5));
    expect(score.timeAt(score.measureStart(5)), (measure: 5, at: 0.0));
  });

  test('draws a text as wide as it measures', () {
    final texts = ScoreTexts(
      const ScoreTheme(text: TextStyle(letterSpacing: 2, wordSpacing: 3)),
    );
    final width = texts.measure('Allegro ma', ScoreTextStyle.tempo, 20);
    final drawn = texts.paragraph(
      'Allegro ma',
      ScoreTextStyle.tempo,
      20,
      const Color(0xFF000000),
    );
    expect(drawn.maxIntrinsicWidth, closeTo(width, 0.5));
  });
}
