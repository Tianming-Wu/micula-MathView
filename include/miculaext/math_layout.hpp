#pragma once

// The presentation tree -> boxes, with the baseline as the origin.
//
// A box has a width, a height above the baseline and a depth below it -- TeX's three numbers -- and
// a list of things to draw at (x, y) offsets from its own origin. Every construct places its
// children by the same rules it measured them with, so a box cannot measure one way and draw
// another: the offsets are recorded by the pass that worked them out.
//
// The vertical numbers are the ones that make a formula look like a formula, and they are all
// expressed in the *style's* em: the axis at 0.25em, the rule at 0.05em, scripts at 0.7 and 0.5.

#include "math_fonts.hpp"
#include "math_parser.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace miculaext {

// A COM pointer for a text layout, so a DrawOp can be copied when a child box is appended to its
// parent. The layout is device independent and is built once per formula, not once per frame.
class MathLayoutRef {
public:
    MathLayoutRef() = default;
    explicit MathLayoutRef(IDWriteTextLayout *layout) : layout_(layout) {}
    MathLayoutRef(const MathLayoutRef &other) : layout_(other.layout_) {
        if (layout_) layout_->AddRef();
    }
    MathLayoutRef &operator=(const MathLayoutRef &other) {
        if (this != &other) {
            IDWriteTextLayout *incoming = other.layout_;
            if (incoming) incoming->AddRef();
            if (layout_) layout_->Release();
            layout_ = incoming;
        }
        return *this;
    }
    MathLayoutRef(MathLayoutRef &&other) noexcept : layout_(other.layout_) { other.layout_ = nullptr; }
    MathLayoutRef &operator=(MathLayoutRef &&other) noexcept {
        if (this != &other) {
            if (layout_) layout_->Release();
            layout_ = other.layout_;
            other.layout_ = nullptr;
        }
        return *this;
    }
    ~MathLayoutRef() {
        if (layout_) layout_->Release();
    }
    IDWriteTextLayout *get() const { return layout_; }

private:
    IDWriteTextLayout *layout_ = nullptr;
};

enum class Style { Display, Text, Script, ScriptScript };

inline float StyleScale(Style style) {
    switch (style) {
    case Style::Script:       return 0.7f;
    case Style::ScriptScript: return 0.5f;
    default:                  return 1.0f;
    }
}

inline Style ScriptStyle(Style style) {
    return (style == Style::Display || style == Style::Text) ? Style::Script : Style::ScriptScript;
}

inline Style FracStyle(Style style) {
    return style == Style::Display ? Style::Text : ScriptStyle(style);
}

struct DrawOp {
    enum class Kind { Glyph, Rule };

    Kind kind = Kind::Glyph;
    float x = 0.0f;   // offset from the box origin
    float y = 0.0f;   // baseline offset, y down
    float w = 0.0f;
    std::wstring text;   // for a glyph op: what was drawn (and for a probe to read back)
    MathLayoutRef layout;
    float baseline = 0.0f;    // inside the line box
    float scaleY = 1.0f;      // stretchy glyphs are fitted to the height they have to cover
    D2D1_RECT_F rule{};
};

struct MathBox {
    float w = 0.0f;
    float h = 0.0f;
    float d = 0.0f;
    // Italic correction of the last glyph: what a superscript has to clear, and what a subscript
    // deliberately does not.
    float italic = 0.0f;
    std::vector<DrawOp> ops;
};
namespace detail {

// TeX's inter-atom spacing, in eighteenths of an em: 0 none, 1 thin (3), 2 medium (4), 3 thick (5).
inline int SpaceUnits(AtomClass left, AtomClass right) {
    static const signed char table[8][8] = {
        /* Ord   */ { 0, 1, 2, 3, 0, 0, 0, 1 },
        /* Op    */ { 1, 1, 0, 3, 0, 0, 0, 1 },
        /* Bin   */ { 2, 2, 0, 0, 2, 0, 0, 2 },
        /* Rel   */ { 3, 3, 0, 0, 3, 0, 0, 3 },
        /* Open  */ { 0, 0, 0, 0, 0, 0, 0, 0 },
        /* Close */ { 0, 1, 2, 3, 0, 0, 0, 1 },
        /* Punct */ { 1, 1, 0, 1, 1, 1, 1, 1 },
        /* Inner */ { 1, 1, 2, 3, 1, 0, 1, 1 },
    };
    return table[(int)left][(int)right];
}

inline void Append(MathBox &into, const MathBox &from, float dx, float dy) {
    for (const DrawOp &op : from.ops) {
        DrawOp copy = op;
        copy.x += dx;
        copy.y += dy;
        into.ops.push_back(std::move(copy));
    }
}

}  // namespace detail

