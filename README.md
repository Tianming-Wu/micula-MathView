# micula-MathView

A header-only C++17 math control for Micula on Windows. It parses LaTeX strings,
lays out formulas and paints them with DirectWrite and Direct2D. It depends
only on Micula and the Windows SDK. Markdown integration requires a Micula
version exposing `MarkdownMath` and `MakeInlineWidget`.

## Use from CMake

```cmake
project(reader LANGUAGES CXX RC)
find_package(micula-MathView CONFIG REQUIRED)
add_executable(reader main.cpp)
target_link_libraries(reader PRIVATE micula::MathView micula::MathFonts)
```

Link `micula::MathFonts` directly to the EXE or DLL to embed the seven original
TTFs and both notices as Windows resources. Omit that target for external files.

```cpp
#include <miculaext/math_view.hpp>
#include <micula/markdown_math.h> // optional Markdown adapter

// Keep this member alive until all the views using it are gone.
miculaext::MathFonts fonts;

// During page construction
if (!fonts.LoadBuiltin()) return;
page->Add(new miculaext::MathView(L"\\frac{a}{b}", &fonts, 28, true));
auto render = micula::MarkdownMathView(fonts);
page->Add(new micula::MarkdownView(L"Ratio $a/b$ and a root.\n\n$$\\sqrt{x}$$", render));
```

Pass the DLL module handle to `LoadBuiltin(module)` when the resources live
in a DLL. The default module is the executable. For separate files, use
`fonts.Load(absoluteDirectory)` with the original filenames in [fonts](fonts/).
Load once before constructing views. The adapter preserves the source for a
missing face or unsupported formula.

## What is supported

Numbers, single-letter variables (italic), `+ - * / = < >`, `^ _`, `\frac`, `\sqrt` (with an
optional index), `\left ... \right` with growable delimiters, `\sum \prod \int \iint \oint \lim` with
limits, the Greek letters, the common relations and operators, functions (`\sin`, `\log`, ...),
`\text`, and the spacing commands `\, \; \: \! \quad \qquad`.

Anything else becomes an error node and the formula is drawn in red rather than thrown away.

## Build and test

```powershell
cmake -S . -B build -DMICULA_SOURCE_DIR=../micula -DMATHVIEW_BUILD_TESTS=ON -DMATHVIEW_BUILD_EXAMPLES=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
cmake --install build --config Release --prefix out
```

Alternatively set `CMAKE_PREFIX_PATH` to the installed Micula prefix and omit
`MICULA_SOURCE_DIR`. The demo uses embedded fonts by default. Pass a directory
to use external fonts, or run with `--metrics` to inspect layout without a window.

## Licensing and redistribution

* [MIT](LICENSE) covers the project code.
* The seven unmodified KaTeX TTFs are distributed under
  [SIL OFL 1.1](fonts/OFL.txt), **excluded from the project MIT license**.
  The font notice preserves the Design Science and Khan Academy copyrights
  and each Reserved Font Name from the TTF metadata.
* [KaTeX-MIT.txt](fonts/KaTeX-MIT.txt) retains the upstream project notice.
  It does not relicense the fonts.

Ship both notice files with redistributed fonts. The resource target embeds
both notices. Applications can display their text in a third-party notices
page using `MathFonts::FontLicense()` and `MathFonts::UpstreamNotice()`.
These return borrowed byte views into the module. Keep the module loaded.
