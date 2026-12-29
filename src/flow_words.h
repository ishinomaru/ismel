#pragma once

#include <string>
#include <vector>

#include "ismel/playback.h"
#include "score_impl.h"

namespace ismel {

/// Lower case, for ASCII.
std::string lower(std::string s);

/// Words that send the reader elsewhere, or that one is sent to: "D.C. al Fine",
/// "D.S.", "Fine", "To Coda".
enum class FlowWords { none, daCapo, dalSegno, fine, toCoda };
FlowWords flowWordsOf(const std::string& text);

/// Such words in a <direction>. They may be in pieces, and the last a coda
/// sign: "To" before one, or "D.S. al".
struct FlowSign {
  FlowWords kind = FlowWords::none;
  std::string text;
  std::vector<pugi::xml_node> pieces;  // The <words>, and that <coda>.
};
std::vector<FlowSign> flowSignsOf(pugi::xml_node direction);

/// What of playbackOf() stands around the notes: the flow and order, tempos,
/// swings and such.
Playback flowOf(const Score::Impl& score);

/// Verse labels in order: "2" before "10", and "part1verse2" before
/// "part1verse10".
bool verseBefore(const std::string& a, const std::string& b);

}  // namespace ismel
