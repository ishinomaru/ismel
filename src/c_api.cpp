#include "ismel/c_api.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

#include "glyphs.h"
#include "ismel/layout.h"
#include "ismel/playback.h"
#include "ismel/transpose.h"
#include "ismel/unroll.h"

using namespace ismel;

/// With nothing but the score, unless it is unrolled.
struct ismel_score : Unrolled {
  bool isUnrolled() const { return !measures.empty(); }
};

struct ismel_layout {
  Layout places;  // Only its notes and systems, to find places in.
  std::vector<ismel_glyph> glyphs;
  std::vector<ismel_line> lines;
  std::vector<ismel_beam> beams;
  std::vector<ismel_curve> curves;
  std::vector<ismel_text> texts;
  std::vector<ismel_note_box> notes;
  std::vector<ismel_system_box> systems;
  std::vector<ismel_staff_box> staves;
  std::vector<ismel_measure_box> measures;
  std::vector<ismel_page_box> pages;
  std::vector<ismel_held_signs> held;
  std::vector<ismel_glyph> held_glyphs;
  std::string characters;
  ismel_layout_items items{};
};

// Hosts read the items as arrays of numbers, so many to each (layout.dart).
static_assert(sizeof(ismel_glyph) == 5 * 4);
static_assert(sizeof(ismel_line) == 7 * 4);
static_assert(sizeof(ismel_beam) == 6 * 4);
static_assert(sizeof(ismel_curve) == 11 * 4);
static_assert(sizeof(ismel_text) == 9 * 4);
static_assert(sizeof(ismel_note_box) == 6 * 4);
static_assert(sizeof(ismel_system_box) == 14 * 4);
static_assert(sizeof(ismel_staff_box) == 4 * 4);
static_assert(sizeof(ismel_page_box) == 2 * 4);
static_assert(sizeof(ismel_held_signs) == 5 * 4);
static_assert(sizeof(ismel_measure_box) == 3 * 4);