class MathLayout {
public:
    MathLayout(MathFonts &fonts, float baseSize) : fonts_(fonts), base_(baseSize) {}

    MathBox Build(const Node &root, Style style = Style::Text) { return Layout(root, style); }

private:
    float Em(Style style) const { return base_ * StyleScale(style); }

    void AddGlyph(MathBox &box, MathFace &face, const std::wstring &text, float x, float y,
                  float width, float size, float scaleY = 1.0f) {
        DrawOp op;
        op.kind = DrawOp::Kind::Glyph;
        op.x = x;
        op.y = y;
        op.w = width;
        op.text = text;
        op.layout = MathLayoutRef(face.MakeLayout(text, size));
        if (!op.layout.get()) return;
        // The baseline of this very layout. Probing a face with "X" does not work: the size faces
        // have no X at all, so the metrics come from whatever font the fallback picked and every
        // Size glyph is drawn that much lower than it should be.
        DWRITE_LINE_METRICS metrics[4] = {};
        UINT32 got = 0;
        if (SUCCEEDED(op.layout.get()->GetLineMetrics(metrics, 4, &got)) && got > 0)
            op.baseline = metrics[0].baseline;
        op.scaleY = scaleY;
        box.ops.push_back(std::move(op));
    }

    struct SizedGlyph {
        MathFace *face = nullptr;
        GlyphEm ink;
        bool ok = false;
    };

    // The smallest of Main, Size1..4 that is tall enough, or the largest one there is. Main comes
    // first because a short radical wants the ordinary glyph, not Size1: the size faces are already
    // taller than a line and using one for `\sqrt{x}` gives a hook that hangs below the content.
    SizedGlyph PickSized(wchar_t ch, float needEm) {
        static const FaceKind order[] = { FaceKind::Main, FaceKind::Size1, FaceKind::Size2,
                                          FaceKind::Size3, FaceKind::Size4 };
        SizedGlyph last;
        for (FaceKind kind : order) {
            MathFace &face = fonts_.face(kind);
            if (!face.ok()) continue;
            const GlyphEm ink = face.Ink(ch);
            if (ink.w <= 0.0f) continue;
            last = { &face, ink, true };
            if (ink.h + ink.d >= needEm) return last;
        }
        if (!last.ok) {
            MathFace &main = fonts_.main;
            const GlyphEm ink = main.Ink(ch);
            if (ink.w > 0.0f) last = { &main, ink, true };
        }
        return last;
    }

    MathBox Layout(const Node &node, Style style) {
        switch (node.kind) {
        case Node::Kind::Row:      return LayoutRow(node, style);
        case Node::Kind::Symbol:   return LayoutSymbol(node, style);
        case Node::Kind::Text:     return LayoutText(node, style);
        case Node::Kind::Space:    return LayoutSpace(node, style);
        case Node::Kind::Frac:     return LayoutFrac(node, style);
        case Node::Kind::Sqrt:     return LayoutSqrt(node, style);
        case Node::Kind::Scripts:  return LayoutScripts(node, style);
        case Node::Kind::Delimited:return LayoutDelimited(node, style);
        case Node::Kind::BigOp:    return LayoutBigOp(node, style);
        case Node::Kind::None:     break;
        }
        return MathBox{};
    }

    MathBox LayoutSymbol(const Node &node, Style style) {
        const float em = Em(style);
        MathFace &face = node.italic ? fonts_.italic : fonts_.main;
        const GlyphEm ink = face.Ink(node.text.empty() ? L'?' : node.text[0]);
        MathBox box;
        box.w = ink.w * em;
        box.h = ink.h * em;
        box.d = ink.d * em;
        box.italic = ink.right * em;
        if (!node.text.empty()) AddGlyph(box, face, node.text, 0.0f, 0.0f, box.w, em);
        return box;
    }

