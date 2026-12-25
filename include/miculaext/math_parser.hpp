#pragma once

// LaTeX math -> a presentation tree.
//
// The presentation tree keeps atom spacing, radical indices and delimiter pairs.
// The subset is the one the renderer can draw today; anything else becomes an error node rather than
// throwing, so a half-typed formula still shows something.

#include <cwctype>
#include <cwchar>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace miculaext {

enum class AtomClass { Ord, Op, Bin, Rel, Open, Close, Punct, Inner };

struct Node {
    enum class Kind {
        None,       // an absent script
        Symbol,     // one glyph
        Row,        // a sequence
        Frac,
        Sqrt,
        Scripts,    // kids: base, superscript, subscript
        Delimited,  // kids: body; `text` opens and `close` closes
        BigOp,      // text is the command name: sum, prod, int, ...
        Text,       // upright words: \text, \sin, \lim
        Space,      // em is the width
    };

    Kind kind = Kind::None;
    AtomClass cls = AtomClass::Ord;
    std::wstring text;
    std::wstring close;
    float em = 0.0f;
    bool italic = false;
    bool error = false;
    bool limits = false;   // a big operator, or lim/max: limits go above and below when displayed
    bool hasSup = false;
    bool hasSub = false;
    bool hasIndex = false;
    std::vector<Node> kids;
};

struct Parsed {
    Node root;
    bool error = false;
};

class ParseError : public std::runtime_error {
public:
    explicit ParseError(const std::string &what) : std::runtime_error(what) {}
};