namespace {

// Without a default, so that one that is added must be put here.
int32_t styleOf(TextStyle style) {
  switch (style) {
    case TextStyle::title: return ISMEL_TITLE;
    case TextStyle::composer: return ISMEL_COMPOSER;
    case TextStyle::partName: return ISMEL_PART_NAME;
    case TextStyle::measureNumber: return ISMEL_MEASURE_NUMBER;
    case TextStyle::lyric: return ISMEL_LYRIC;
    case TextStyle::words: return ISMEL_WORDS;
    case TextStyle::tempo: return ISMEL_TEMPO;
    case TextStyle::rehearsal: return ISMEL_REHEARSAL;
    case TextStyle::harmony: return ISMEL_HARMONY;
    case TextStyle::ending: return ISMEL_ENDING;
    case TextStyle::fret: return ISMEL_FRET;
    case TextStyle::solfege: return ISMEL_SOLFEGE;
    case TextStyle::pageNumber: return ISMEL_PAGE_NUMBER;
  }
  return ISMEL_WORDS;
}

int32_t errorOf(EditError error) {
  switch (error) {
    case EditError::none: return ISMEL_OK;
    case EditError::noSuchNote: return ISMEL_NO_SUCH_NOTE;
    case EditError::isRest: return ISMEL_IS_REST;
    case EditError::notRest: return ISMEL_NOT_REST;
    case EditError::notPitched: return ISMEL_NOT_PITCHED;
    case EditError::badPitch: return ISMEL_BAD_PITCH;
    case EditError::pitchInChord: return ISMEL_PITCH_IN_CHORD;
    case EditError::noNoteValue: return ISMEL_NO_NOTE_VALUE;
  }
  return ISMEL_FAILED;
}

float f(double x) { return static_cast<float>(x); }
int32_t i(size_t n) { return static_cast<int32_t>(n); }

/// For ismel_string_free.
char* copyOf(const std::string& s, int64_t* length) {
  char* out = static_cast<char*>(std::malloc(s.size() + 1));
  if (!out) return nullptr;
  std::memcpy(out, s.c_str(), s.size() + 1);
  if (length) *length = static_cast<int64_t>(s.size());
  return out;
}

/// No exception may pass into the host.
template <typename T, typename F>
T guarded(T otherwise, F&& run) {
  try {
    return run();
  } catch (...) {
    return otherwise;
  }
}

template <typename F>
int32_t edit(ismel_score* score, int32_t* result, F&& run) {
  if (result) *result = -1;
  return guarded<int32_t>(ISMEL_FAILED, [&] {
    const EditResult r = run(score->score);
    if (result) *result = r.note;
    return errorOf(r.error);
  });
}

std::optional<Pitch> pitchOf(int32_t step, double alter, int32_t octave) {
  if (step < 'A' || step > 'G') return std::nullopt;
  return Pitch{static_cast<char>(step), alter, octave};
}

using PitchEdit = EditResult (Score::*)(NoteId, const Pitch&);

int32_t editPitch(ismel_score* score, int32_t note, int32_t step,
                  double alter, int32_t octave, int32_t* result, PitchEdit run) {
  return edit(score, result, [&](Score& s) {
    const auto pitch = pitchOf(step, alter, octave);
    return pitch ? (s.*run)(note, *pitch) : EditResult{EditError::badPitch};
  });
}

/// An array's host view.
template <typename Out, typename T, typename F>
void convert(const std::vector<T>& from, std::vector<Out>& to, F&& one) {
  to.reserve(from.size());
  for (const T& x : from) to.push_back(one(x));
}

void fill(ismel_layout& l, const Layout& from) {
  const auto glyph = [](const GlyphItem& g) {
    return ismel_glyph{g.code, g.note, f(g.x), f(g.y), f(g.scale)};
  };
  convert(from.glyphs, l.glyphs, glyph);
  convert(from.heldGlyphs, l.held_glyphs, glyph);
  convert(from.held, l.held, [](const HeldSigns& h) {
    return ismel_held_signs{h.staff, i(h.glyphs), f(h.from), f(h.to),
                            f(h.width)};
  });
  convert(from.pages, l.pages, [](const PageBox& p) {
    return ismel_page_box{p.system, f(p.y)};
  });
  convert(from.lines, l.lines, [](const LineItem& x) {
    return ismel_line{x.note,  f(x.x1),    f(x.y1),  f(x.x2),
                      f(x.y2), f(x.width), f(x.dash)};
  });
  convert(from.beams, l.beams, [](const BeamItem& b) {
    return ismel_beam{b.note,  f(b.x1), f(b.y1),
                      f(b.x2), f(b.y2), f(b.height)};
  });
  convert(from.curves, l.curves, [](const CurveItem& c) {
    return ismel_curve{c.note,        f(c.x1), f(c.y1), f(c.x2),
                       f(c.y2),       f(c.x3), f(c.y3), f(c.x4),
                       f(c.y4),       f(c.endWidth),
                       f(c.middleWidth)};
  });
  convert(from.texts, l.texts, [&](const TextItem& t) {
    const size_t start = l.characters.size();
    l.characters += t.text;
    return ismel_text{t.note,  styleOf(t.style),
                      i(start), i(t.text.size()),
                      f(t.x),  f(t.y),
                      f(t.width), f(t.size),
                      t.lyric};
  });
  convert(from.notes, l.notes, [](const NoteBox& n) {
    return ismel_note_box{n.note, n.system,   f(n.x),
                          f(n.y), f(n.width), f(n.height)};
  });
  convert(from.systems, l.systems, [&](const SystemBox& s) {
    const ismel_system_box box{
        f(s.x),           f(s.y),           f(s.width),       f(s.height),
        f(s.top),         f(s.bottom),      i(l.staves.size()),
        i(l.measures.size()), i(s.before.glyphs), i(s.before.lines),
        i(s.before.beams), i(s.before.curves), i(s.before.texts),
        i(s.before.notes)};
    for (const StaffBox& x : s.staves) {
      l.staves.push_back({x.part, x.staff, f(x.y), f(x.height)});
    }
    for (const MeasureBox& x : s.measures) {
      l.measures.push_back({x.measure, f(x.x), f(x.width)});
    }
    return box;
  });

  auto& items = l.items;
  items.width = f(from.width);
  items.height = f(from.height);
  items.glyph_count = i(l.glyphs.size());
  items.line_count = i(l.lines.size());
  items.beam_count = i(l.beams.size());
  items.curve_count = i(l.curves.size());
  items.text_count = i(l.texts.size());
  items.note_count = i(l.notes.size());
  items.system_count = i(l.systems.size());
  items.staff_count = i(l.staves.size());
  items.measure_count = i(l.measures.size());
  items.character_count = i(l.characters.size());
  items.page_count = i(l.pages.size());
  items.held_count = i(l.held.size());
  items.held_glyph_count = i(l.held_glyphs.size());
  items.pages = l.pages.data();
  items.held = l.held.data();
  items.held_glyphs = l.held_glyphs.data();
  items.glyphs = l.glyphs.data();
  items.lines = l.lines.data();
  items.beams = l.beams.data();
  items.curves = l.curves.data();
  items.texts = l.texts.data();
  items.notes = l.notes.data();
  items.systems = l.systems.data();
  items.staves = l.staves.data();
  items.measures = l.measures.data();
  items.characters = l.characters.data();
}

}  // namespace

