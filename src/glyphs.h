#pragma once

// Made by tools/make_glyphs.py from Bravura 1.482. Do not edit.
//
// In staff spaces, with the y axis pointing down.

namespace ismel {

struct Glyph {
  char32_t code;
  double advance;
  double left, top, right, bottom;  // What it covers around its origin.
  double stemUpX, stemUpY;          // Where a stem, or a flag, attaches.
  double stemDownX, stemDownY;
};

namespace glyphs {

inline constexpr Glyph gClef{0xE050, 2.684, 0.0, -4.392, 2.684, 2.632, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph gClef8vb{0xE052, 2.656, 0.0, -4.392, 2.684, 3.512, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph gClef8va{0xE053, 2.684, 0.0, -5.28, 2.684, 2.632, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph gClef15mb{0xE051, 2.684, 0.0, -4.392, 2.684, 3.524, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph gClef15ma{0xE054, 2.684, 0.0, -5.276, 2.684, 2.632, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fClef{0xE062, 2.736, -0.02, -1.048, 2.736, 2.54, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fClef8vb{0xE064, 2.736, -0.02, -1.048, 2.736, 2.976, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fClef8va{0xE065, 2.736, -0.02, -1.98, 2.736, 2.54, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fClef15mb{0xE063, 2.736, -0.02, -1.048, 2.736, 2.968, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fClef15ma{0xE066, 2.736, -0.02, -1.984, 2.736, 2.54, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph cClef{0xE05C, 2.796, 0.0, -2.024, 2.796, 2.024, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph cClef8vb{0xE05D, 2.796, 0.0, -2.024, 2.796, 2.964, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph unpitchedPercussionClef1{0xE069, 1.528, 0.0, -1.0, 1.528, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tabClef{0xE06D, 1.636, -0.012, -3.056, 1.632, 2.992, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tabClef4{0xE06E, 1.084, -0.012, -2.016, 1.088, 2.032, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig0{0xE080, 1.88, 0.08, -1.004, 1.8, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig1{0xE081, 1.336, 0.08, -1.004, 1.256, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig2{0xE082, 1.784, 0.08, -1.016, 1.704, 1.028, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig3{0xE083, 1.684, 0.08, -0.996, 1.604, 1.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig4{0xE084, 1.88, 0.08, -1.004, 1.8, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig5{0xE085, 1.612, 0.08, -0.984, 1.532, 1.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig6{0xE086, 1.736, 0.08, -1.004, 1.656, 0.996, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig7{0xE087, 1.764, 0.08, -0.996, 1.684, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig8{0xE088, 1.744, 0.08, -1.036, 1.664, 1.036, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSig9{0xE089, 1.736, 0.08, -1.004, 1.656, 0.996, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSigCommon{0xE08A, 1.696, 0.02, -1.004, 1.696, 0.996, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSigCutCommon{0xE08B, 1.668, 0.0, -1.444, 1.672, 1.436, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph timeSigPlus{0xE08C, 2.0, -0.004, -1.0, 1.996, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph noteheadDoubleWhole{0xE0A0, 2.396, 0.0, -0.62, 2.396, 0.62, 2.036, -0.004, 0.36, -0.004};
inline constexpr Glyph noteheadWhole{0xE0A2, 1.688, 0.0, -0.5, 1.688, 0.5, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph noteheadHalf{0xE0A3, 1.18, 0.0, -0.5, 1.18, 0.5, 1.18, -0.168, 0.0, 0.168};
inline constexpr Glyph noteheadBlack{0xE0A4, 1.18, 0.0, -0.5, 1.18, 0.5, 1.18, -0.168, 0.0, 0.168};
inline constexpr Glyph noteheadXWhole{0xE0A7, 1.508, 0.0, -0.5, 1.508, 0.5, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph noteheadXHalf{0xE0A8, 1.336, 0.0, -0.5, 1.336, 0.5, 1.336, -0.412, 0.0, 0.412};
inline constexpr Glyph noteheadXBlack{0xE0A9, 1.16, 0.0, -0.5, 1.16, 0.5, 1.16, -0.444, 0.0, 0.44};
inline constexpr Glyph noteheadDiamondWhole{0xE0D8, 1.664, 0.001, -0.564, 1.666, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph noteheadDiamondHalf{0xE0D9, 0.98, 0.0, -0.564, 0.98, 0.564, 0.9782, -0.0, 0.0, -0.0};
inline constexpr Glyph noteheadDiamondBlack{0xE0DB, 0.98, 0.0, -0.564, 0.98, 0.564, 0.9782, -0.0, 0.0, -0.0};
inline constexpr Glyph noteheadTriangleUpWhole{0xE0BB, 1.276, 0.0, -0.5, 1.276, 0.5, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph noteheadTriangleUpHalf{0xE0BC, 1.14, 0.0, -0.5, 1.14, 0.5, 1.14, 0.46, 0.0, 0.46};
inline constexpr Glyph noteheadTriangleUpBlack{0xE0BE, 1.172, 0.0, -0.5, 1.172, 0.5, 1.172, 0.5, 0.0, 0.5};
inline constexpr Glyph noteheadSlashWhiteWhole{0xE102, 3.92, 0.0, -1.0, 3.92, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph noteheadSlashWhiteHalf{0xE103, 3.12, 0.0, -1.0, 3.12, 1.0, 3.12, -1.0, 0.0, 1.0};
inline constexpr Glyph noteheadSlashHorizontalEnds{0xE101, 2.124, 0.0, -1.0, 2.12, 1.0, 2.12, -1.0, 0.0, 1.0};
inline constexpr Glyph noteheadCircleX{0xE0B3, 0.996, 0.0, -0.5, 0.996, 0.5, 0.996, -0.0, 0.0, -0.0};
inline constexpr Glyph noteheadSquareWhite{0xE0B8, 1.252, 0.0, -0.5, 1.252, 0.5, 1.252, -0.5, 0.0, 0.5};
inline constexpr Glyph noteheadSquareBlack{0xE0B9, 1.252, 0.0, -0.5, 1.252, 0.5, 1.252, -0.5, 0.0, 0.5};
inline constexpr Glyph noteheadParenthesisLeft{0xE0F5, 0.292, 0.0, -0.724, 0.436, 0.724, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph noteheadParenthesisRight{0xE0F6, 0.292, -0.144, -0.724, 0.292, 0.724, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph flag8thUp{0xE240, 1.056, 0.0, -0.036, 1.056, 3.24, 0.0, 0.04, 0.0, 0.0};
inline constexpr Glyph flag8thDown{0xE241, 1.224, 0.0, -3.232, 1.224, 0.056, 0.0, 0.0, 0.0, -0.132};
inline constexpr Glyph flag16thUp{0xE242, 1.116, 0.0, -0.008, 1.116, 3.252, 0.0, 0.088, 0.0, 0.0};
inline constexpr Glyph flag16thDown{0xE243, 1.168, 0.0, -3.248, 1.164, 0.036, 0.0, 0.0, 0.0, -0.128};
inline constexpr Glyph flag32ndUp{0xE244, 1.048, 0.0, -0.596, 1.044, 3.248, 0.0, -0.376, 0.0, 0.0};
inline constexpr Glyph flag32ndDown{0xE245, 1.096, 0.0, -3.248, 1.092, 0.688, 0.0, 0.0, 0.0, 0.448};
inline constexpr Glyph flag64thUp{0xE246, 1.048, 0.0, -1.388, 1.044, 3.248, 0.0, -1.172, 0.0, 0.0};
inline constexpr Glyph flag64thDown{0xE247, 1.1, 0.0, -3.248, 1.092, 1.504, 0.0, 0.0, 0.0, 1.244};
inline constexpr Glyph flag128thUp{0xE248, 1.036, 0.0, -2.132, 1.044, 3.248, 0.0, -1.9, 0.0, 0.0};
inline constexpr Glyph flag128thDown{0xE249, 1.1, 0.0, -3.248, 1.092, 2.32, 0.0, 0.0, 0.0, 2.076};
inline constexpr Glyph flag256thUp{0xE24A, 1.072, 0.0, -2.816, 1.056, 3.248, 0.0, -2.592, 0.0, 0.0};
inline constexpr Glyph flag256thDown{0xE24B, 1.204, 0.0, -3.252, 1.196, 3.004, 0.0, 0.0, 0.0, 2.812};
inline constexpr Glyph flag512thUp{0xE24C, 1.072, 0.0, -3.564, 1.06, 3.248, 0.0, -3.324, 0.0, 0.0};
inline constexpr Glyph flag512thDown{0xE24D, 1.204, 0.0, -3.248, 1.2, 3.756, 0.0, 0.0, 0.0, 3.608};
inline constexpr Glyph flag1024thUp{0xE24E, 1.088, 0.0, -4.316, 1.06, 3.248, 0.0, -4.064, 0.0, 0.0};
inline constexpr Glyph flag1024thDown{0xE24F, 1.24, 0.0, -2.972, 1.204, 4.808, 0.0, 0.0, 0.0, 4.684};
inline constexpr Glyph accidentalFlat{0xE260, 0.904, 0.0, -1.756, 0.904, 0.7, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalNatural{0xE261, 0.672, 0.0, -1.364, 0.672, 1.34, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalSharp{0xE262, 0.996, 0.0, -1.4, 0.996, 1.392, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalDoubleSharp{0xE263, 1.0, 0.0, -0.508, 0.988, 0.5, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalDoubleFlat{0xE264, 1.652, 0.0, -1.748, 1.644, 0.7, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalTripleSharp{0xE265, 2.052, 0.0, -1.4, 2.052, 1.392, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalTripleFlat{0xE266, 2.4, 0.0, -1.756, 2.384, 0.7, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalQuarterToneFlatStein{0xE280, 0.908, 0.004, -1.756, 0.908, 0.7, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalThreeQuarterTonesFlatZimmermann{0xE281, 1.864, 0.004, -1.756, 1.864, 0.7, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalQuarterToneSharpStein{0xE282, 0.716, 0.0, -1.228, 0.716, 1.412, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalThreeQuarterTonesSharpStein{0xE283, 1.268, 0.012, -1.476, 1.268, 1.388, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalParensLeft{0xE26A, 0.564, 0.0, -0.988, 0.564, 0.992, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph accidentalParensRight{0xE26B, 0.564, 0.0, -0.988, 0.564, 0.992, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph restMaxima{0xE4E0, 1.524, 0.0, -1.0, 1.524, 0.996, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph restLonga{0xE4E1, 0.5, 0.0, -1.0, 0.5, 0.996, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph restDoubleWhole{0xE4E2, 0.504, 0.0, -1.0, 0.5, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph restWhole{0xE4E3, 1.132, 0.0, -0.036, 1.128, 0.54, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph restHalf{0xE4E4, 1.132, 0.0, -0.568, 1.128, 0.008, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph restQuarter{0xE4E5, 1.08, 0.004, -1.492, 1.08, 1.5, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph rest8th{0xE4E6, 1.0, 0.0, -0.696, 0.988, 1.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph rest16th{0xE4E7, 1.28, 0.0, -0.716, 1.28, 2.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph rest32nd{0xE4E8, 1.452, 0.0, -1.704, 1.452, 2.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph rest64th{0xE4E9, 1.696, 0.0, -1.72, 1.692, 3.012, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph rest128th{0xE4EA, 1.94, 0.0, -2.756, 1.94, 3.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph rest256th{0xE4EB, 2.164, 0.0, -2.784, 2.164, 4.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph rest512th{0xE4EC, 2.416, 0.0, -3.776, 2.416, 4.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph rest1024th{0xE4ED, 2.672, 0.0, -4.788, 2.672, 3.972, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph augmentationDot{0xE1E7, 0.4, 0.0, -0.2, 0.4, 0.2, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph repeatDot{0xE044, 0.4, 0.0, -0.2, 0.4, 0.2, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articAccentAbove{0xE4A0, 1.356, 0.0, -0.98, 1.356, -0.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articAccentBelow{0xE4A1, 1.356, 0.0, -0.0, 1.356, 0.976, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articStaccatoAbove{0xE4A2, 0.336, 0.0, -0.336, 0.336, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articStaccatoBelow{0xE4A3, 0.336, 0.0, -0.0, 0.336, 0.336, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articTenutoAbove{0xE4A4, 1.352, -0.004, -0.192, 1.352, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articTenutoBelow{0xE4A5, 1.352, -0.004, -0.0, 1.352, 0.192, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articMarcatoAbove{0xE4AC, 0.944, -0.004, -1.012, 0.94, 0.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articMarcatoBelow{0xE4AD, 0.944, -0.004, -0.0, 0.94, 1.016, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articStaccatissimoAbove{0xE4A6, 0.408, 0.004, -1.172, 0.4, 0.008, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articStaccatissimoBelow{0xE4A7, 0.408, 0.004, -0.0, 0.4, 1.18, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articTenutoStaccatoAbove{0xE4B2, 1.356, -0.004, -0.96, 1.352, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articTenutoStaccatoBelow{0xE4B3, 1.352, -0.004, -0.0, 1.352, 0.968, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articSoftAccentAbove{0xED40, 2.832, 0.0, -0.98, 2.832, -0.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph articSoftAccentBelow{0xED41, 2.832, 0.0, 0.004, 2.832, 0.98, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fermataAbove{0xE4C0, 2.42, 0.012, -1.316, 2.42, 0.012, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fermataBelow{0xE4C1, 2.42, 0.012, -0.0, 2.42, 1.328, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph breathMarkComma{0xE4CE, 0.612, 0.004, -1.004, 0.608, -0.008, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph caesura{0xE4D1, 1.54, 0.0, -2.128, 1.536, 0.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph ornamentTrill{0xE566, 2.084, 0.0, -1.56, 2.084, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph ornamentTurn{0xE567, 1.84, 0.0, -0.872, 1.84, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph ornamentTurnInverted{0xE568, 1.828, -0.012, -0.872, 1.828, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph ornamentMordent{0xE56D, 2.916, 0.004, -1.276, 2.916, 0.292, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph ornamentShortTrill{0xE56C, 2.92, 0.0, -0.98, 2.9, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph wiggleTrill{0xEAA4, 0.948, -0.144, -0.836, 1.08, -0.392, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph stringsUpBow{0xE612, 1.0, 0.004, -1.98, 0.996, -0.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph stringsDownBow{0xE610, 1.248, 0.0, -1.272, 1.248, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph stringsHarmonic{0xE614, 0.8, 0.0, -0.8, 0.8, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph stringsThumbPosition{0xE624, 0.688, 0.0, -1.184, 0.688, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph brassMuteClosed{0xE5E5, 1.088, 0.0, -1.088, 1.088, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph pluckedSnapPizzicatoAbove{0xE631, 0.8, 0.0, -1.2, 0.8, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering0{0xED10, 1.02, 0.08, -1.004, 0.94, 0.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering1{0xED11, 0.628, 0.08, -1.016, 0.548, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering2{0xED12, 0.968, 0.08, -1.012, 0.888, 0.012, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering3{0xED13, 0.9, 0.08, -1.008, 0.82, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering4{0xED14, 0.944, 0.08, -1.012, 0.864, -0.004, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering5{0xED15, 0.9, 0.08, -1.032, 0.82, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering6{0xED24, 0.948, 0.08, -1.0, 0.864, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering7{0xED25, 0.968, 0.08, -0.98, 0.868, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering8{0xED26, 0.924, 0.08, -1.004, 0.848, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingering9{0xED27, 0.94, 0.08, -1.0, 0.864, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingeringPLower{0xED17, 1.088, -0.216, -1.028, 1.088, 0.612, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingeringILower{0xED19, 0.656, -0.052, -1.54, 0.656, 0.028, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingeringMLower{0xED1A, 1.66, -0.032, -1.028, 1.66, 0.016, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph fingeringALower{0xED1B, 1.068, 0.0, -1.032, 1.068, 0.02, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString0{0xE833, 2.168, 0.004, -2.156, 2.164, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString1{0xE834, 2.16, 0.0, -2.156, 2.16, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString2{0xE835, 2.16, 0.0, -2.156, 2.16, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString3{0xE836, 2.16, 0.0, -2.156, 2.16, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString4{0xE837, 2.172, 0.004, -2.156, 2.164, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString5{0xE838, 2.164, 0.0, -2.156, 2.16, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString6{0xE839, 2.16, 0.0, -2.156, 2.16, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString7{0xE83A, 2.16, 0.0, -2.156, 2.16, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString8{0xE83B, 2.16, 0.0, -2.156, 2.16, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph guitarString9{0xE83C, 2.16, 0.0, -2.156, 2.16, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph keyboardPedalPed{0xE650, 4.076, 0.0, -2.22, 4.076, 0.032, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph keyboardPedalUp{0xE655, 1.8, 0.0, -1.8, 1.8, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph repeat1Bar{0xE500, 2.132, 0.0, -1.116, 2.128, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph repeat2Bars{0xE501, 3.044, 0.0, -1.116, 3.048, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph repeat4Bars{0xE502, 4.932, 0.0, -1.116, 4.928, 1.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tremolo1{0xE220, 0.6, -0.6, -0.376, 0.6, 0.372, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tremolo2{0xE221, 0.596, -0.604, -0.748, 0.596, 0.748, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tremolo3{0xE222, 0.6, -0.6, -1.112, 0.6, 1.12, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tremolo4{0xE223, 0.596, -0.6, -1.496, 0.6, 1.48, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tremolo5{0xE224, 0.596, -0.604, -1.88, 0.6, 1.84, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph dynamicPiano{0xE520, 1.46, -0.356, -1.096, 1.464, 0.568, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph dynamicMezzo{0xE521, 1.748, -0.08, -1.096, 1.784, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph dynamicForte{0xE522, 1.456, -0.564, -1.776, 1.456, 0.608, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph dynamicRinforzando{0xE523, 1.108, -0.08, -1.096, 1.108, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph dynamicSforzando{0xE524, 0.916, 0.0, -1.092, 0.916, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph dynamicZ{0xE525, 0.976, -0.12, -1.072, 0.976, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph dynamicNiente{0xE526, 1.232, -0.092, -1.096, 1.232, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph segno{0xE047, 2.228, 0.016, -3.036, 2.2, 0.108, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph coda{0xE048, 3.816, -0.016, -3.592, 3.82, 0.632, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet0{0xE880, 1.276, 0.0, -1.5, 1.272, 0.032, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet1{0xE881, 0.984, 0.04, -1.488, 1.024, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet2{0xE882, 1.276, 0.04, -1.5, 1.316, 0.024, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet3{0xE883, 1.184, 0.04, -1.5, 1.224, 0.032, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet4{0xE884, 1.212, 0.04, -1.488, 1.252, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet5{0xE885, 1.268, 0.04, -1.492, 1.308, 0.032, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet6{0xE886, 1.216, 0.04, -1.5, 1.256, 0.032, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet7{0xE887, 1.212, 0.12, -1.488, 1.332, 0.016, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet8{0xE888, 1.252, 0.04, -1.5, 1.292, 0.032, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph tuplet9{0xE889, 1.216, 0.04, -1.5, 1.256, 0.032, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNoteDoubleWhole{0xECA0, 2.62, 0.0, -0.68, 2.62, 0.672, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNoteWhole{0xECA2, 1.836, 0.0, -0.592, 1.836, 0.5, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNoteHalfUp{0xECA3, 1.364, 0.0, -2.752, 1.364, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNoteQuarterUp{0xECA5, 1.328, 0.0, -2.752, 1.328, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNote8thUp{0xECA7, 2.136, 0.0, -2.784, 2.132, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNote16thUp{0xECA9, 2.088, 0.0, -2.8, 2.084, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNote32ndUp{0xECAB, 2.152, 0.0, -3.692, 2.152, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNote64thUp{0xECAD, 2.148, 0.0, -4.392, 2.148, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNote128thUp{0xECAF, 2.148, 0.0, -5.072, 2.148, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNote256thUp{0xECB1, 2.164, 0.0, -5.696, 2.16, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNote512thUp{0xECB3, 2.168, 0.0, -6.356, 2.168, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metNote1024thUp{0xECB5, 2.164, 0.0, -7.028, 2.164, 0.564, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph metAugmentationDot{0xECB7, 0.4, 0.0, -0.2, 0.4, 0.2, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph ottavaAlta{0xE511, 3.54, 0.0, -1.852, 3.54, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph ottavaBassaVb{0xE51C, 3.184, 0.0, -1.852, 3.184, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph quindicesimaAlta{0xE515, 5.26, 0.0, -1.844, 5.26, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph quindicesimaBassaMb{0xE51D, 4.924, 0.0, -1.844, 4.928, 0.04, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph brace{0xE000, 0.28, 0.0, -4.0024, 0.2774, 0.0025, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph bracketTop{0xE003, 1.876, 0.0, -1.18, 1.876, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph bracketBottom{0xE004, 1.876, 0.0, -0.0, 1.876, 1.18, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph arrowheadBlackUp{0xEB78, 0.912, 0.0, -1.196, 0.912, -0.0, 0.0, 0.0, 0.0, 0.0};
inline constexpr Glyph arrowheadBlackDown{0xEB7C, 0.912, 0.0, -1.196, 0.912, -0.0, 0.0, 0.0, 0.0, 0.0};

inline constexpr const Glyph* all[] = {
    &gClef,
    &gClef8vb,
    &gClef8va,
    &gClef15mb,
    &gClef15ma,
    &fClef,
    &fClef8vb,
    &fClef8va,
    &fClef15mb,
    &fClef15ma,
    &cClef,
    &cClef8vb,
    &unpitchedPercussionClef1,
    &tabClef,
    &tabClef4,
    &timeSig0,
    &timeSig1,
    &timeSig2,
    &timeSig3,
    &timeSig4,
    &timeSig5,
    &timeSig6,
    &timeSig7,
    &timeSig8,
    &timeSig9,
    &timeSigCommon,
    &timeSigCutCommon,
    &timeSigPlus,
    &noteheadDoubleWhole,
    &noteheadWhole,
    &noteheadHalf,
    &noteheadBlack,
    &noteheadXWhole,
    &noteheadXHalf,
    &noteheadXBlack,
    &noteheadDiamondWhole,
    &noteheadDiamondHalf,
    &noteheadDiamondBlack,
    &noteheadTriangleUpWhole,
    &noteheadTriangleUpHalf,
    &noteheadTriangleUpBlack,
    &noteheadSlashWhiteWhole,
    &noteheadSlashWhiteHalf,
    &noteheadSlashHorizontalEnds,
    &noteheadCircleX,
    &noteheadSquareWhite,
    &noteheadSquareBlack,
    &noteheadParenthesisLeft,
    &noteheadParenthesisRight,
    &flag8thUp,
    &flag8thDown,
    &flag16thUp,
    &flag16thDown,
    &flag32ndUp,
    &flag32ndDown,
    &flag64thUp,
    &flag64thDown,
    &flag128thUp,
    &flag128thDown,
    &flag256thUp,
    &flag256thDown,
    &flag512thUp,
    &flag512thDown,
    &flag1024thUp,
    &flag1024thDown,
    &accidentalFlat,
    &accidentalNatural,
    &accidentalSharp,
    &accidentalDoubleSharp,
    &accidentalDoubleFlat,
    &accidentalTripleSharp,
    &accidentalTripleFlat,
    &accidentalQuarterToneFlatStein,
    &accidentalThreeQuarterTonesFlatZimmermann,
    &accidentalQuarterToneSharpStein,
    &accidentalThreeQuarterTonesSharpStein,
    &accidentalParensLeft,
    &accidentalParensRight,
    &restMaxima,
    &restLonga,
    &restDoubleWhole,
    &restWhole,
    &restHalf,
    &restQuarter,
    &rest8th,
    &rest16th,
    &rest32nd,
    &rest64th,
    &rest128th,
    &rest256th,
    &rest512th,
    &rest1024th,
    &augmentationDot,
    &repeatDot,
    &articAccentAbove,
    &articAccentBelow,
    &articStaccatoAbove,
    &articStaccatoBelow,
    &articTenutoAbove,
    &articTenutoBelow,
    &articMarcatoAbove,
    &articMarcatoBelow,
    &articStaccatissimoAbove,
    &articStaccatissimoBelow,
    &articTenutoStaccatoAbove,
    &articTenutoStaccatoBelow,
    &articSoftAccentAbove,
    &articSoftAccentBelow,
    &fermataAbove,
    &fermataBelow,
    &breathMarkComma,
    &caesura,
    &ornamentTrill,
    &ornamentTurn,
    &ornamentTurnInverted,
    &ornamentMordent,
    &ornamentShortTrill,
    &wiggleTrill,
    &stringsUpBow,
    &stringsDownBow,
    &stringsHarmonic,
    &stringsThumbPosition,
    &brassMuteClosed,
    &pluckedSnapPizzicatoAbove,
    &fingering0,
    &fingering1,
    &fingering2,
    &fingering3,
    &fingering4,
    &fingering5,
    &fingering6,
    &fingering7,
    &fingering8,
    &fingering9,
    &fingeringPLower,
    &fingeringILower,
    &fingeringMLower,
    &fingeringALower,
    &guitarString0,
    &guitarString1,
    &guitarString2,
    &guitarString3,
    &guitarString4,
    &guitarString5,
    &guitarString6,
    &guitarString7,
    &guitarString8,
    &guitarString9,
    &keyboardPedalPed,
    &keyboardPedalUp,
    &repeat1Bar,
    &repeat2Bars,
    &repeat4Bars,
    &tremolo1,
    &tremolo2,
    &tremolo3,
    &tremolo4,
    &tremolo5,
    &dynamicPiano,
    &dynamicMezzo,
    &dynamicForte,
    &dynamicRinforzando,
    &dynamicSforzando,
    &dynamicZ,
    &dynamicNiente,
    &segno,
    &coda,
    &tuplet0,
    &tuplet1,
    &tuplet2,
    &tuplet3,
    &tuplet4,
    &tuplet5,
    &tuplet6,
    &tuplet7,
    &tuplet8,
    &tuplet9,
    &metNoteDoubleWhole,
    &metNoteWhole,
    &metNoteHalfUp,
    &metNoteQuarterUp,
    &metNote8thUp,
    &metNote16thUp,
    &metNote32ndUp,
    &metNote64thUp,
    &metNote128thUp,
    &metNote256thUp,
    &metNote512thUp,
    &metNote1024thUp,
    &metAugmentationDot,
    &ottavaAlta,
    &ottavaBassaVb,
    &quindicesimaAlta,
    &quindicesimaBassaMb,
    &brace,
    &bracketTop,
    &bracketBottom,
    &arrowheadBlackUp,
    &arrowheadBlackDown};

}  // namespace glyphs

/// The font's recommended line widths and distances.
namespace engraving {

inline constexpr double arrowShaftThickness = 0.16;
inline constexpr double barlineSeparation = 0.4;
inline constexpr double beamSpacing = 0.25;
inline constexpr double beamThickness = 0.5;
inline constexpr double bracketThickness = 0.5;
inline constexpr double dashedBarlineDashLength = 0.5;
inline constexpr double dashedBarlineGapLength = 0.25;
inline constexpr double dashedBarlineThickness = 0.16;
inline constexpr double hBarThickness = 1.0;
inline constexpr double hairpinThickness = 0.16;
inline constexpr double legerLineExtension = 0.4;
inline constexpr double legerLineThickness = 0.16;
inline constexpr double lyricLineThickness = 0.16;
inline constexpr double octaveLineThickness = 0.16;
inline constexpr double pedalLineThickness = 0.16;
inline constexpr double repeatBarlineDotSeparation = 0.16;
inline constexpr double repeatEndingLineThickness = 0.16;
inline constexpr double slurEndpointThickness = 0.1;
inline constexpr double slurMidpointThickness = 0.22;
inline constexpr double staffLineThickness = 0.13;
inline constexpr double stemThickness = 0.12;
inline constexpr double subBracketThickness = 0.16;
inline constexpr double textEnclosureThickness = 0.16;
inline constexpr double thickBarlineThickness = 0.5;
inline constexpr double thinBarlineThickness = 0.16;
inline constexpr double thinThickBarlineSeparation = 0.4;
inline constexpr double tieEndpointThickness = 0.1;
inline constexpr double tieMidpointThickness = 0.22;
inline constexpr double tupletBracketThickness = 0.16;

}  // namespace engraving
}  // namespace ismel
