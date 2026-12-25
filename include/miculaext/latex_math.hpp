#pragma once

// LaTeX math rendering for micula.
//
//   MathFonts fonts;
//   fonts.Load(L"fonts");                       // the TTFs in this repository
//   page->Add(new MathView(L"\\sqrt{x^2+y^2}", &fonts, 28.0f));
//
// `MathView` is a plain widget: it measures its formula and draws it with the window's painter. The
// input is a LaTeX string. Parsing and layout happen once per string and size.

#include "math_fonts.hpp"
#include "math_parser.hpp"
#include "math_layout.hpp"
#include "math_view.hpp"