ismel_score* ismel_score_parse(const char* xml, int64_t length,
                               char* error, int32_t error_size) {
  std::string why = "out of memory";
  ismel_score* made = guarded<ismel_score*>(nullptr, [&] {
    auto score = Score::parse(
        std::string_view(xml, static_cast<size_t>(length)), &why);
    return score ? new ismel_score{{std::move(*score), {}, {}, {}, {}}}
                 : nullptr;
  });
  if (!made && error && error_size > 0) {
    const size_t n =
        std::min(why.size(), static_cast<size_t>(error_size) - 1);
    std::memcpy(error, why.data(), n);
    error[n] = 0;
  }
  return made;
}

void ismel_score_free(ismel_score* score) { delete score; }

char* ismel_score_xml(const ismel_score* score, int64_t* length) {
  return guarded<char*>(
      nullptr, [&] { return copyOf(score->score.toXml(), length); });
}

char* ismel_score_playback(const ismel_score* score, int64_t* length) {
  return guarded<char*>(nullptr, [&] {
    return copyOf(ismel::playbackOf(score->score).toJson(), length);
  });
}

char* ismel_score_title(const ismel_score* score) {
  return guarded<char*>(
      nullptr, [&] { return copyOf(score->score.title(), nullptr); });
}

char* ismel_score_composer(const ismel_score* score) {
  return guarded<char*>(
      nullptr, [&] { return copyOf(score->score.composer(), nullptr); });
}

void ismel_string_free(char* string) { std::free(string); }

const char* ismel_score_lyric_verse(const ismel_score* score,
                                    int32_t note, int32_t lyric) {
  const auto& notes = score->score.notes();
  if (note < 0 || note >= i(notes.size())) return "";
  const auto& lyrics = notes[static_cast<size_t>(note)].lyrics;
  if (lyric < 0 || lyric >= i(lyrics.size())) return "";
  return lyrics[static_cast<size_t>(lyric)].number.c_str();
}

int32_t ismel_score_page_size(const ismel_score* score,
                              ismel_page_size* out) {
  return guarded<int32_t>(0, [&] {
    const auto own = pageSizeOf(score->score);
    const PageSize p = own.value_or(PageSize{});
    *out = {p.width, p.height, p.left, p.top, p.right, p.bottom};
    return own ? 1 : 0;
  });
}

ismel_score* ismel_score_unroll(const ismel_score* score) {
  return guarded<ismel_score*>(nullptr, [&]() -> ismel_score* {
    auto u = unroll(score->score);
    if (!u) return nullptr;
    return new ismel_score{std::move(*u)};
  });
}

ismel_score* ismel_score_transpose(const ismel_score* score,
                                   int32_t semitones,
                                   int32_t concert_pitch) {
  return guarded<ismel_score*>(nullptr, [&] {
    return new ismel_score{
        {transposed(score->score, {semitones, concert_pitch != 0}),
         score->measures, score->passes, score->notes, score->verses}};
  });
}

int32_t ismel_score_source_measure(const ismel_score* score,
                                   int32_t measure) {
  if (measure < 0 || measure >= ismel_score_measure_count(score)) return -1;
  return score->isUnrolled() ? i(score->measures[static_cast<size_t>(measure)])
                             : measure;
}

