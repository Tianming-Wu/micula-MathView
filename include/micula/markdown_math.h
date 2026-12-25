#pragma once

#include <micula/markdown.h>
#include <miculaext/math_view.hpp>

namespace micula {
// Load the faces before creating the document and keep them alive while it is in use.
inline MarkdownMath MarkdownMathView(miculaext::MathFonts &fonts, float size = 16, float displaySize = 22) {
    return [&fonts, size, displaySize](std::wstring source, bool display) -> RichLabel::InlineFactory {
        if (!fonts.ok()) return {};
        auto view = std::make_shared<miculaext::MathView>(std::move(source), &fonts,
                                                         display ? displaySize : size, display);
        if (view->HasError() || view->Box().w <= 0) return {};
        return [view](const RichLabel::InlineContext &ctx) {
            const auto &box = view->Box();
            return micula::MakeInlineWidget(view, ctx.painter, ctx.owner, box.w, box.h + box.d, box.h, 2);
        };
    };
}

} // namespace micula
