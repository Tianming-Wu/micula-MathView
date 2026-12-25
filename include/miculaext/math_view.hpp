#pragma once

// A formula as a micula control.
//
//     MathFonts fonts;
//     fonts.Load(L"fonts");
//     page->Add(new MathView(L"\\frac{-b \\pm \\sqrt{b^2-4ac}}{2a}", &fonts, 28.0f));
//
// The control lays the formula out once per (string, size, style) and keeps the boxes; Measure
// answers the arrangement, Paint replays the recorded offsets. Nothing is parsed while drawing.

#include "math_layout.hpp"

#include <micula/micula.h>

#include <cmath>
#include <memory>
#include <string>

namespace miculaext {

struct MathView : micula::Widget {
    std::wstring latex;
    MathFonts *fonts = nullptr;
    float fontSize = 20.0f;
    bool display = false;    // display style: big operators carry their limits above and below
    bool centered = false;   // a short formula in a wide box
    bool hasColor = false;
    D2D1_COLOR_F color = {};

    MathView() = default;
    explicit MathView(std::wstring source, MathFonts *faces = nullptr, float size = 20.0f,
                      bool displayStyle = false)
        : latex(std::move(source)), fonts(faces), fontSize(size), display(displayStyle) {}

    void SetLatex(std::wstring source) {
        latex = std::move(source);
        InvalidateLayout();
        Invalidate();
    }

    bool HasError() const {
        Ensure();
        return built_->error;
    }

    const MathBox &Box() const {
        Ensure();
        return built_->box;
    }

    micula::Want Measure(const micula::Room &) const override {
        const MathBox &box = Box();
        return micula::Want(micula::Axis::Content(box.w),
                            micula::Axis::Content(box.h + box.d));
    }

    void Paint(const micula::Painter &p) override {
        if (!fonts || !fonts->ok()) {
            p.Text(latex, rect, p.font->body, hasColor ? color : p.pal->textPrimary);
            return;
        }
        Ensure();
        const MathBox &box = built_->box;
        const D2D1_COLOR_F ink = built_->error
                                     ? D2D1::ColorF(0xC42B1C)
                                     : (hasColor ? color : p.pal->textPrimary);
        const float top = rect.top + ((rect.bottom - rect.top) - (box.h + box.d)) * 0.5f;
        const float baseline = top + box.h;
        float left = rect.left;
        if (centered) left += ((rect.right - rect.left) - box.w) * 0.5f;

        for (const DrawOp &op : box.ops) {
            if (op.kind == DrawOp::Kind::Glyph) {
                if (!op.layout.get()) continue;
                // At its own origin, not through `Painter::Text`: that one draws into a rectangle and
                // clips to it, and a delimiter taller than a line box loses its ends.
                const D2D1_POINT_2F origin =
                    D2D1::Point2F(left + op.x, baseline + op.y - op.baseline);
                if (op.scaleY == 1.0f) {
                    p.rt->DrawTextLayout(origin, op.layout.get(), p.Brush(ink),
                                         D2D1_DRAW_TEXT_OPTIONS_NONE);
                } else {
                    // Fitted stretchy glyph: scale about its own baseline, composed with whatever
                    // transform the paint walk is already using (a page gliding into place).
                    D2D1::Matrix3x2F previous;
                    p.rt->GetTransform(&previous);
                    const D2D1_POINT_2F pivot = D2D1::Point2F(left + op.x, baseline + op.y);
                    p.rt->SetTransform(previous * D2D1::Matrix3x2F::Scale(1.0f, op.scaleY, pivot));
                    p.rt->DrawTextLayout(origin, op.layout.get(), p.Brush(ink),
                                         D2D1_DRAW_TEXT_OPTIONS_NONE);
                    p.rt->SetTransform(previous);
                }
            } else {
                p.Fill({ left + op.x + op.rule.left, baseline + op.y + op.rule.top,
                         left + op.x + op.rule.right, baseline + op.y + op.rule.bottom },
                       ink);
            }
        }
    }

    const wchar_t *AccessibleName() const override {
        return latex.empty() ? nullptr : latex.c_str();
    }
    int AccessibleType() const override { return UIA_TextControlTypeId; }

    // A formula is words: the pointer goes past it, to whatever is behind it.
    bool Covers(float, float) const override { return false; }

private:
    struct Built {
        MathBox box;
        bool error = false;
    };

    void Ensure() const {
        if (built_ && builtLatex_ == latex && builtFonts_ == fonts && builtSize_ == fontSize &&
            builtDisplay_ == display)
            return;
        auto built = std::make_unique<Built>();
        if (fonts && fonts->ok()) {
            const Parsed parsed = ParseLatex(latex);
            built->error = parsed.error;
            MathLayout math(*fonts, fontSize);
            built->box = math.Build(parsed.root, display ? Style::Display : Style::Text);
        }
        built_ = std::move(built);
        builtLatex_ = latex;
        builtFonts_ = fonts;
        builtSize_ = fontSize;
        builtDisplay_ = display;
    }

    mutable std::unique_ptr<Built> built_;
    mutable std::wstring builtLatex_;
    mutable MathFonts *builtFonts_ = nullptr;
    mutable float builtSize_ = -1.0f;
    mutable bool builtDisplay_ = false;
};

}  // namespace miculaext
