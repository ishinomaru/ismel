/* The library for hosts that call C, such as Dart through FFI.
 *
 * Text is UTF-8. A score or layout may be used by one thread at a time.
 * Layouts do not depend on their score, and stay as they were when it is
 * edited. Pointers into a layout are good until it is freed.
 *
 * The structs of a layout hold only 4-byte fields, so a host may read an array
 * of them as an array of int32_t and of float at once. */

#ifndef ISMEL_C_API_H
#define ISMEL_C_API_H

#include <stdint.h>

#if defined(_WIN32) && defined(ISMEL_SHARED)
#ifdef ISMEL_BUILDING
#define ISMEL_API __declspec(dllexport)
#else
#define ISMEL_API __declspec(dllimport)
#endif
#elif defined(__GNUC__)
#define ISMEL_API __attribute__((visibility("default"), used))
#else
#define ISMEL_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct ismel_score ismel_score;
typedef struct ismel_layout ismel_layout;

/* ---- Scores ------------------------------------------------------------- */

/* Null for anything but well-formed partwise MusicXML. The reason is then
 * written to `error`, cut to `error_size` bytes with its end, unless null. */
ISMEL_API ismel_score* ismel_score_parse(const char* xml,
                                         int64_t length, char* error,
                                         int32_t error_size);
ISMEL_API void ismel_score_free(ismel_score* score);

/* The score as MusicXML, ending in a zero that `length` leaves out. To be
 * freed with ismel_string_free. Null when out of memory. */
ISMEL_API char* ismel_score_xml(const ismel_score* score,
                                int64_t* length);
/* What ismel/playback.h says of the score, as JSON with the names there.
 * Its tones are one list of eight numbers for each: note, key, length, tied,
 * tuplet, stroke, articulations and slide. Measures of `flow` have only the
 * fields that are not as in most. To be freed as above. */
ISMEL_API char* ismel_score_playback(const ismel_score* score,
                                     int64_t* length);
ISMEL_API void ismel_string_free(char* string);
/* As its file has them, or empty. To be freed as above. */
ISMEL_API char* ismel_score_title(const ismel_score* score);
ISMEL_API char* ismel_score_composer(const ismel_score* score);

ISMEL_API int32_t ismel_score_part_count(const ismel_score* score);
/* Good until the score is edited or freed. Empty for an unknown part. */
ISMEL_API const char* ismel_score_part_name(const ismel_score* score,
                                            int32_t part);
/* How many staves it ever has; 0 for an unknown part. */
ISMEL_API int32_t ismel_score_part_staves(const ismel_score* score,
                                          int32_t part);
ISMEL_API int32_t ismel_score_measure_count(const ismel_score* score);
/* In whole notes; 0 for an unknown measure. */
ISMEL_API double ismel_score_measure_length(const ismel_score* score,
                                            int32_t measure);
/* From the start of the score, in whole notes. The end of the score for a
 * measure past it, and 0 for one before it. */
ISMEL_API double ismel_score_measure_start(const ismel_score* score,
                                           int32_t measure);
/* The time signature in force at the start of a measure, in the first part, as
 * TimeSignature::beats. 0 without one, and then nothing is written. */
ISMEL_API int32_t ismel_score_time_signature(const ismel_score* score,
                                             int32_t measure, int32_t* beats,
                                             int32_t* beat_type);
ISMEL_API int32_t ismel_score_note_count(const ismel_score* score);

/* Times are in whole notes. */
typedef struct {
  double start; /* From the start of the score. */
  double duration;
  double alter;
  int32_t part;    /* From 0. */
  int32_t measure; /* From 0. */
  int32_t staff;   /* From 1. */
  int32_t step;    /* 'A' to 'G'; 0 for a rest or an unpitched note. */
  int32_t octave;
  int32_t midi; /* The written key; -1 without a pitch. */
  int32_t is_rest;
  int32_t is_chord; /* Sounds with the note before it. */
  int32_t is_grace;
  int32_t tied_to; /* A note, or -1. */
  /* From the start of its measure, exactly. */
  int64_t onset_numerator, onset_denominator;
} ismel_note;

/* Whether there is such a note. */
ISMEL_API int32_t ismel_score_note(const ismel_score* score,
                                   int32_t note, ismel_note* out);

/* The verse of one of its lyrics, as the file calls it; empty when there is
 * none. Good until the score is freed or edited. */
ISMEL_API const char* ismel_score_lyric_verse(const ismel_score* score,
                                              int32_t note, int32_t lyric);