namespace detail {

struct SymbolDef {
    const wchar_t *name;
    wchar_t ch;
    AtomClass cls;
    bool italic;
};

// Lower-case Greek is italic in TeX, upper-case is upright, which is why `italic` is per entry.
inline const SymbolDef kSymbols[] = {
    { L"alpha", 0x03B1, AtomClass::Ord, true },  { L"beta", 0x03B2, AtomClass::Ord, true },
    { L"gamma", 0x03B3, AtomClass::Ord, true },  { L"delta", 0x03B4, AtomClass::Ord, true },
    { L"epsilon", 0x03B5, AtomClass::Ord, true },{ L"varepsilon", 0x03B5, AtomClass::Ord, true },
    { L"zeta", 0x03B6, AtomClass::Ord, true },   { L"eta", 0x03B7, AtomClass::Ord, true },
    { L"theta", 0x03B8, AtomClass::Ord, true },  { L"vartheta", 0x03D1, AtomClass::Ord, true },
    { L"iota", 0x03B9, AtomClass::Ord, true },   { L"kappa", 0x03BA, AtomClass::Ord, true },
    { L"lambda", 0x03BB, AtomClass::Ord, true }, { L"mu", 0x03BC, AtomClass::Ord, true },
    { L"nu", 0x03BD, AtomClass::Ord, true },     { L"xi", 0x03BE, AtomClass::Ord, true },
    { L"pi", 0x03C0, AtomClass::Ord, true },     { L"varpi", 0x03D6, AtomClass::Ord, true },
    { L"rho", 0x03C1, AtomClass::Ord, true },    { L"sigma", 0x03C3, AtomClass::Ord, true },
    { L"varsigma", 0x03C2, AtomClass::Ord, true },{ L"tau", 0x03C4, AtomClass::Ord, true },
    { L"upsilon", 0x03C5, AtomClass::Ord, true },{ L"phi", 0x03C6, AtomClass::Ord, true },
    { L"varphi", 0x03D5, AtomClass::Ord, true }, { L"chi", 0x03C7, AtomClass::Ord, true },
    { L"psi", 0x03C8, AtomClass::Ord, true },    { L"omega", 0x03C9, AtomClass::Ord, true },
    { L"Gamma", 0x0393, AtomClass::Ord, false }, { L"Delta", 0x0394, AtomClass::Ord, false },
    { L"Theta", 0x0398, AtomClass::Ord, false }, { L"Lambda", 0x039B, AtomClass::Ord, false },
    { L"Xi", 0x039E, AtomClass::Ord, false },    { L"Pi", 0x03A0, AtomClass::Ord, false },
    { L"Sigma", 0x03A3, AtomClass::Ord, false }, { L"Upsilon", 0x03A5, AtomClass::Ord, false },
    { L"Phi", 0x03A6, AtomClass::Ord, false },   { L"Psi", 0x03A8, AtomClass::Ord, false },
    { L"Omega", 0x03A9, AtomClass::Ord, false },

    { L"cdot", 0x22C5, AtomClass::Bin, false },  { L"times", 0x00D7, AtomClass::Bin, false },
    { L"div", 0x00F7, AtomClass::Bin, false },   { L"pm", 0x00B1, AtomClass::Bin, false },
    { L"mp", 0x2213, AtomClass::Bin, false },    { L"ast", 0x2217, AtomClass::Bin, false },
    { L"star", 0x22C6, AtomClass::Bin, false },  { L"circ", 0x2218, AtomClass::Bin, false },
    { L"bullet", 0x2219, AtomClass::Bin, false },{ L"cup", 0x222A, AtomClass::Bin, false },
    { L"cap", 0x2229, AtomClass::Bin, false },   { L"oplus", 0x2295, AtomClass::Bin, false },
    { L"otimes", 0x2297, AtomClass::Bin, false },{ L"setminus", 0x2216, AtomClass::Bin, false },

    { L"le", 0x2264, AtomClass::Rel, false },    { L"leq", 0x2264, AtomClass::Rel, false },
    { L"ge", 0x2265, AtomClass::Rel, false },    { L"geq", 0x2265, AtomClass::Rel, false },
    { L"ne", 0x2260, AtomClass::Rel, false },    { L"neq", 0x2260, AtomClass::Rel, false },
    { L"approx", 0x2248, AtomClass::Rel, false },{ L"equiv", 0x2261, AtomClass::Rel, false },
    { L"sim", 0x223C, AtomClass::Rel, false },   { L"simeq", 0x2243, AtomClass::Rel, false },
    { L"cong", 0x2245, AtomClass::Rel, false },  { L"propto", 0x221D, AtomClass::Rel, false },
    { L"to", 0x2192, AtomClass::Rel, false },    { L"rightarrow", 0x2192, AtomClass::Rel, false },
    { L"leftarrow", 0x2190, AtomClass::Rel, false }, { L"Rightarrow", 0x21D2, AtomClass::Rel, false },
    { L"Leftarrow", 0x21D0, AtomClass::Rel, false }, { L"leftrightarrow", 0x2194, AtomClass::Rel, false },
    { L"in", 0x2208, AtomClass::Rel, false },    { L"notin", 0x2209, AtomClass::Rel, false },
    { L"subset", 0x2282, AtomClass::Rel, false },{ L"subseteq", 0x2286, AtomClass::Rel, false },
    { L"supset", 0x2283, AtomClass::Rel, false },{ L"supseteq", 0x2287, AtomClass::Rel, false },
    { L"perp", 0x22A5, AtomClass::Rel, false },  { L"parallel", 0x2225, AtomClass::Rel, false },

    { L"infty", 0x221E, AtomClass::Ord, false }, { L"partial", 0x2202, AtomClass::Ord, false },
    { L"nabla", 0x2207, AtomClass::Ord, false }, { L"forall", 0x2200, AtomClass::Ord, false },
    { L"exists", 0x2203, AtomClass::Ord, false },{ L"emptyset", 0x2205, AtomClass::Ord, false },
    { L"angle", 0x2220, AtomClass::Ord, false }, { L"degree", 0x00B0, AtomClass::Ord, false },
    { L"prime", 0x2032, AtomClass::Ord, false }, { L"ldots", 0x2026, AtomClass::Ord, false },
    { L"dots", 0x2026, AtomClass::Ord, false },  { L"cdots", 0x22EF, AtomClass::Ord, false },
    { L"aleph", 0x2135, AtomClass::Ord, false }, { L"hbar", 0x210F, AtomClass::Ord, false },
    { L"ell", 0x2113, AtomClass::Ord, true },    { L"Re", 0x211C, AtomClass::Ord, false },
    { L"Im", 0x2111, AtomClass::Ord, false },    { L"neg", 0x00AC, AtomClass::Ord, false },
    { L"lnot", 0x00AC, AtomClass::Ord, false },  { L"wedge", 0x2227, AtomClass::Bin, false },
    { L"vee", 0x2228, AtomClass::Bin, false },   { L"langle", 0x27E8, AtomClass::Open, false },
    { L"rangle", 0x27E9, AtomClass::Close, false }, { L"lfloor", 0x230A, AtomClass::Open, false },
    { L"rfloor", 0x230B, AtomClass::Close, false }, { L"lceil", 0x2308, AtomClass::Open, false },
    { L"rceil", 0x2309, AtomClass::Close, false },  { L"vert", 0x007C, AtomClass::Ord, false },
    { L"Vert", 0x2016, AtomClass::Ord, false },
};

inline const wchar_t *const kFunctions[] = {
    L"sin", L"cos", L"tan", L"cot", L"sec", L"csc", L"arcsin", L"arccos", L"arctan",
    L"sinh", L"cosh", L"tanh", L"coth", L"log", L"ln", L"lg", L"exp", L"det", L"gcd",
    L"dim", L"ker", L"hom", L"arg", L"deg",
};

inline const wchar_t *const kLimitFunctions[] = { L"lim", L"max", L"min", L"sup", L"inf" };

inline const wchar_t *const kBigOps[] = { L"sum", L"prod", L"coprod", L"int", L"iint",
                                          L"iiint", L"oint" };

inline bool In(const wchar_t *name, const wchar_t *const *table, size_t count) {
    for (size_t i = 0; i < count; i++)
        if (wcscmp(name, table[i]) == 0) return true;
    return false;
}

template <size_t N>
inline bool In(const wchar_t *name, const wchar_t *const (&table)[N]) {
    return In(name, table, N);
}

inline wchar_t DelimiterChar(const std::wstring &name) {
    if (name == L"{") return L'{';
    if (name == L"}") return L'}';
    if (name == L"|") return 0x2016;
    if (name == L"langle") return 0x27E8;
    if (name == L"rangle") return 0x27E9;
    if (name == L"lfloor") return 0x230A;
    if (name == L"rfloor") return 0x230B;
    if (name == L"lceil") return 0x2308;
    if (name == L"rceil") return 0x2309;
    if (name == L"vert") return 0x007C;
    if (name == L"Vert") return 0x2016;
    return 0;
}

}  // namespace detail