    MathBox LayoutText(const Node &node, Style style) {
        const float em = Em(style);
        MathBox box;
        box.w = fonts_.main.Width(node.text, em);
        // The ink of the string, not the font's ascent and descent: "lim" has no descender, and a
        // font-level depth puts its lower limit a whole descent too far down.
        box.h = 0.0f;
        box.d = 0.0f;
        for (wchar_t ch : node.text) {
            const GlyphEm ink = fonts_.main.Ink(ch);
            box.h = std::max(box.h, ink.h * em);
            box.d = std::max(box.d, ink.d * em);
        }
        if (node.text.empty()) {
            box.h = fonts_.main.Ascent() * em;
            box.d = fonts_.main.Descent() * em;
        }
        AddGlyph(box, fonts_.main, node.text, 0.0f, 0.0f, box.w, em);
        return box;
    }

    MathBox LayoutSpace(const Node &node, Style style) {
        MathBox box;
        box.w = node.em * Em(style);
        return box;
    }

    MathBox LayoutRow(const Node &node, Style style) {
        MathBox out;
        const float em = Em(style);
        float pen = 0.0f;
        bool first = true;
        AtomClass previous = AtomClass::Ord;

        for (const Node &kid : node.kids) {
            AtomClass cls = kid.cls;
            // A binary operator with nothing on its left is a sign, not an operator: "-x" has no
            // space after the minus, "a - x" does.
            if (cls == AtomClass::Bin &&
                (first || previous == AtomClass::Bin || previous == AtomClass::Rel ||
                 previous == AtomClass::Open || previous == AtomClass::Punct))
                cls = AtomClass::Ord;

            const MathBox child = Layout(kid, style);
            if (!first) pen += (float)detail::SpaceUnits(previous, cls) / 18.0f * em;
            detail::Append(out, child, pen, 0.0f);
            pen += child.w;
            out.h = std::max(out.h, child.h);
            out.d = std::max(out.d, child.d);
            previous = cls;
            first = false;
        }
        out.w = pen;
        return out;
    }

    MathBox LayoutFrac(const Node &node, Style style) {
        const float em = Em(style);
        const Style inner = FracStyle(style);
        const float axis = 0.25f * em;
        const float rule = 0.05f * em;
        const float gap = 0.12f * em;

        const MathBox numerator = Layout(node.kids[0], inner);
        const MathBox denominator = Layout(node.kids[1], inner);
        const float content = std::max(numerator.w, denominator.w);
        const float pad = 0.08f * em;

        MathBox out;
        out.w = content + 2.0f * pad;

        const float numBaseline = -(axis + rule * 0.5f + gap) - numerator.d;
        const float denBaseline = -axis + rule * 0.5f + gap + denominator.h;
        detail::Append(out, numerator, pad + (content - numerator.w) * 0.5f, numBaseline);
        detail::Append(out, denominator, pad + (content - denominator.w) * 0.5f, denBaseline);

        DrawOp bar;
        bar.kind = DrawOp::Kind::Rule;
        bar.rule = { 0.0f, -axis - rule * 0.5f, out.w, -axis + rule * 0.5f };
        out.ops.push_back(bar);

        out.h = numerator.h - numBaseline;
        out.d = denominator.d + denBaseline;
        return out;
    }

