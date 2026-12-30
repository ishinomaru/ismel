#include <algorithm>
#include <cmath>
#include <cstring>

#include "ismel/c_api.h"
#include "scores.h"

namespace {

double measure(void* context, const char* text, int32_t length, int32_t style,
               double size) {
  auto& seen = *static_cast<std::vector<std::string>*>(context);
  seen.push_back(std::to_string(style) + " " +
                 std::string(text, static_cast<size_t>(length)));
  return length * size;
}

const char* with_mark(void*, int32_t note, int32_t lyric, const char* text,
                        int32_t length) {
  static std::string out;
  if (note != 0 || lyric != 0) return nullptr;
  out.assign(text, static_cast<size_t>(length));
  out += "!";
  return out.c_str();
}

std::string taken(char* text) {
  const std::string out = text ? text : "null";
  ismel_string_free(text);
  return out;
}

}  // namespace

int main() {
  char error[8] = "";
  CHECK(!ismel_score_parse("<a/>", 4, error, sizeof error));
  CHECK(error[0] != 0);
  CHECK(std::strlen(error) < sizeof error);
  CHECK(!ismel_score_parse("", 0, nullptr, 0));

  N first = note("C#5", "2");
  first.lyric = "la";
  const std::string xml =
      score({first + note("", "2"), note("G4", "4", "half")}).toXml();
  ismel_score* s = ismel_score_parse(
      xml.data(), static_cast<int64_t>(xml.size()), error, sizeof error);
  CHECK(s != nullptr);
  if (!s) return report();
  CHECK_EQ(ismel_score_part_count(s), 1);
  CHECK_EQ(std::string(ismel_score_part_name(s, 0)), "Soprano");
  CHECK_EQ(std::string(ismel_score_part_name(s, 1)), "");
  CHECK_EQ(ismel_score_part_staves(s, 0), 1);
  CHECK_EQ(ismel_score_part_staves(s, 1), 0);
  CHECK_EQ(ismel_score_measure_count(s), 2);
  CHECK_EQ(ismel_score_note_count(s), 3);
  int64_t length = 0;
  char* playback = ismel_score_playback(s, &length);
  CHECK(playback && std::strlen(playback) == static_cast<size_t>(length));
  CHECK(playback && std::strstr(playback, "\"text\":\"la\""));
  ismel_string_free(playback);
  CHECK(!ismel_score_unroll(s));
  CHECK_EQ(ismel_score_source_measure(s, 1), 1);
  CHECK_EQ(ismel_score_source_note(s, 2), 2);
  CHECK_EQ(ismel_score_source_note(s, 3), -1);
  CHECK_EQ(ismel_score_pass(s, 0), 1);
  CHECK_EQ(std::string(ismel_score_source_verse(s, 0, 0)), "");
  ismel_note n;
  CHECK_EQ(ismel_score_note(s, 3, &n), 0);
  CHECK_EQ(ismel_score_note(s, 0, &n), 1);
  CHECK_EQ(n.step, 'C');
  CHECK_EQ(n.alter, 1.0);
  CHECK_EQ(n.octave, 5);
  CHECK_EQ(n.midi, 73);
  CHECK_EQ(ismel_score_note(s, 2, &n), 1);
  CHECK_EQ(n.start, 0.5);
  CHECK_EQ(n.measure, 1);
  CHECK_EQ(n.onset_numerator, 0);
  CHECK_EQ(ismel_score_note(s, 1, &n), 1);
  CHECK_EQ(n.onset_numerator, 1);
  CHECK_EQ(n.onset_denominator, 4);
  int32_t beats = 0, beat_type = 0;
  CHECK_EQ(ismel_score_time_signature(s, 2, &beats, &beat_type), 0);
  CHECK_EQ(ismel_score_time_signature(s, -1, &beats, &beat_type), 0);
  CHECK_EQ(beats, 0);
  CHECK_EQ(ismel_score_time_signature(s, 1, &beats, &beat_type), 1);
  CHECK_EQ(beats, 2);
  CHECK_EQ(beat_type, 4);
  CHECK_EQ(taken(ismel_score_title(s)), "");
  const std::string titled =
      "<score-partwise><work><work-title> A </work-title></work>"
      "<movement-title>B</movement-title><identification>"
      "<creator type=\"lyricist\">L</creator>"
      "<creator type=\"composer\">C</creator></identification>"
      "<part-list><score-part id=\"P\"><part-name/></score-part></part-list>"
      "<part id=\"P\"><measure><attributes><time><beats>2</beats>"
      "<beat-type>4</beat-type><beats>3</beats><beat-type>8</beat-type></time>"
      "</attributes></measure><measure/></part></score-partwise>";
  ismel_score* t2 = ismel_score_parse(
      titled.data(), static_cast<int64_t>(titled.size()), nullptr, 0);
  CHECK(t2 != nullptr);
  if (!t2) return report();
  CHECK_EQ(taken(ismel_score_title(t2)), "A");
  CHECK_EQ(taken(ismel_score_composer(t2)), "C");
  CHECK_EQ(ismel_score_time_signature(t2, 1, &beats, &beat_type), 1);
  CHECK_EQ(beats, 7);
  CHECK_EQ(beat_type, 8);
  ismel_score_free(t2);

  std::vector<std::string> measured;
  const uint8_t shown[] = {1};
  ismel_layout_options o{};
  o.width = 80;
  o.parts = shown;
  o.part_count = 1;
  o.measure_text = measure;
  o.context = &measured;
  ismel_layout* l = ismel_layout_create(s, &o);
  CHECK(l != nullptr);
  if (!l) return report();
  CHECK_EQ(measured.at(0), "4 la");
  const ismel_layout_items& items = *ismel_layout_get_items(l);
  CHECK_EQ(items.system_count, 1);
  CHECK_EQ(items.staff_count, 1);
  CHECK_EQ(items.measure_count, 2);
  CHECK_EQ(items.note_count, 3);
  CHECK_EQ(items.text_count, 1);
  const ismel_text& t = items.texts[0];
  CHECK_EQ(std::string(items.characters + t.start,
                       static_cast<size_t>(t.length)),
           "la");
  CHECK_EQ(t.style, ISMEL_LYRIC);
  const ismel_note_box& box = items.notes[0];
  CHECK_EQ(ismel_layout_note_at(l, box.x + 0.5, box.y + 0.5, 0), box.note);
  CHECK_EQ(ismel_layout_note_at(l, -50, -50, 1), -1);
  CHECK_EQ(ismel_score_measure_length(s, 1), 0.5);
  CHECK_EQ(ismel_score_measure_length(s, 2), 0.0);
  CHECK_EQ(ismel_score_measure_start(s, -1), 0.0);
  CHECK_EQ(ismel_score_measure_start(s, 1), 0.5);
  CHECK_EQ(ismel_score_measure_start(s, 2), 1.0);
  CHECK_EQ(ismel_score_measure_start(s, 9), 1.0);
  double x = 0, at = 0;
  CHECK_EQ(ismel_layout_place_of(l, 1, 0, &x), 0);
  CHECK(std::abs(x - items.notes[2].x) < 0.01);
  CHECK_EQ(ismel_layout_place_of(l, 2, 0, &x), -1);
  CHECK_EQ(ismel_layout_time_at(l, items.notes[2].x + 0.01, 0, &at), 1);
  CHECK(at >= 0 && at < 0.1);
  double covers[4] = {};
  CHECK_EQ(ismel_glyph_box(0xE0A4, covers), 1);  // A black head.
  CHECK(covers[0] == 0 && covers[1] == -0.5);
  CHECK(covers[2] == 1.18 && covers[3] == 0.5);
  CHECK_EQ(ismel_glyph_box('A', covers), 0);

  int32_t made = 9;
  CHECK_EQ(ismel_score_set_pitch(s, 0, 'H', 0, 4, &made),
           ISMEL_BAD_PITCH);
  CHECK_EQ(ismel_score_set_pitch(s, 1, 'D', 0, 4, &made), ISMEL_IS_REST);
  CHECK_EQ(ismel_score_rest_to_note(s, 1, 'D', 0, 4, &made), ISMEL_OK);
  CHECK_EQ(made, 1);
  CHECK_EQ(ismel_score_add_to_chord(s, 1, 'F', 0, 4, &made), ISMEL_OK);
  CHECK_EQ(ismel_score_note_count(s), 4);
  CHECK_EQ(ismel_score_delete_note(s, made, nullptr), ISMEL_OK);
  CHECK_EQ(ismel_score_set_pitch(s, 0, 'E', -1, 5, &made), ISMEL_OK);
  length = 0;
  char* written = ismel_score_xml(s, &length);
  CHECK_EQ(static_cast<int64_t>(std::strlen(written)), length);
  CHECK_EQ(keys(parsed(written)), "75 62 67");
  ismel_string_free(written);

  ismel_layout_options shown_as{};
  shown_as.lyric_text = with_mark;
  ismel_layout* other = ismel_layout_create(s, &shown_as);
  CHECK(other != nullptr);
  if (other) {
    const auto& all = *ismel_layout_get_items(other);
    CHECK_EQ(std::string(all.characters, static_cast<size_t>(all.character_count)),
             "la!");
  }
  ismel_layout_free(other);

  // The layout is still that of the score it was made from.
  ismel_score_free(s);
  CHECK_EQ(items.note_count, 3);
  CHECK_EQ(ismel_layout_note_at(l, box.x + 0.5, box.y + 0.5, 0), box.note);
  ismel_layout_free(l);
  ismel_layout_free(nullptr);
  ismel_score_free(nullptr);

  const auto repeated = [] {
    std::string words = note("C5", "4", "half");
    words.insert(words.rfind("</note>"),
                 "<lyric number=\"1\"><text>a</text></lyric>"
                 "<lyric number=\"2\"><text>b</text></lyric>");
    return score({words + "<barline><repeat direction=\"backward\"/></barline>",
                  note("D5", "4", "half")})
        .toXml();
  };
  const std::string again = repeated();
  ismel_score* r = ismel_score_parse(
      again.data(), static_cast<int64_t>(again.size()), nullptr, 0);
  CHECK_EQ(std::string(ismel_score_lyric_verse(r, 0, 1)), "2");
  CHECK_EQ(std::string(ismel_score_lyric_verse(r, 0, 2)), "");
  CHECK_EQ(std::string(ismel_score_lyric_verse(r, 9, 0)), "");
  CHECK_EQ(std::string(ismel_score_lyric_verse(r, 0, -1)), "");
  ismel_page_size paper{};
  CHECK_EQ(ismel_score_page_size(r, &paper), 0);
  CHECK(std::abs(paper.width - 119.05) < 0.01);
  ismel_layout_options paged{};
  paged.page = &paper;
  paged.page_numbers = 1;
  ismel_layout* leaf = ismel_layout_create(r, &paged);
  CHECK(leaf != nullptr);
  if (leaf) {
    const auto& all = *ismel_layout_get_items(leaf);
    CHECK_EQ(all.page_count, 1);
    CHECK_EQ(all.held_count, 0);
    CHECK(std::abs(all.height - 168.37) < 0.01);
    CHECK_EQ(all.staves[0].height, 4.f);
    std::vector<int32_t> which;
    for (int32_t k = 0; k < all.text_count; ++k) {
      if (all.texts[k].style == ISMEL_LYRIC) which.push_back(all.texts[k].lyric);
      if (all.texts[k].style == ISMEL_PAGE_NUMBER) {
        CHECK_EQ(all.texts[k].lyric, -1);
        which.push_back(9);
      }
    }
    std::sort(which.begin(), which.end());
    CHECK(which == std::vector<int32_t>({0, 1, 9}));
  }
  ismel_layout_free(leaf);
  paged = {};
  leaf = ismel_layout_create(r, &paged);
  if (leaf) {
    const auto& all = *ismel_layout_get_items(leaf);
    CHECK_EQ(all.page_count, 0);
    CHECK_EQ(all.held_count, 1);
    CHECK_EQ(all.held_glyph_count, 1);
  }
  ismel_layout_free(leaf);
  ismel_score* u = ismel_score_unroll(r);
  ismel_score_free(r);
  CHECK(u != nullptr);
  if (!u) return report();
  CHECK_EQ(ismel_score_measure_count(u), 3);
  CHECK_EQ(ismel_score_source_measure(u, 1), 0);
  CHECK_EQ(ismel_score_source_measure(u, 2), 1);
  CHECK_EQ(ismel_score_source_measure(u, 3), -1);
  CHECK_EQ(ismel_score_pass(u, 1), 2);
  CHECK_EQ(ismel_score_source_note(u, 2), 1);
  CHECK_EQ(std::string(ismel_score_source_verse(u, 1, 0)), "2");
  CHECK_EQ(std::string(ismel_score_source_verse(u, 1, 1)), "");
  ismel_score* up = ismel_score_transpose(u, 2, 0);
  ismel_score_free(u);
  CHECK(up != nullptr);
  if (!up) return report();
  CHECK_EQ(ismel_score_source_measure(up, 2), 1);
  CHECK_EQ(ismel_score_pass(up, 1), 2);
  CHECK_EQ(std::string(ismel_score_source_verse(up, 1, 0)), "2");
  ismel_note moved{};
  CHECK(ismel_score_note(up, 0, &moved));
  CHECK_EQ(moved.midi, 74);
  std::vector<const char*> syllables(35, "do");
  ismel_layout_options sung{};
  sung.solfege = syllables.data();
  sung.lyric_scale = 2;
  ismel_layout* named = ismel_layout_create(up, &sung);
  CHECK(named != nullptr);
  int found = 0;
  if (named) {
    const auto& all = *ismel_layout_get_items(named);
    for (int32_t k = 0; k < all.text_count; ++k) {
      if (all.texts[k].style != ISMEL_SOLFEGE) continue;
      ++found;
      CHECK(std::abs(all.texts[k].size - 4.6) < 0.01);
    }
  }
  CHECK_EQ(found, 3);
  ismel_layout_free(named);
  ismel_score_free(up);
  return report();
}
