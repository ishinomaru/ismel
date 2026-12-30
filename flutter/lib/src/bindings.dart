// include/ismel/c_api.h, by hand.
// ignore_for_file: non_constant_identifier_names, camel_case_types

@DefaultAsset('package:ismel_flutter/src/bindings.dart')
library;

import 'dart:ffi';

import 'package:ffi/ffi.dart';

final class ismel_score extends Opaque {}

final class ismel_layout extends Opaque {}

final class ismel_note extends Struct {
  @Double()
  external double start;
  @Double()
  external double duration;
  @Double()
  external double alter;
  @Int32()
  external int part;
  @Int32()
  external int measure;
  @Int32()
  external int staff;
  @Int32()
  external int step;
  @Int32()
  external int octave;
  @Int32()
  external int midi;
  @Int32()
  external int is_rest;
  @Int32()
  external int is_chord;
  @Int32()
  external int is_grace;
  @Int32()
  external int tied_to;
  @Int64()
  external int onset_numerator;
  @Int64()
  external int onset_denominator;
}

typedef ismel_measure_text =
    Double Function(Pointer<Void>, Pointer<Uint8>, Int32, Int32, Double);

typedef ismel_lyric_text =
    Pointer<Utf8> Function(Pointer<Void>, Int32, Int32, Pointer<Uint8>, Int32);

final class ismel_page_size extends Struct {
  @Double()
  external double width;
  @Double()
  external double height;
  @Double()
  external double left;
  @Double()
  external double top;
  @Double()
  external double right;
  @Double()
  external double bottom;
}

final class ismel_layout_options extends Struct {
  @Double()
  external double width;
  external Pointer<ismel_page_size> page;
  @Int32()
  external int page_numbers;
  external Pointer<Uint8> parts;
  @Int32()
  external int part_count;
  @Int32()
  external int file_breaks;
  @Int32()
  external int title;
  @Int32()
  external int composer;
  @Double()
  external double title_size;
  @Int32()
  external int part_names;
  @Int32()
  external int measure_numbers;
  @Double()
  external double lyric_scale;
  external Pointer<Pointer<Utf8>> solfege;
  external Pointer<NativeFunction<ismel_measure_text>> measure_text;
  external Pointer<Void> context;
  external Pointer<NativeFunction<ismel_lyric_text>> lyric_text;
}

final class ismel_layout_items extends Struct {
  @Float()
  external double width;
  @Float()
  external double height;
  @Int32()
  external int glyph_count;
  @Int32()
  external int line_count;
  @Int32()
  external int beam_count;
  @Int32()
  external int curve_count;
  @Int32()
  external int text_count;
  @Int32()
  external int note_count;
  @Int32()
  external int system_count;
  @Int32()
  external int staff_count;
  @Int32()
  external int measure_count;
  @Int32()
  external int character_count;
  @Int32()
  external int page_count;
  @Int32()
  external int held_count;
  @Int32()
  external int held_glyph_count;
  external Pointer<Void> glyphs;
  external Pointer<Void> lines;
  external Pointer<Void> beams;
  external Pointer<Void> curves;
  external Pointer<Void> texts;
  external Pointer<Void> notes;
  external Pointer<Void> systems;
  external Pointer<Void> staves;
  external Pointer<Void> measures;
  external Pointer<Uint8> characters;
  external Pointer<Void> pages;
  external Pointer<Void> held;
  external Pointer<Void> held_glyphs;
}

@Native<
  Pointer<ismel_score> Function(Pointer<Uint8>, Int64, Pointer<Utf8>, Int32)
>()
external Pointer<ismel_score> ismel_score_parse(
  Pointer<Uint8> xml,
  int length,
  Pointer<Utf8> error,
  int errorSize,
);

@Native<Void Function(Pointer<ismel_score>)>()
external void ismel_score_free(Pointer<ismel_score> score);

@Native<Pointer<Utf8> Function(Pointer<ismel_score>, Pointer<Int64>)>()
external Pointer<Utf8> ismel_score_xml(
  Pointer<ismel_score> score,
  Pointer<Int64> length,
);

@Native<Pointer<Utf8> Function(Pointer<ismel_score>, Pointer<Int64>)>()
external Pointer<Utf8> ismel_score_playback(
  Pointer<ismel_score> score,
  Pointer<Int64> length,
);

@Native<Pointer<Utf8> Function(Pointer<ismel_score>)>()
external Pointer<Utf8> ismel_score_title(Pointer<ismel_score> score);

@Native<Pointer<Utf8> Function(Pointer<ismel_score>)>()
external Pointer<Utf8> ismel_score_composer(Pointer<ismel_score> score);

@Native<Void Function(Pointer<Utf8>)>()
external void ismel_string_free(Pointer<Utf8> string);

@Native<Pointer<ismel_score> Function(Pointer<ismel_score>)>()
external Pointer<ismel_score> ismel_score_unroll(Pointer<ismel_score> score);

@Native<Pointer<ismel_score> Function(Pointer<ismel_score>, Int32, Int32)>()
external Pointer<ismel_score> ismel_score_transpose(
  Pointer<ismel_score> score,
  int semitones,
  int concert_pitch,
);

@Native<Int32 Function(Pointer<ismel_score>, Int32)>()
external int ismel_score_source_measure(
  Pointer<ismel_score> score,
  int measure,
);