int32_t ismel_score_pass(const ismel_score* score, int32_t measure) {
  if (measure < 0 || measure >= ismel_score_measure_count(score)) return -1;
  return score->isUnrolled() ? score->passes[static_cast<size_t>(measure)] : 1;
}

int32_t ismel_score_source_note(const ismel_score* score, int32_t note) {
  if (note < 0 || note >= ismel_score_note_count(score)) return -1;
  if (!score->isUnrolled()) return note;
  // An edit may have made more.
  return note < i(score->notes.size()) ? score->notes[static_cast<size_t>(note)]
                                       : -1;
}

const char* ismel_score_source_verse(const ismel_score* score,
                                     int32_t measure, int32_t part) {
  if (measure < 0 || measure >= i(score->verses.size())) return "";
  const auto& verses = score->verses[static_cast<size_t>(measure)];
  if (part < 0 || part >= i(verses.size())) return "";
  return verses[static_cast<size_t>(part)].c_str();
}

int32_t ismel_score_part_count(const ismel_score* score) {
  return i(score->score.parts().size());
}

const char* ismel_score_part_name(const ismel_score* score,
                                  int32_t part) {
  const auto& parts = score->score.parts();
  if (part < 0 || part >= i(parts.size())) return "";
  return parts[static_cast<size_t>(part)].name.c_str();
}

int32_t ismel_score_part_staves(const ismel_score* score, int32_t part) {
  const auto& parts = score->score.parts();
  if (part < 0 || part >= i(parts.size())) return 0;
  return parts[static_cast<size_t>(part)].staffCount();
}

int32_t ismel_score_measure_count(const ismel_score* score) {
  return i(score->score.measureLengths().size());
}

double ismel_score_measure_length(const ismel_score* score,
                                  int32_t measure) {
  const auto& lengths = score->score.measureLengths();
  return measure >= 0 && static_cast<size_t>(measure) < lengths.size()
             ? lengths[static_cast<size_t>(measure)].toDouble()
             : 0;
}

double ismel_score_measure_start(const ismel_score* score, int32_t measure) {
  const auto& starts = score->score.measureStarts();
  if (measure <= 0 || starts.empty()) return 0;
  return static_cast<size_t>(measure) < starts.size()
             ? starts[static_cast<size_t>(measure)].toDouble()
             : (starts.back() + score->score.measureLengths().back()).toDouble();
}

int32_t ismel_score_time_signature(const ismel_score* score, int32_t measure,
                                   int32_t* beats, int32_t* beat_type) {
  return guarded<int32_t>(0, [&] {
    const auto& parts = score->score.parts();
    if (parts.empty() || measure < 0 ||
        measure >= i(parts[0].measures.size())) {
      return 0;
    }
    const auto& time =
        parts[0].measures[static_cast<size_t>(measure)].attributes.time;
    const auto all = time ? time->beats() : std::nullopt;
    if (!all) return 0;
    *beats = all->count;
    *beat_type = all->type;
    return 1;
  });
}

int32_t ismel_score_note_count(const ismel_score* score) {
  return i(score->score.notes().size());
}

int32_t ismel_score_note(const ismel_score* score, int32_t note,
                         ismel_note* out) {
  const auto& notes = score->score.notes();
  if (note < 0 || note >= i(notes.size())) return 0;
  return guarded<int32_t>(0, [&] {
    const Note& n = notes[static_cast<size_t>(note)];
    const Rational start =
        score->score.measureStarts()[static_cast<size_t>(n.measure)] + n.onset;
    ismel_note x{};
    x.start = start.toDouble();
    x.duration = n.duration.toDouble();
    x.part = n.part;
    x.measure = n.measure;
    x.staff = n.staff;
    x.midi = -1;
    if (n.pitch) {
      x.alter = n.pitch->alter;
      x.step = n.pitch->step;
      x.octave = n.pitch->octave;
      x.midi = n.pitch->midi();
    }
    x.is_rest = n.isRest;
    x.is_chord = n.isChord;
    x.is_grace = n.isGrace;
    x.tied_to = n.tiedTo;
    x.onset_numerator = n.onset.numerator();
    x.onset_denominator = n.onset.denominator();
    *out = x;
    return 1;
  });
}

