"""Writes src/glyphs.h: the code points and metrics of the glyphs the layout
uses, from Bravura's metadata and SMuFL's glyph names.

    python make_glyphs.py <Bravura.json> <glyphnames.json> <output>

Both are in the Bravura 1.482 and SMuFL repositories
(steinbergmedia/bravura redist/, w3c/smufl metadata/).
"""

import json
import sys

GLYPHS = """
gClef gClef8vb gClef8va gClef15mb gClef15ma fClef fClef8vb fClef8va fClef15mb
fClef15ma cClef cClef8vb unpitchedPercussionClef1 6stringTabClef 4stringTabClef
timeSig0 timeSig1 timeSig2 timeSig3 timeSig4 timeSig5 timeSig6 timeSig7
timeSig8 timeSig9 timeSigCommon timeSigCutCommon timeSigPlus
noteheadDoubleWhole noteheadWhole noteheadHalf noteheadBlack
noteheadXWhole noteheadXHalf noteheadXBlack
noteheadDiamondWhole noteheadDiamondHalf noteheadDiamondBlack
noteheadTriangleUpWhole noteheadTriangleUpHalf noteheadTriangleUpBlack
noteheadSlashWhiteWhole noteheadSlashWhiteHalf noteheadSlashHorizontalEnds
noteheadCircleX noteheadSquareWhite noteheadSquareBlack
noteheadParenthesisLeft noteheadParenthesisRight
flag8thUp flag8thDown flag16thUp flag16thDown flag32ndUp flag32ndDown
flag64thUp flag64thDown flag128thUp flag128thDown flag256thUp flag256thDown
flag512thUp flag512thDown flag1024thUp flag1024thDown
accidentalFlat accidentalNatural accidentalSharp accidentalDoubleSharp
accidentalDoubleFlat accidentalTripleSharp accidentalTripleFlat
accidentalQuarterToneFlatStein accidentalThreeQuarterTonesFlatZimmermann
accidentalQuarterToneSharpStein accidentalThreeQuarterTonesSharpStein
accidentalParensLeft accidentalParensRight
restMaxima restLonga restDoubleWhole restWhole restHalf restQuarter rest8th
rest16th rest32nd rest64th rest128th rest256th rest512th rest1024th
augmentationDot repeatDot
articAccentAbove articAccentBelow articStaccatoAbove articStaccatoBelow
articTenutoAbove articTenutoBelow articMarcatoAbove articMarcatoBelow
articStaccatissimoAbove articStaccatissimoBelow
articTenutoStaccatoAbove articTenutoStaccatoBelow
articSoftAccentAbove articSoftAccentBelow
fermataAbove fermataBelow breathMarkComma caesura
ornamentTrill ornamentTurn ornamentTurnInverted ornamentMordent
ornamentShortTrill wiggleTrill
stringsUpBow stringsDownBow stringsHarmonic stringsThumbPosition
brassMuteClosed pluckedSnapPizzicatoAbove
fingering0 fingering1 fingering2 fingering3 fingering4 fingering5 fingering6
fingering7 fingering8 fingering9 fingeringPLower fingeringILower
fingeringMLower fingeringALower
guitarString0 guitarString1 guitarString2 guitarString3 guitarString4
guitarString5 guitarString6 guitarString7 guitarString8 guitarString9
keyboardPedalPed keyboardPedalUp
repeat1Bar repeat2Bars repeat4Bars
tremolo1 tremolo2 tremolo3 tremolo4 tremolo5
dynamicPiano dynamicMezzo dynamicForte dynamicRinforzando dynamicSforzando
dynamicZ dynamicNiente
segno coda
tuplet0 tuplet1 tuplet2 tuplet3 tuplet4 tuplet5 tuplet6 tuplet7 tuplet8
tuplet9
metNoteDoubleWhole metNoteWhole metNoteHalfUp metNoteQuarterUp metNote8thUp
metNote16thUp metNote32ndUp metNote64thUp metNote128thUp metNote256thUp
metNote512thUp metNote1024thUp metAugmentationDot
ottavaAlta ottavaBassaVb quindicesimaAlta quindicesimaBassaMb
brace bracketTop bracketBottom arrowheadBlackUp arrowheadBlackDown
""".split()


def main(metadata_path, names_path, out_path):
    with open(metadata_path, encoding="utf-8") as f:
        meta = json.load(f)
    with open(names_path, encoding="utf-8") as f:
        names = json.load(f)

    def number(v):
        return repr(round(float(v), 4))

    rows, fields = [], []
    for name in GLYPHS:
        box = meta["glyphBBoxes"][name]
        anchors = meta["glyphsWithAnchors"].get(name, {})
        up = anchors.get("stemUpSE") or anchors.get("stemUpNW") or [0, 0]
        down = anchors.get("stemDownNW") or anchors.get("stemDownSW") or [0, 0]
        # The y axis points down here, and up in the font.
        values = [
            meta["glyphAdvanceWidths"][name],
            box["bBoxSW"][0], -box["bBoxNE"][1],
            box["bBoxNE"][0], -box["bBoxSW"][1],
            up[0], -up[1], down[0], -down[1],
        ]
        code = names[name]["codepoint"].replace("U+", "0x")
        field = {"6stringTabClef": "tabClef", "4stringTabClef": "tabClef4"}.get(
            name, name)
        text = ", ".join(number(v) for v in values)
        rows.append(f"inline constexpr Glyph {field}{{{code}, {text}}};")
        fields.append(field)

    defaults = []
    for key, value in meta["engravingDefaults"].items():
        if isinstance(value, (int, float)):
            defaults.append(f"inline constexpr double {key} = {number(value)};")

    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(f"""#pragma once

// Made by tools/make_glyphs.py from Bravura {meta["fontVersion"]}. Do not edit.
//
// In staff spaces, with the y axis pointing down.

namespace ismel {{

struct Glyph {{
  char32_t code;
  double advance;
  double left, top, right, bottom;  // What it covers around its origin.
  double stemUpX, stemUpY;          // Where a stem, or a flag, attaches.
  double stemDownX, stemDownY;
}};

namespace glyphs {{

""")
        f.write("\n".join(rows))
        f.write("\n\ninline constexpr const Glyph* all[] = {\n    ")
        f.write(",\n    ".join(f"&{field}" for field in fields))
        f.write("};\n\n}  // namespace glyphs\n\n")
        f.write("/// The font's recommended line widths and distances.\n")
        f.write("namespace engraving {\n\n")
        f.write("\n".join(defaults))
        f.write("\n\n}  // namespace engraving\n}  // namespace ismel\n")


main(*sys.argv[1:])