    MathBox LayoutSqrt(const Node &node, Style style) {
        const float em = Em(style);
        // KaTeX's sqrt geometry: the rule is 0.04em, and the clearance above the body is
        // theta + phi/4, where phi is the x-height in display style and theta otherwise.
        const float theta = 0.04f * em;
        const float phi = style == Style::Display ? 0.431f * em : theta;
        float clearance = theta + phi * 0.25f;

        const MathBox body = Layout(node.kids[0], style);
        const float need = body.h + body.d + clearance + theta;
        const SizedGlyph radical = PickSized(0x221A, need / em);

        float imageHeight = radical.ok ? (radical.ink.h + radical.ink.d) * em : 0.0f;
        float scale = 1.0f;
        if (imageHeight < need) {
            // Never shrunk: a short radical keeps its natural size, and the surplus is shared out.
            scale = imageHeight > 0.0f ? need / imageHeight : 1.0f;
            imageHeight = need;
        }
        // A surd taller than it has to be is centred on the body: half of the surplus goes above,
        // half below. Without this a short body sits at the bottom of a tall radical.
        if (imageHeight - theta > body.h + body.d + clearance)
            clearance = (clearance + (imageHeight - theta) - body.h - body.d) * 0.5f;

        const float barTop = -(body.h + clearance + theta);

        float inkH = 0.0f, inkD = 0.0f, radicalW = 0.0f;
        if (radical.ok) {
            inkH = radical.ink.h * em * scale;
            inkD = radical.ink.d * em * scale;
            radicalW = radical.ink.w * em;
        }
        const float radicalBaseline = barTop + inkH;
        const float blockH = -barTop;
        const float blockD = std::max(body.d, radicalBaseline + inkD);

        MathBox out;
        float x = 0.0f;
        if (node.hasIndex && node.kids.size() > 1) {
            const MathBox index = Layout(node.kids[1], ScriptStyle(style));
            // TeX's \r@@t: the degree is raised by 0.6 * (height - depth) of the radical block, which
            // tucks it against the surd's shoulder instead of floating above the rule.
            const float y = -0.6f * (blockH - blockD);
            detail::Append(out, index, 0.0f, y);
            x = index.w + 0.04f * em;
            out.h = std::max(out.h, -y + index.h);
        }

        if (radical.ok)
            AddGlyph(out, *radical.face, L"\u221A", x, radicalBaseline, radicalW, em, scale);

        // The surd glyph carries no vinculum of its own -- its highest point is its right-hand end --
        // so the bar is drawn from the advance width across the body. Starting it earlier puts a
        // rectangle above the diagonal, which is what a bar that looks shifted left and too high is.
        const float bodyX = x + radicalW;
        detail::Append(out, body, bodyX, 0.0f);

        DrawOp bar;
        bar.kind = DrawOp::Kind::Rule;
        bar.rule = { bodyX, barTop, bodyX + body.w, barTop + theta };
        out.ops.push_back(bar);

        out.w = bodyX + body.w;
        out.h = std::max(out.h, blockH);
        out.d = blockD;
        return out;
    }

    MathBox LayoutScripts(const Node &node, Style style) {
        const float em = Em(style);
        const Style inner = ScriptStyle(style);
        const MathBox base = Layout(node.kids[0], style);
        const MathBox sup = node.hasSup ? Layout(node.kids[1], inner) : MathBox{};
        const MathBox sub = node.hasSub ? Layout(node.kids[2], inner) : MathBox{};
        const bool stacked = node.limits && (style == Style::Display ||
                                             node.kids[0].kind == Node::Kind::Text);

        MathBox out;
        if (stacked) {
            // KaTeX's big-operator spacing: the gap to a limit is at least spacing1/2, and enough
            // that the limit's own ink clears spacing3/4.
            const float supKern = std::max(0.111f * em, 0.2f * em - sup.d);
            const float subKern = std::max(0.166f * em, 0.6f * em - sub.h);
            out.w = std::max({ base.w, sup.w, sub.w });
            detail::Append(out, base, (out.w - base.w) * 0.5f, 0.0f);
            out.h = base.h;
            out.d = base.d;
            if (node.hasSup) {
                const float y = -(base.h + supKern + sup.d);
                detail::Append(out, sup, (out.w - sup.w) * 0.5f, y);
                out.h = std::max(out.h, -y + sup.h);
            }
            if (node.hasSub) {
                const float y = base.d + subKern + sub.h;
                detail::Append(out, sub, (out.w - sub.w) * 0.5f, y);
                out.d = std::max(out.d, y + sub.d);
            }
            return out;
        }

        const float scriptSpace = 0.05f * em;
        // TeX rule 18: the superscript clears the nucleus's italic correction, the subscript does not
        // -- which is what slides an integral's upper limit out past its hook.
        const float supX = base.w + base.italic + scriptSpace;
        const float subX = base.w + scriptSpace;
        detail::Append(out, base, 0.0f, 0.0f);
        out.h = base.h;
        out.d = base.d;
        float width = std::max(supX, subX);
        if (node.hasSup) {
            // TeX's superscript drop and minimum: max(height - sup_drop, sup1). Raising it by the
            // base's full height is what made a scripted letter as tall as an ascender plus a
            // script, and every radical above it grew to match.
            const float y = -std::max(base.h - 0.386f * em, 0.413f * em);
            detail::Append(out, sup, supX, y);
            out.h = std::max(out.h, -y + sup.h);
            width = std::max(width, supX + sup.w);
        }
        if (node.hasSub) {
            const float y = std::max(base.d + 0.05f * em, 0.15f * em);
            detail::Append(out, sub, subX, y);
            out.d = std::max(out.d, y + sub.d);
            width = std::max(width, subX + sub.w);
        }
        out.w = width + scriptSpace;
        return out;
    }