class MathParser {
public:
    explicit MathParser(const std::wstring &source) : s_(source) {}

    Parsed Parse() {
        Parsed parsed;
        parsed.root = ParseRow(0);
        SkipSpace();
        if (!Eof()) Fail(L"unexpected trailing input");
        parsed.error = error_;
        return parsed;
    }

private:
    bool Eof() const { return pos_ >= s_.size(); }
    wchar_t Peek() const { return pos_ < s_.size() ? s_[pos_] : L'\0'; }

    void SkipSpace() {
        while (!Eof() && (Peek() == L' ' || Peek() == L'\t' || Peek() == L'\r' || Peek() == L'\n'))
            ++pos_;
    }

    bool AtCommand(const wchar_t *name) const {
        if (pos_ >= s_.size() || s_[pos_] != L'\\') return false;
        const std::wstring_view tail(s_.c_str() + pos_ + 1);
        const size_t n = wcslen(name);
        if (tail.size() < n || tail.substr(0, n) != name) return false;
        return tail.size() == n || !std::iswalpha(tail[n]);
    }

    std::wstring ReadName() {
        // The backslash has already been consumed.
        std::wstring name;
        while (!Eof() && std::iswalpha(Peek())) name.push_back(s_[pos_++]);
        if (name.empty() && !Eof()) name.push_back(s_[pos_++]);   // \, \{ \| ...
        return name;
    }

    void Expect(wchar_t c) {
        SkipSpace();
        if (Peek() != c) Fail(L"missing closing delimiter");
        ++pos_;
    }

    Node Fail(const wchar_t *what) {
        error_ = true;
        Node node;
        node.kind = Node::Kind::Text;
        node.text = what;
        node.error = true;
        return node;
    }

    Node MakeSymbol(wchar_t ch, AtomClass cls, bool italic) {
        Node node;
        node.kind = Node::Kind::Symbol;
        node.text.assign(1, ch);
        node.cls = cls;
        node.italic = italic;
        return node;
    }

    Node ParseRow(wchar_t stop) {
        Node row;
        row.kind = Node::Kind::Row;
        for (;;) {
            SkipSpace();
            if (Eof()) break;
            if (stop && Peek() == stop) break;
            if (AtCommand(L"right")) break;
            row.kids.push_back(ParseItem());
        }
        return row;
    }