@Native<Int32 Function(Pointer<ismel_score>, Int32)>()
external int ismel_score_pass(Pointer<ismel_score> score, int measure);

@Native<Int32 Function(Pointer<ismel_score>, Int32)>()
external int ismel_score_source_note(Pointer<ismel_score> score, int note);

@Native<Pointer<Utf8> Function(Pointer<ismel_score>, Int32, Int32)>()
external Pointer<Utf8> ismel_score_source_verse(
  Pointer<ismel_score> score,
  int measure,
  int part,
);

@Native<Int32 Function(Pointer<ismel_score>)>()
external int ismel_score_part_count(Pointer<ismel_score> score);

@Native<Pointer<Utf8> Function(Pointer<ismel_score>, Int32)>()
external Pointer<Utf8> ismel_score_part_name(
  Pointer<ismel_score> score,
  int part,
);

@Native<Int32 Function(Pointer<ismel_score>, Int32)>()
external int ismel_score_part_staves(Pointer<ismel_score> score, int part);

@Native<Int32 Function(Pointer<ismel_score>)>()
external int ismel_score_measure_count(Pointer<ismel_score> score);

@Native<Double Function(Pointer<ismel_score>, Int32)>()
external double ismel_score_measure_length(
  Pointer<ismel_score> score,
  int measure,
);

@Native<Double Function(Pointer<ismel_score>, Int32)>()
external double ismel_score_measure_start(
  Pointer<ismel_score> score,
  int measure,
);

@Native<
  Int32 Function(Pointer<ismel_score>, Int32, Pointer<Int32>, Pointer<Int32>)
>()
external int ismel_score_time_signature(
  Pointer<ismel_score> score,
  int measure,
  Pointer<Int32> beats,
  Pointer<Int32> beat_type,
);

@Native<Int32 Function(Pointer<ismel_score>)>()
external int ismel_score_note_count(Pointer<ismel_score> score);

@Native<Int32 Function(Pointer<ismel_score>, Int32, Pointer<ismel_note>)>()
external int ismel_score_note(
  Pointer<ismel_score> score,
  int note,
  Pointer<ismel_note> out,
);

@Native<Pointer<Utf8> Function(Pointer<ismel_score>, Int32, Int32)>()
external Pointer<Utf8> ismel_score_lyric_verse(
  Pointer<ismel_score> score,
  int note,
  int lyric,
);

@Native<Int32 Function(Pointer<ismel_score>, Pointer<ismel_page_size>)>()
external int ismel_score_page_size(
  Pointer<ismel_score> score,
  Pointer<ismel_page_size> out,
);

@Native<
  Int32 Function(
    Pointer<ismel_score>,
    Int32,
    Int32,
    Double,
    Int32,
    Pointer<Int32>,
  )
>()
external int ismel_score_set_pitch(
  Pointer<ismel_score> score,
  int note,
  int step,
  double alter,
  int octave,
  Pointer<Int32> result,
);

@Native<Int32 Function(Pointer<ismel_score>, Int32, Pointer<Int32>)>()
external int ismel_score_delete_note(
  Pointer<ismel_score> score,
  int note,
  Pointer<Int32> result,
);

@Native<
  Int32 Function(
    Pointer<ismel_score>,
    Int32,
    Int32,
    Double,
    Int32,
    Pointer<Int32>,
  )
>()
external int ismel_score_rest_to_note(
  Pointer<ismel_score> score,
  int note,
  int step,
  double alter,
  int octave,
  Pointer<Int32> result,
);

@Native<
  Int32 Function(
    Pointer<ismel_score>,
    Int32,
    Int32,
    Double,
    Int32,
    Pointer<Int32>,
  )
>()
external int ismel_score_add_to_chord(
  Pointer<ismel_score> score,
  int note,
  int step,
  double alter,
  int octave,
  Pointer<Int32> result,
);

@Native<
  Pointer<ismel_layout> Function(
    Pointer<ismel_score>,
    Pointer<ismel_layout_options>,
  )
>()
external Pointer<ismel_layout> ismel_layout_create(
  Pointer<ismel_score> score,
  Pointer<ismel_layout_options> options,
);

@Native<Void Function(Pointer<ismel_layout>)>()
external void ismel_layout_free(Pointer<ismel_layout> layout);

@Native<Pointer<ismel_layout_items> Function(Pointer<ismel_layout>)>()
external Pointer<ismel_layout_items> ismel_layout_get_items(
  Pointer<ismel_layout> layout,
);

@Native<Int32 Function(Pointer<ismel_layout>, Double, Double, Double)>()
external int ismel_layout_note_at(
  Pointer<ismel_layout> layout,
  double x,
  double y,
  double reach,
);

@Native<Int32 Function(Pointer<ismel_layout>, Int32, Double, Pointer<Double>)>()
external int ismel_layout_place_of(
  Pointer<ismel_layout> layout,
  int measure,
  double at,
  Pointer<Double> x,
);

@Native<
  Int32 Function(Pointer<ismel_layout>, Double, Double, Pointer<Double>)
>()
external int ismel_layout_time_at(
  Pointer<ismel_layout> layout,
  double x,
  double y,
  Pointer<Double> at,
);

@Native<Int32 Function(Uint32, Pointer<Double>)>()
external int ismel_glyph_box(int code, Pointer<Double> box);