/* ---- Repeats written out: see ismel/unroll.h --------------------------- */

/* A score of its own, to be freed like any. Null when there is nothing to
 * write out. It is not for editing: edit the other, and unroll that again. */
ISMEL_API ismel_score* ismel_score_unroll(const ismel_score* score);
/* The score moved, or written as it sounds: see ismel/transpose.h. A score
 * of its own as well, whose notes have the same ids; also of one written out,
 * and then with the same sources. Null when out of memory. */
ISMEL_API ismel_score* ismel_score_transpose(
    const ismel_score* score, int32_t semitones, int32_t concert_pitch);
/* Where what is in a score written out comes from. In any other, everything comes from
 * itself, the first time through. -1 for an unknown measure or note. */
ISMEL_API int32_t ismel_score_source_measure(const ismel_score* score,
                                             int32_t measure);
/* Which time through its measure, from 1. */
ISMEL_API int32_t ismel_score_pass(const ismel_score* score,
                                   int32_t measure);
ISMEL_API int32_t ismel_score_source_note(const ismel_score* score,
                                          int32_t note);
/* The verse sung there as the first; empty where they are as written. Good
 * until the score is freed. */
ISMEL_API const char* ismel_score_source_verse(
    const ismel_score* score, int32_t measure, int32_t part);

/* ---- Edits: see ismel::Score ------------------------------------------ */

enum {
  ISMEL_OK = 0,
  ISMEL_NO_SUCH_NOTE = 1,
  ISMEL_IS_REST = 2,
  ISMEL_NOT_REST = 3,
  ISMEL_NOT_PITCHED = 4,
  ISMEL_BAD_PITCH = 5,
  ISMEL_PITCH_IN_CHORD = 6,
  ISMEL_NO_NOTE_VALUE = 7,
  ISMEL_FAILED = 100, /* Out of memory. The score is only to be freed. */
};

/* Each returns one of the above, and writes the id of the note made or changed
 * to `result`, -1 for none, unless null. Other ids may change. */
ISMEL_API int32_t ismel_score_set_pitch(ismel_score* score,
                                        int32_t note, int32_t step,
                                        double alter, int32_t octave,
                                        int32_t* result);
ISMEL_API int32_t ismel_score_delete_note(ismel_score* score,
                                          int32_t note, int32_t* result);
ISMEL_API int32_t ismel_score_rest_to_note(ismel_score* score,
                                           int32_t note, int32_t step,
                                           double alter, int32_t octave,
                                           int32_t* result);
ISMEL_API int32_t ismel_score_add_to_chord(ismel_score* score,
                                           int32_t note, int32_t step,
                                           double alter, int32_t octave,
                                           int32_t* result);

/* ---- Layout: see ismel/layout.h ---------------------------------------- */

enum {
  ISMEL_TITLE,
  ISMEL_COMPOSER,
  ISMEL_PART_NAME,
  ISMEL_MEASURE_NUMBER,
  ISMEL_LYRIC,
  ISMEL_WORDS,
  ISMEL_TEMPO,
  ISMEL_REHEARSAL,
  ISMEL_HARMONY,
  ISMEL_ENDING,
  ISMEL_FRET,
  ISMEL_SOLFEGE,
  ISMEL_PAGE_NUMBER,
};

/* The width of a text in one of the styles above, its font's em `size`. The
 * text does not end in a zero. */
typedef double (*ismel_measure_text)(void* context, const char* text,
                                     int32_t length, int32_t style,
                                     double size);

/* What to draw in place of the text of a note's lyric, ending in a zero, or null
 * for what is written. It is copied at once. The text given does not end in a
 * zero. */
typedef const char* (*ismel_lyric_text)(void* context, int32_t note,
                                        int32_t lyric, const char* text,
                                        int32_t length);

/* A page and its margins, in staff spaces. */
typedef struct {
  double width, height, left, top, right, bottom;
} ismel_page_size;

/* The one the score's file asks for. Without one 0, and A4. */
ISMEL_API int32_t ismel_score_page_size(const ismel_score* score,
                                        ismel_page_size* out);

