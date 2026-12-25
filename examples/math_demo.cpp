// A page of formulas, and a headless mode that prints what they measured.
//
//   mathview-demo [fonts-dir]
//   mathview-demo --metrics [fonts-dir]
//
// The window is the point of the example: the formulas are normal widgets in an ordinary stack, so
// they scroll, clip and sit in a page like anything else. `--metrics` prints the three numbers each
// formula came out as, which is how a layout fault is found without a screenshot.

#include <micula/micula.h>
#include <miculaext/latex_math.hpp>

#include <cstdio>
#include <cwchar>
#include <fcntl.h>
#include <io.h>
#include <string>
#include <vector>

using namespace micula;
using namespace miculaext;

namespace {

const wchar_t *const kFormulas[] = {
    L"x^2 + y^2 = r^2",
    L"\\frac{-b \\pm \\sqrt{b^2 - 4ac}}{2a}",
    L"\\sum_{i=1}^{n} i = \\frac{n(n+1)}{2}",
    L"\\int_0^1 x^2\\,dx = \\frac{1}{3}",
    L"\\left( \\frac{a}{b} \\right)^{2} + \\left[ \\frac{1}{x} \\right]",
    L"\\lim_{x \\to 0} \\frac{\\sin x}{x} = 1",
    L"\\sqrt[3]{x^2 + \\frac{1}{y}}",
    L"\\alpha\\beta\\gamma \\; \\Gamma\\Delta \\; \\infty \\; \\partial",
    L"e^{i\\pi} + 1 = 0",
    L"\\frac{\\partial^2 u}{\\partial x^2} + \\frac{\\partial^2 u}{\\partial y^2} = 0",
};

struct Demo : Window {
    MathFonts *fonts = nullptr;

    const wchar_t *ClassName() const override { return L"MiculaextMathDemo"; }
    const wchar_t *Title() const override { return L"LaTeX math"; }

    void Build(const std::vector<std::wstring> &formulas, float size) {
        Widget *page = EnsureContent();
        page->SetLayout(new StackLayout());
        for (const std::wstring &formula : formulas) {
            auto *view = new MathView(formula, fonts, size, true);
            page->Add(view);
        }
    }
};

int DumpOps(MathFonts &fonts, const std::vector<std::wstring> &formulas, float size, int index) {
    const std::wstring &formula = formulas[(size_t)index];
    MathView view(formula, &fonts, size, true);
    const MathBox &box = view.Box();
    std::wprintf(L"box w=%.2f h=%.2f d=%.2f ops=%zu error=%d\n", box.w, box.h, box.d,
                 box.ops.size(), (int)view.HasError());
    for (const DrawOp &op : box.ops) {
        if (op.kind == DrawOp::Kind::Glyph)
            std::wprintf(L"  glyph x=%7.2f y=%7.2f w=%6.2f base=%5.2f  '%ls'\n", op.x, op.y, op.w,
                         op.baseline, op.text.c_str());
        else
            std::wprintf(L"  rule  x=%7.2f y=%7.2f rect=(%.2f, %.2f, %.2f, %.2f)\n", op.x, op.y,
                         op.rule.left, op.rule.top, op.rule.right, op.rule.bottom);
    }
    return 0;
}

int DumpInk(MathFonts &fonts) {
    const wchar_t chars[] = { 0x221A, 0x2211, 0x222B, L'(', L'[', L'x' };
    const FaceKind kinds[] = { FaceKind::Main, FaceKind::Size1, FaceKind::Size2, FaceKind::Size3,
                               FaceKind::Size4 };
    const wchar_t *names[] = { L"Main", L"Size1", L"Size2", L"Size3", L"Size4" };
    for (size_t k = 0; k < 5; k++) {
        for (wchar_t ch : chars) {
            const GlyphEm ink = fonts.face(kinds[k]).Ink(ch);
            std::wprintf(L"%-6ls U+%04X w=%5.3f h=%5.3f d=%5.3f\n", names[k], (unsigned)ch, ink.w,
                         ink.h, ink.d);
            DWRITE_GLYPH_METRICS raw{};
            if (fonts.face(kinds[k]).RawMetrics(ch, &raw))
                std::wprintf(L"       raw adv=%d lsb=%d rsb=%d tsb=%d ah=%d bsb=%d voy=%d\n",
                             (int)raw.advanceWidth, (int)raw.leftSideBearing,
                             (int)raw.rightSideBearing, (int)raw.topSideBearing,
                             (int)raw.advanceHeight, (int)raw.bottomSideBearing,
                             (int)raw.verticalOriginY);
        }
        std::wprintf(L"       face ascent=%5.3f descent=%5.3f\n", fonts.face(kinds[k]).Ascent(),
                     fonts.face(kinds[k]).Descent());
        const TextStyle *probe = fonts.face(kinds[k]).At(24.0f);
        std::wprintf(L"       probe-at-24 baseline=%6.2f lineHeight=%6.2f\n",
                     probe ? probe->baseline : 0.0f, probe ? probe->lineHeight : 0.0f);
    }
    return 0;
}

int Metrics(MathFonts &fonts, const std::vector<std::wstring> &formulas, float size) {    Fonts &windowFonts = CurrentFonts();
    Spec spec;
    Room room{ &windowFonts, &spec, 1000.0f, 0.0f };
    for (const std::wstring &formula : formulas) {
        MathView view(formula, &fonts, size, true);
        const Want want = view.Measure(room);
        std::wprintf(L"w=%8.2f h=%7.2f ops=%3zu error=%d  %ls\n", want.w.size, want.h.size,
                     view.Box().ops.size(), (int)view.HasError(), formula.c_str());
    }
    return 0;
}

}  // namespace

int wmain(int argc, wchar_t **argv) {
    bool metrics = false;
    bool ink = false;
    int ops = -1;
    const wchar_t *dir = nullptr;
    for (int i = 1; i < argc; i++) {
        if (std::wcscmp(argv[i], L"--metrics") == 0) metrics = true;
        else if (std::wcscmp(argv[i], L"--ink") == 0) ink = true;
        else if (std::wcscmp(argv[i], L"--ops") == 0 && i + 1 < argc) ops = _wtoi(argv[++i]);
        else dir = argv[i];
    }

    _setmode(_fileno(stdout), _O_U16TEXT);

    MathFonts fonts;
    if (!(dir ? fonts.Load(dir) : fonts.LoadBuiltin())) {
        std::fwprintf(stderr, L"the KaTeX fonts could not be loaded from %ls\n", dir ? dir : L"resources");
        return 1;
    }

    std::vector<std::wstring> formulas;
    for (const wchar_t *formula : kFormulas) formulas.emplace_back(formula);

    if (ink) return DumpInk(fonts);
    if (metrics) return Metrics(fonts, formulas, 24.0f);
    if (ops >= 0) return DumpOps(fonts, formulas, 24.0f, ops);

    DWORD owners = 0;
    if (GetConsoleProcessList(&owners, 1) == 1) FreeConsole();

    Demo demo;
    demo.fonts = &fonts;
    demo.Build(formulas, 24.0f);
    if (!demo.Create(1000, 760, true, nullptr)) return 1;
    return demo.Run();
}