int32_t ismel_score_set_pitch(ismel_score* score, int32_t note,
                              int32_t step, double alter, int32_t octave,
                              int32_t* result) {
  return editPitch(score, note, step, alter, octave, result, &Score::setPitch);
}

int32_t ismel_score_delete_note(ismel_score* score, int32_t note,
                                int32_t* result) {
  return edit(score, result, [&](Score& s) { return s.deleteNote(note); });
}

int32_t ismel_score_rest_to_note(ismel_score* score, int32_t note,
                                 int32_t step, double alter, int32_t octave,
                                 int32_t* result) {
  return editPitch(score, note, step, alter, octave, result,
                   &Score::restToNote);
}

int32_t ismel_score_add_to_chord(ismel_score* score, int32_t note,
                                 int32_t step, double alter, int32_t octave,
                                 int32_t* result) {
  return editPitch(score, note, step, alter, octave, result,
                   &Score::addToChord);
}

ismel_layout* ismel_layout_create(
    const ismel_score* score, const ismel_layout_options* options) {
  return guarded<ismel_layout*>(nullptr, [&] {
    LayoutOptions o;
    o.width = options->width;
    if (const auto* p = options->page) {
      o.page = PageSize{p->width, p->height, p->left,
                        p->top,   p->right,  p->bottom};
    }
    o.pageNumbers = options->page_numbers != 0;
    if (options->parts) {
      for (int32_t k = 0; k < options->part_count; ++k) {
        o.parts.push_back(options->parts[k] != 0);
      }
    }
    o.fileBreaks = options->file_breaks != 0;
    o.title = options->title != 0;
    o.composer = options->composer != 0;
    if (options->title_size > 0) o.titleSize = options->title_size;
    o.partNames = options->part_names != 0;
    o.measureNumbers =
        options->measure_numbers == 0   ? MeasureNumbers::none
        : options->measure_numbers == 2 ? MeasureNumbers::ofMeasures
                                        : MeasureNumbers::ofSystems;
    if (options->lyric_scale > 0) o.lyricScale = options->lyric_scale;
    if (options->solfege) {
      o.solfege.assign(options->solfege, options->solfege + kSolfegeCount);
    }
    if (options->lyric_text) {
      o.lyricText = [options](NoteId note, int lyric, std::string_view text)
          -> std::optional<std::string> {
        const char* other =
            options->lyric_text(options->context, note, lyric, text.data(),
                                i(text.size()));
        return other ? std::optional<std::string>(other) : std::nullopt;
      };
    }
    if (options->measure_text) {
      o.measureText = [options](std::string_view text, TextStyle style,
                                double size) {
        return options->measure_text(options->context, text.data(),
                                     i(text.size()), styleOf(style),
                                     size);
      };
    }
    auto made = std::make_unique<ismel_layout>();
    Layout layout = layOut(score->score, o);
    fill(*made, layout);
    made->places.notes = std::move(layout.notes);
    made->places.systems = std::move(layout.systems);
    return made.release();
  });
}

void ismel_layout_free(ismel_layout* layout) { delete layout; }

const ismel_layout_items* ismel_layout_get_items(
    const ismel_layout* layout) {
  return &layout->items;
}

int32_t ismel_layout_note_at(const ismel_layout* layout, double x,
                             double y, double reach) {
  return layout->places.noteAt(x, y, reach);
}

int32_t ismel_layout_place_of(const ismel_layout* layout, int32_t measure,
                              double at, double* x) {
  const Place place = layout->places.placeOf(measure, at);
  *x = place.x;
  return place.system;
}

int32_t ismel_layout_time_at(const ismel_layout* layout, double x,
                             double y, double* at) {
  const ScoreTime time = layout->places.timeAt(x, y);
  *at = time.at;
  return time.measure;
}

int32_t ismel_glyph_box(uint32_t code, double* box) {
  for (const Glyph* g : glyphs::all) {
    if (g->code != code) continue;
    box[0] = g->left;
    box[1] = g->top;
    box[2] = g->right;
    box[3] = g->bottom;
    return 1;
  }
  return 0;
}