typedef struct {
  double width; /* 0 for one endless system. */
  /* In place of the width. Null for no pages. */
  const ismel_page_size* page;
  int32_t page_numbers;
  /* One for each part, 0 for those to hide. Null shows all. */
  const uint8_t* parts;
  int32_t part_count;
  int32_t file_breaks;
  int32_t title;
  int32_t composer; /* Under the title, if that is drawn. */
  double title_size; /* 0 for 4. */
  int32_t part_names;
  int32_t measure_numbers; /* 0 for none, 1 by system, 2 by measure. */
  double lyric_scale; /* 0 for 1. */
  /* 35 syllables as in LayoutOptions::solfege, each ending in a zero. Null for
   * none. */
  const char* const* solfege;
  ismel_measure_text measure_text; /* Null to estimate. */
  void* context;                      /* Passed to it, and the one below. */
  ismel_lyric_text lyric_text;        /* Null for what is written. */
} ismel_layout_options;

/* The items. Hosts may read them as arrays of numbers, by position: the order
 * of the fields stays, and new ones go at the end. */

typedef struct {
  uint32_t code;
  int32_t note;
  float x, y, scale;
} ismel_glyph;

typedef struct {
  int32_t note;
  float x1, y1, x2, y2, width, dash;
} ismel_line;

typedef struct {
  int32_t note;
  float x1, y1, x2, y2, height;
} ismel_beam;

typedef struct {
  int32_t note;
  float x1, y1, x2, y2, x3, y3, x4, y4, end_width, middle_width;
} ismel_curve;

typedef struct {
  int32_t note;
  int32_t style;
  int32_t start, length; /* In ismel_layout_items::characters. */
  float x, y, width, size;
  int32_t lyric; /* Which of the note's lyrics it is, or -1. */
} ismel_text;

typedef struct {
  int32_t note;
  int32_t system;
  float x, y, width, height;
} ismel_note_box;

typedef struct {
  int32_t part;
  int32_t staff;
  float y, height;
} ismel_staff_box;

typedef struct {
  int32_t first_system;
  float y;
} ismel_page_box;

/* See ismel::HeldSigns. The glyphs go on to where the next one's begin. */
typedef struct {
  int32_t staff; /* Of the system, from 0. */
  int32_t first_glyph;
  float from, to, width;
} ismel_held_signs;

typedef struct {
  int32_t measure;
  float x, width;
} ismel_measure_box;

typedef struct {
  float x, y, width, height, top, bottom;
  /* Where the system's own begin in each of the arrays; they go on to where
   * the next system's begin. */
  int32_t first_staff, first_measure;
  int32_t first_glyph, first_line, first_beam, first_curve, first_text;
  int32_t first_note;
} ismel_system_box;

typedef struct {
  float width, height;
  int32_t glyph_count, line_count, beam_count, curve_count, text_count;
  int32_t note_count, system_count, staff_count, measure_count;
  int32_t character_count, page_count, held_count, held_glyph_count;
  const ismel_glyph* glyphs;
  const ismel_line* lines;
  const ismel_beam* beams;
  const ismel_curve* curves;
  const ismel_text* texts;
  const ismel_note_box* notes;
  const ismel_system_box* systems;
  const ismel_staff_box* staves;
  const ismel_measure_box* measures;
  const char* characters;
  const ismel_page_box* pages;
  const ismel_held_signs* held;
  const ismel_glyph* held_glyphs;
} ismel_layout_items;

/* Null when out of memory, or for more staves and measures than any score has. */
ISMEL_API ismel_layout* ismel_layout_create(
    const ismel_score* score, const ismel_layout_options* options);
ISMEL_API void ismel_layout_free(ismel_layout* layout);
ISMEL_API const ismel_layout_items* ismel_layout_get_items(
    const ismel_layout* layout);
/* The note at a point, or the nearest within `reach`; -1 for none. */
ISMEL_API int32_t ismel_layout_note_at(const ismel_layout* layout,
                                       double x, double y, double reach);
/* Where a time is, in whole notes from the start of a measure: the system, or
 * -1 for an unknown measure, and its place in the line. */
ISMEL_API int32_t ismel_layout_place_of(const ismel_layout* layout,
                                        int32_t measure, double at,
                                        double* x);
/* The time at a point, in the system nearest to it: the measure, or -1 when
 * nothing is laid out, and the time in it. */
ISMEL_API int32_t ismel_layout_time_at(const ismel_layout* layout,
                                       double x, double y, double* at);

/* What a sign of the music font covers around its origin at scale 1: left, top,
 * right and bottom, into `box`. 0 for one that no layout has. */
ISMEL_API int32_t ismel_glyph_box(uint32_t code, double* box);

#ifdef __cplusplus
}
#endif

#endif