    Node ParseItem() {
        Node base = ParseAtom();
        Node sup, sub;
        bool hasSup = false, hasSub = false;
        for (;;) {
            SkipSpace();
            if (Peek() == L'^' && !hasSup) {
                ++pos_;
                sup = ParseScriptArg();
                hasSup = true;
            } else if (Peek() == L'_' && !hasSub) {
                ++pos_;
                sub = ParseScriptArg();
                hasSub = true;
            } else {
                break;
            }
        }
        if (!hasSup && !hasSub) return base;
        Node node;
        node.kind = Node::Kind::Scripts;
        node.cls = base.cls;
        node.limits = base.limits;
        node.kids.push_back(std::move(base));
        node.kids.push_back(hasSup ? std::move(sup) : Node{});
        node.kids.push_back(hasSub ? std::move(sub) : Node{});
        node.hasSup = hasSup;
        node.hasSub = hasSub;
        return node;
    }

    Node ParseScriptArg() {
        SkipSpace();
        if (Peek() == L'{') {
            ++pos_;
            Node row = ParseRow(L'}');
            Expect(L'}');
            return row;
        }
        return ParseAtom();
    }

    Node ParseNumber() {
        Node node;
        node.kind = Node::Kind::Symbol;
        node.cls = AtomClass::Ord;
        while (!Eof() && std::iswdigit(Peek())) node.text.push_back(s_[pos_++]);
        if (Peek() == L'.') {
            node.text.push_back(s_[pos_++]);
            while (!Eof() && std::iswdigit(Peek())) node.text.push_back(s_[pos_++]);
        }
        return node;
    }

    Node ParseAtom() {
        SkipSpace();
        if (Eof()) return Fail(L"unexpected end");
        const wchar_t c = Peek();

        if (c == L'{') {
            ++pos_;
            Node row = ParseRow(L'}');
            Expect(L'}');
            return row;
        }
        if (c == L'\\') return ParseCommand();
        if (std::iswdigit(c) || (c == L'.' && pos_ + 1 < s_.size() && std::iswdigit(s_[pos_ + 1])))
            return ParseNumber();
        if (std::iswalpha(c)) {
            ++pos_;
            return MakeSymbol(c, AtomClass::Ord, true);   // a variable is italic
        }

        ++pos_;
        switch (c) {
        case L'+': return MakeSymbol(L'+', AtomClass::Bin, false);
        case L'-': return MakeSymbol(0x2212, AtomClass::Bin, false);
        case L'=': return MakeSymbol(L'=', AtomClass::Rel, false);
        case L'<': return MakeSymbol(L'<', AtomClass::Rel, false);
        case L'>': return MakeSymbol(L'>', AtomClass::Rel, false);
        case L'(': return MakeSymbol(L'(', AtomClass::Open, false);
        case L')': return MakeSymbol(L')', AtomClass::Close, false);
        case L'[': return MakeSymbol(L'[', AtomClass::Open, false);
        case L']': return MakeSymbol(L']', AtomClass::Close, false);
        case L'|': return MakeSymbol(L'|', AtomClass::Ord, false);
        case L',': return MakeSymbol(L',', AtomClass::Punct, false);
        case L'*': return MakeSymbol(0x2217, AtomClass::Bin, false);
        case L'\'' : return MakeSymbol(0x2032, AtomClass::Ord, false);
        default: return Fail(L"unexpected character");
        }
    }