    MathBox LayoutDelimited(const Node &node, Style style) {
        const float em = Em(style);
        const MathBox body = Layout(node.kids[0], style);
        // TeX centres a delimiter on the math axis, not on the box of what it encloses: two
        // delimited groups in one line have to line up with each other even when the contents have
        // different heights. The size needed is also measured about that axis, from tex.web's
        // make_left_right: 901/500 of the distance, or twice it less 5pt, whichever is larger.
        const float axis = 0.25f * em;
        const float maxDist = std::max(body.h - axis, body.d + axis);
        const float totalHeight = std::max(maxDist * 1.802f, 2.0f * maxDist - 0.5f * em);
        const float need = totalHeight / em;

        MathBox out;
        float x = 0.0f;
        const float centre = -axis;

        const wchar_t open = node.text.empty() ? 0 : node.text[0];
        const wchar_t close = node.close.empty() ? 0 : node.close[0];

        // One delimiter: the smallest step that nearly covers the body, fitted to exactly the height
        // asked for and centred on the axis. Without the fit, a four-step staircase leaves the pair
        // visibly taller than the fraction between them.
        auto place = [&](wchar_t ch, const std::wstring &text) {
            const SizedGlyph glyph = PickSized(ch, need);
            if (!glyph.ok) return;
            const float natural = glyph.ink.h + glyph.ink.d;
            const float scale = natural < need ? need / natural : 1.0f;   // stretched, never squashed
            const float h = glyph.ink.h * em * scale;
            const float d = glyph.ink.d * em * scale;
            const float w = glyph.ink.w * em;
            const float y = centre - (d - h) * 0.5f;
            AddGlyph(out, *glyph.face, text, x, y, w, em, scale);
            out.h = std::max(out.h, -y + h);
            out.d = std::max(out.d, y + d);
            x += w;
        };

        if (open) place(open, node.text);

        detail::Append(out, body, x, 0.0f);
        x += body.w;
        out.h = std::max(out.h, body.h);
        out.d = std::max(out.d, body.d);

        if (close) place(close, node.close);

        out.w = x;
        return out;
    }

    MathBox LayoutBigOp(const Node &node, Style style) {
        const bool display = style == Style::Display;

        wchar_t ch = 0;
        bool ams = false;
        if (node.text == L"sum") ch = 0x2211;
        else if (node.text == L"prod") ch = 0x220F;
        else if (node.text == L"coprod") ch = 0x2210;
        else if (node.text == L"int") ch = 0x222B;
        else if (node.text == L"iint") { ch = 0x222C; ams = true; }
        else if (node.text == L"iiint") { ch = 0x222D; ams = true; }
        else if (node.text == L"oint") { ch = 0x222E; ams = true; }

        // A big operator is a Size glyph, not an ordinary one at a larger size: Main has no sum at
        // all, and its integral is the inline one. Size2 is the display form and Size1 the inline
        // one, which is the staircase KaTeX itself uses.
        MathFace *face = display ? &fonts_.size2 : &fonts_.size1;
        GlyphEm ink = face->ok() ? face->Ink(ch) : GlyphEm{};
        if (ink.w <= 0.0f && ams) { face = &fonts_.ams; ink = face->Ink(ch); }
        if (ink.w <= 0.0f) { face = &fonts_.main; ink = face->Ink(ch); }
        if (ink.w <= 0.0f) { face = display ? &fonts_.size1 : &fonts_.size2; ink = face->Ink(ch); }

        const float em = Em(style);
        MathBox box;
        box.w = ink.w * em;
        box.h = ink.h * em;
        box.d = ink.d * em;
        box.italic = ink.right * em;
        // TeX declares the display sum/prod/coprod a little taller and deeper than their ink (1.05 /
        // 0.55 against 0.95 / 0.45): that slack is what keeps the limits off the glyph.
        if (display && (ch == 0x2211 || ch == 0x220F || ch == 0x2210)) {
            box.h = 1.05f * em;
            box.d = 0.55f * em;
        }
        AddGlyph(box, *face, std::wstring(1, ch), 0.0f, 0.0f, box.w, em);
        return box;
    }

    MathFonts &fonts_;
    float base_;
};

}  // namespace miculaext
