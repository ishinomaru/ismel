// Draws a score as an SVG, to look at what the layout makes of it.
//
//   render_svg <score.musicxml> <out.svg> [width in staff spaces] [font URL]
//
// The music font is loaded by the viewer from the URL, relative to the SVG.

#include <chrono>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>

#include "ismel/layout.h"

using namespace ismel;

namespace {

constexpr double kScale = 10;  // Pixels to a staff space.

std::string escaped(const std::string& s) {
  std::string out;
  for (const char c : s) {
    switch (c) {
      case '&': out += "&amp;"; break;
      case '<': out += "&lt;"; break;
      default: out += c;
    }
  }
  return out;
}

const char* attributesOf(TextStyle style) {
  switch (style) {
    case TextStyle::words: return " font-style=\"italic\"";
    case TextStyle::tempo:
    case TextStyle::rehearsal: return " font-weight=\"bold\"";
    case TextStyle::fret: return " style=\"font-family:sans-serif\"";
    default: return "";
  }
}

void write(std::ostream& out, const Layout& l, const std::string& font) {
  const double margin = 2;
  out << "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\""
      << (l.width + 2 * margin) * kScale << "\" height=\""
      << (l.height + 2 * margin) * kScale << "\" viewBox=\"" << -margin << " "
      << -margin << " " << l.width + 2 * margin << " " << l.height + 2 * margin
      << "\">\n<style>@font-face{font-family:Bravura;src:url(" << font
      << ")}.g{font-family:Bravura}text{font-family:serif}</style>\n"
      << "<rect x=\"" << -margin << "\" y=\"" << -margin
      << "\" width=\"100%\" height=\"100%\" fill=\"white\"/>\n";
  for (const LineItem& i : l.lines) {
    out << "<path d=\"M" << i.x1 << " " << i.y1 << "L" << i.x2 << " " << i.y2
        << "\" stroke=\"black\" stroke-width=\"" << i.width << "\"";
    if (i.dash > 0) out << " stroke-dasharray=\"" << i.dash << "\"";
    out << "/>\n";
  }
  for (const BeamItem& b : l.beams) {
    const double h = b.height / 2;
    out << "<path d=\"M" << b.x1 << " " << b.y1 - h << "L" << b.x2 << " "
        << b.y2 - h << "V" << b.y2 + h << "L" << b.x1 << " " << b.y1 + h
        << "Z\"/>\n";
  }
  for (const CurveItem& c : l.curves) {
    // There and back, apart in the middle.
    const double d = (c.middleWidth - c.endWidth) * 2 / 3;
    out << "<path d=\"M" << c.x1 << " " << c.y1 << "C" << c.x2 << " "
        << c.y2 - d << " " << c.x3 << " " << c.y3 - d << " " << c.x4 << " "
        << c.y4 << "C" << c.x3 << " " << c.y3 + d << " " << c.x2 << " "
        << c.y2 + d << " " << c.x1 << " " << c.y1
        << "Z\" stroke=\"black\" stroke-linejoin=\"round\" stroke-width=\""
        << c.endWidth << "\"/>\n";
  }
  for (const GlyphItem& g : l.glyphs) {
    out << "<text class=\"g\" x=\"" << g.x << "\" y=\"" << g.y
        << "\" font-size=\"" << 4 * g.scale << "\">&#"
        << static_cast<unsigned long>(g.code) << ";</text>\n";
  }
  for (const TextItem& t : l.texts) {
    out << "<text x=\"" << t.x << "\" y=\"" << t.y << "\" font-size=\""
        << t.size << "\"" << attributesOf(t.style) << " textLength=\""
        << t.width << "\" lengthAdjust=\"spacingAndGlyphs\">" << escaped(t.text)
        << "</text>\n";
  }
  out << "</svg>\n";
}

}  // namespace

int main(int argc, char** argv) try {
  if (argc < 3) {
    std::cerr << "render_svg <score.musicxml> <out.svg> [width] [font URL]\n";
    return 2;
  }
  std::ifstream in(argv[1], std::ios::binary);
  const std::string xml{std::istreambuf_iterator<char>(in), {}};
  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  std::string error;
  const auto score = Score::parse(xml, &error);
  if (!score) {
    std::cerr << argv[1] << ": " << error << "\n";
    return 1;
  }
  const auto read = Clock::now();
  LayoutOptions options;
  if (argc > 3) options.width = std::stod(argv[3]);
  const Layout layout = layOut(*score, options);
  const auto done = Clock::now();
  std::ofstream out(argv[2], std::ios::binary);
  write(out, layout, argc > 4 ? argv[4] : "Bravura.otf");
  const auto ms = [](auto a, auto b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
  };
  std::printf("%zu notes, %zu systems: read %.1f ms, laid out %.1f ms\n",
              score->notes().size(), layout.systems.size(), ms(start, read),
              ms(read, done));
  return out ? 0 : 1;
} catch (const std::exception& e) {
  std::cerr << e.what() << "\n";
  return 1;
}