    Node ParseCommand() {
        ++pos_;   // backslash
        const std::wstring name = ReadName();
        if (name.empty()) return Fail(L"bare backslash");

        if (name == L"frac" || name == L"dfrac" || name == L"tfrac") {
            Node node;
            node.kind = Node::Kind::Frac;
            node.kids.push_back(ParseScriptArg());
            node.kids.push_back(ParseScriptArg());
            return node;
        }
        if (name == L"sqrt") {
            Node node;
            node.kind = Node::Kind::Sqrt;
            Node index;
            SkipSpace();
            if (Peek() == L'[') {
                ++pos_;
                index = ParseRow(L']');
                Expect(L']');
                node.hasIndex = true;
            }
            node.kids.push_back(ParseScriptArg());   // body
            node.kids.push_back(std::move(index));   // index, or None
            return node;
        }
        if (name == L"text" || name == L"mathrm" || name == L"textrm" || name == L"mbox" ||
            name == L"operatorname") {
            Node node;
            node.kind = Node::Kind::Text;
            node.text = ReadRawGroup();
            node.cls = (name == L"operatorname") ? AtomClass::Op : AtomClass::Ord;
            return node;
        }
        if (name == L"left") {
            const wchar_t open = ReadDelimiter();
            Node body = ParseRow(0);
            if (!AtCommand(L"right")) return Fail(L"\\left without \\right");
            ++pos_;   // backslash
            ReadName();   // "right"
            const wchar_t close = ReadDelimiter();
            Node node;
            node.kind = Node::Kind::Delimited;
            node.cls = AtomClass::Inner;
            node.text.assign(1, open);
            node.close.assign(1, close);
            node.kids.push_back(std::move(body));
            return node;
        }
        if (name == L"right") return Fail(L"\\right without \\left");

        if (detail::In(name.c_str(), detail::kBigOps)) {
            Node node;
            node.kind = Node::Kind::BigOp;
            node.text = name;
            node.cls = AtomClass::Op;
            // An integral's limits sit beside it; a sum's go above and below when displayed.
            node.limits = name == L"sum" || name == L"prod" || name == L"coprod";
            return node;
        }
        if (detail::In(name.c_str(), detail::kLimitFunctions)) {
            Node node;
            node.kind = Node::Kind::Text;
            node.text = name;
            node.cls = AtomClass::Op;
            node.limits = true;
            return node;
        }
        if (detail::In(name.c_str(), detail::kFunctions)) {
            Node node;
            node.kind = Node::Kind::Text;
            node.text = name;
            node.cls = AtomClass::Op;
            return node;
        }

        if (name == L",") { Node n; n.kind = Node::Kind::Space; n.em = 3.0f / 18.0f; return n; }
        if (name == L":") { Node n; n.kind = Node::Kind::Space; n.em = 4.0f / 18.0f; return n; }
        if (name == L";") { Node n; n.kind = Node::Kind::Space; n.em = 5.0f / 18.0f; return n; }
        if (name == L"!") { Node n; n.kind = Node::Kind::Space; n.em = -3.0f / 18.0f; return n; }
        if (name == L"quad") { Node n; n.kind = Node::Kind::Space; n.em = 1.0f; return n; }
        if (name == L"qquad") { Node n; n.kind = Node::Kind::Space; n.em = 2.0f; return n; }

        for (const auto &symbol : detail::kSymbols) {
            if (name == symbol.name)
                return MakeSymbol(symbol.ch, symbol.cls, symbol.italic);
        }

        if (name == L"{") return MakeSymbol(L'{', AtomClass::Open, false);
        if (name == L"}") return MakeSymbol(L'}', AtomClass::Close, false);
        if (name == L"|") return MakeSymbol(0x2016, AtomClass::Ord, false);
        if (name == L"%") return MakeSymbol(L'%', AtomClass::Ord, false);
        if (name == L"&") return MakeSymbol(L'&', AtomClass::Bin, false);
        if (name == L"#") return MakeSymbol(L'#', AtomClass::Ord, false);
        if (name == L"$") return MakeSymbol(L'$', AtomClass::Ord, false);
        if (name == L"_") return MakeSymbol(L'_', AtomClass::Ord, false);
        if (name == L" ") { Node n; n.kind = Node::Kind::Space; n.em = 0.25f; return n; }

        error_ = true;
        Node node;
        node.kind = Node::Kind::Text;
        node.text = L"\\" + name;
        node.error = true;
        return node;
    }

    wchar_t ReadDelimiter() {
        SkipSpace();
        if (Eof()) return 0;
        if (Peek() == L'\\') {
            ++pos_;
            const std::wstring name = ReadName();
            if (name == L"{") return L'{';
            if (name == L"}") return L'}';
            return detail::DelimiterChar(name);
        }
        const wchar_t c = s_[pos_++];
        return c == L'.' ? 0 : c;
    }

    // The argument of \text: taken literally rather than parsed, with braces nested and \{ \} kept.
    std::wstring ReadRawGroup() {
        SkipSpace();
        if (Peek() != L'{') return std::wstring();
        ++pos_;
        std::wstring out;
        int depth = 1;
        while (!Eof()) {
            const wchar_t c = s_[pos_++];
            if (c == L'\\' && !Eof()) {
                const wchar_t next = s_[pos_++];
                if (next == L'{' || next == L'}' || next == L'\\' || next == L'%')
                    out.push_back(next);
                else {
                    out.push_back(L'\\');
                    out.push_back(next);
                }
                continue;
            }
            if (c == L'{') { ++depth; out.push_back(c); continue; }
            if (c == L'}') {
                if (--depth == 0) break;
                out.push_back(c);
                continue;
            }
            out.push_back(c);
        }
        return out;
    }

    const std::wstring &s_;
    size_t pos_ = 0;
    bool error_ = false;
};

inline Parsed ParseLatex(const std::wstring &source) {
    return MathParser(source).Parse();
}

}  // namespace miculaext
