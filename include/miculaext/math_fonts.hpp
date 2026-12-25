#pragma once

// The faces the math renderer draws with.
//
// They are KaTeX's, shipped beside this header in `fonts/`: KaTeX_Main for upright letters, digits
// and operators, KaTeX_Math for italic variables, KaTeX_AMS for the operators Main does not have,
// and Size1..4 for the delimiters and radicals that have to grow.
//
// **The measurements come from the outline, not from the font's line box.** A line box is the same
// for "x" and for "b", and a fraction measured with it comes out as tall as if every letter were a
// "b"; a superscript placed from it floats. `IDWriteFontFace::GetGlyphRunOutline` at an em size of
// one gives the glyph's own extent in em, which is what a box needs -- and it is cached per
// character, so the geometry is built once.
//
// This is also why the loader here does not go through `micula::Font::FromFile`: that hands back an
// `IDWriteTextFormat`, which is what drawing needs, and a text format does not hand back the face.

#include <micula/micula.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <string_view>
#include <wrl/client.h>

namespace miculaext {

// A glyph's box, in em. `w` is the advance -- what the pen moves -- while `h` and `d` are the ink
// above and below the baseline, and `right` is how far the ink reaches past the advance (the italic
// correction a following superscript has to clear).
struct GlyphEm {
    float w = 0.0f;
    float h = 0.0f;
    float d = 0.0f;
    float right = 0.0f;
};

// One face at one size: the format to draw with, and where its baseline sits inside the line box.
// `Painter::Text` centres the line box in the rectangle it is given, so a glyph is placed by
// drawing it in a rectangle exactly one line box tall whose top is `baseline - y`.
struct TextStyle {
    IDWriteTextFormat *format = nullptr;
    float baseline = 0.0f;
    float lineHeight = 0.0f;
};

class MathFace {
public:
    MathFace() = default;
    ~MathFace() { Release(); }
    MathFace(const MathFace &) = delete;
    MathFace &operator=(const MathFace &) = delete;

    bool Load(const std::wstring &path, IDWriteFactory *dw);
    bool LoadResource(HMODULE module, const wchar_t *name, IDWriteFactory *dw);
    void Release();

    bool ok() const { return face_ != nullptr; }

    // The format for this size, made once. Sizes are few -- the base size and its script steps.
    const TextStyle *At(float size);

    GlyphEm Ink(wchar_t ch);
    // The design metrics as DirectWrite reports them, for checking an ink box against the numbers
    // a TeX font declares.
    bool RawMetrics(wchar_t ch, DWRITE_GLYPH_METRICS *out);
    // A layout for one run, drawn at its own origin so nothing is clipped to a line box: a Size3
    // delimiter is taller than the box the format reports for a line.
    IDWriteTextLayout *MakeLayout(const std::wstring &text, float size);
    float Width(const std::wstring &text, float size);
    float Ascent() const { return ascent_; }    // em
    float Descent() const { return descent_; }  // em

private:
    bool Open(IDWriteFontFile *file);
    Microsoft::WRL::ComPtr<IDWriteInMemoryFontFileLoader> loader_;
    IDWriteFactory *dw_ = nullptr;  // borrowed: micula's factory outlives every window
    IDWriteFontCollection1 *collection_ = nullptr;
    IDWriteFontFace *face_ = nullptr;
    DWRITE_FONT_METRICS metrics_{};
    std::wstring family_;
    float ascent_ = 0.75f;
    float descent_ = 0.25f;
    std::map<int, TextStyle> styles_;
    std::map<wchar_t, GlyphEm> ink_;
};

enum class FaceKind { Main, Italic, AMS, Size1, Size2, Size3, Size4 };

// The seven faces, loaded from a directory or application resources.
struct MathFonts {
    MathFace main, italic, ams, size1, size2, size3, size4;

    // `dir` is the directory the TTFs are in; a trailing separator is optional.
    bool Load(const std::wstring &dir);
    bool LoadBuiltin(HMODULE module = nullptr);
    static std::string_view FontLicense(HMODULE module = nullptr);
    static std::string_view UpstreamNotice(HMODULE module = nullptr);
    bool ok() const {
        return main.ok() && italic.ok() && ams.ok() && size1.ok() &&
               size2.ok() && size3.ok() && size4.ok();
    }

    MathFace &face(FaceKind kind) {
        switch (kind) {
        case FaceKind::Italic: return italic;
        case FaceKind::AMS:    return ams;
        case FaceKind::Size1:  return size1;
        case FaceKind::Size2:  return size2;
        case FaceKind::Size3:  return size3;
        case FaceKind::Size4:  return size4;
        default:               return main;
        }
    }
};

// ---------------------------------------------------------------- implementation

namespace detail {

// Path geometries for glyph outlines are device independent, so one factory serves every face.
inline ID2D1Factory *GlyphFactory() {
    static ID2D1Factory *factory = nullptr;
    if (!factory) D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &factory);
    return factory;
}

inline std::wstring JoinPath(const std::wstring &dir, const wchar_t *file) {
    if (dir.empty()) return file;
    const wchar_t last = dir.back();
    return (last == L'\\' || last == L'/') ? dir + file : dir + L"\\" + file;
}

}  // namespace detail

inline bool MathFace::Load(const std::wstring &path, IDWriteFactory *dw) {
    Release();
    if (!dw) return false;
    dw_ = dw;

    Microsoft::WRL::ComPtr<IDWriteFontFile> file;
    return SUCCEEDED(dw->CreateFontFileReference(path.c_str(), nullptr, &file)) && Open(file.Get());
}

namespace detail {
inline std::string_view ResourceBytes(HMODULE module, const wchar_t *name) {
    auto info = FindResourceW(module, name, MAKEINTRESOURCEW(10));
    if (!info) return {};
    auto data = LockResource(LoadResource(module, info));
    return data ? std::string_view(static_cast<const char *>(data), SizeofResource(module, info))
                : std::string_view{};
}

} // namespace detail

inline std::string_view MathFonts::FontLicense(HMODULE module) {
    return detail::ResourceBytes(module, L"MICULA_MATH_OFL");
}

inline std::string_view MathFonts::UpstreamNotice(HMODULE module) {
    return detail::ResourceBytes(module, L"MICULA_MATH_UPSTREAM");
}

inline bool MathFace::LoadResource(HMODULE module, const wchar_t *name, IDWriteFactory *dw) {
    Release();
    if (!dw) return false;
    const auto data = detail::ResourceBytes(module, name);
    Microsoft::WRL::ComPtr<IDWriteFactory5> five;
    Microsoft::WRL::ComPtr<IDWriteFontFile> file;
    if (data.empty() || FAILED(dw->QueryInterface(IID_PPV_ARGS(&five))) ||
        FAILED(five->CreateInMemoryFontFileLoader(&loader_))) return false;
    if (FAILED(dw->RegisterFontFileLoader(loader_.Get()))) {
        loader_.Reset();
        return false;
    }
    dw_ = dw;
    // A null owner makes DirectWrite take its own copy of the font.
    if (SUCCEEDED(loader_->CreateInMemoryFontFileReference(dw, data.data(), UINT32(data.size()),
                                                           nullptr, &file)) && Open(file.Get())) return true;
    Release();
    return false;
}

inline bool MathFace::Open(IDWriteFontFile *file) {
    auto *dw = dw_;
    IDWriteFactory5 *five = nullptr;
    IDWriteFactory3 *three = nullptr;
    IDWriteFontSetBuilder *builder = nullptr;
    IDWriteFontSet *set = nullptr;
    IDWriteFontCollection1 *collection = nullptr;
    bool loaded = false;

    if (SUCCEEDED(dw->QueryInterface(IID_PPV_ARGS(&five))) && five &&
        SUCCEEDED(five->QueryInterface(IID_PPV_ARGS(&three))) && three &&
        SUCCEEDED(five->CreateFontSetBuilder(&builder)) && builder) {
        BOOL supported = FALSE;
        DWRITE_FONT_FILE_TYPE type = DWRITE_FONT_FILE_TYPE_UNKNOWN;
        DWRITE_FONT_FACE_TYPE faces = DWRITE_FONT_FACE_TYPE_UNKNOWN;
        UINT32 count = 0;
        if (SUCCEEDED(file->Analyze(&supported, &type, &faces, &count))) {
            for (UINT32 i = 0; i < count; i++) {
                IDWriteFontFaceReference *reference = nullptr;
                if (SUCCEEDED(three->CreateFontFaceReference(file, i, DWRITE_FONT_SIMULATIONS_NONE,
                                                             &reference)) && reference) {
                    builder->AddFontFaceReference(reference);
                    reference->Release();
                }
            }
        }
        if (SUCCEEDED(builder->CreateFontSet(&set)) && set &&
            SUCCEEDED(three->CreateFontCollectionFromFontSet(set, &collection)) && collection) {
            IDWriteFontFamily *family = nullptr;
            if (SUCCEEDED(collection->GetFontFamily(0, &family)) && family) {
                IDWriteLocalizedStrings *names = nullptr;
                if (SUCCEEDED(family->GetFamilyNames(&names)) && names) {
                    UINT32 index = 0;
                    BOOL exists = FALSE;
                    if (FAILED(names->FindLocaleName(L"en-us", &index, &exists)) || !exists) index = 0;
                    UINT32 length = 0;
                    if (SUCCEEDED(names->GetStringLength(index, &length)) && length) {
                        family_.resize((size_t)length + 1, L'\0');
                        if (SUCCEEDED(names->GetString(index, &family_[0], length + 1)))
                            family_.resize(length);
                        else
                            family_.clear();
                    }
                    names->Release();
                }
                IDWriteFont *font = nullptr;
                if (!family_.empty() &&
                    SUCCEEDED(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL,
                                                           DWRITE_FONT_STRETCH_NORMAL,
                                                           DWRITE_FONT_STYLE_NORMAL, &font)) &&
                    font) {
                    if (SUCCEEDED(font->CreateFontFace(&face_)) && face_) {
                        face_->GetMetrics(&metrics_);
                        const float units = (float)metrics_.designUnitsPerEm;
                        ascent_ = (float)metrics_.ascent / units;
                        descent_ = (float)metrics_.descent / units;
                        collection_ = collection;
                        collection_->AddRef();
                        loaded = true;
                    }
                    font->Release();
                }
                family->Release();
            }
        }
    }

    if (collection) collection->Release();
    if (set) set->Release();
    if (builder) builder->Release();
    if (three) three->Release();
    if (five) five->Release();
    return loaded;
}

inline void MathFace::Release() {
    for (auto &entry : styles_)
        if (entry.second.format) entry.second.format->Release();
    styles_.clear();
    ink_.clear();
    if (collection_) { collection_->Release(); collection_ = nullptr; }
    if (face_) { face_->Release(); face_ = nullptr; }
    if (loader_) {
        dw_->UnregisterFontFileLoader(loader_.Get());
        loader_.Reset();
    }
    family_.clear();
    dw_ = nullptr;
}

inline const TextStyle *MathFace::At(float size) {
    if (!dw_ || !collection_ || family_.empty()) return nullptr;
    const int key = (int)std::lround(size * 64.0f);
    auto found = styles_.find(key);
    if (found != styles_.end()) return &found->second;

    TextStyle style;
    if (SUCCEEDED(dw_->CreateTextFormat(family_.c_str(), collection_, DWRITE_FONT_WEIGHT_NORMAL,
                                        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                        size, L"", &style.format)) &&
        style.format) {
        style.format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        style.format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        style.format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        IDWriteTextLayout *layout = nullptr;
        if (SUCCEEDED(dw_->CreateTextLayout(L"X", 1, style.format, 1000.0f, 1000.0f, &layout)) &&
            layout) {
            DWRITE_LINE_METRICS metrics{};
            UINT32 got = 0;
            layout->GetLineMetrics(&metrics, 1, &got);
            style.baseline = metrics.baseline;
            style.lineHeight = metrics.height;
            layout->Release();
        }
    }
    auto placed = styles_.emplace(key, style);
    return &placed.first->second;
}

inline GlyphEm MathFace::Ink(wchar_t ch) {    auto found = ink_.find(ch);
    if (found != ink_.end()) return found->second;

    GlyphEm box;
    if (!face_) { ink_.emplace(ch, box); return box; }

    UINT32 code = (UINT32)ch;
    UINT16 glyph = 0;
    if (FAILED(face_->GetGlyphIndices(&code, 1, &glyph)) || glyph == 0) {
        ink_.emplace(ch, box);
        return box;
    }

    DWRITE_GLYPH_METRICS metrics{};
    if (FAILED(face_->GetDesignGlyphMetrics(&glyph, 1, &metrics, FALSE))) {
        ink_.emplace(ch, box);
        return box;
    }
    const float units = (float)metrics_.designUnitsPerEm;
    box.w = (float)metrics.advanceWidth / units;

    // At an em size of one the outline's bounds are the glyph's extent in em, with the baseline at
    // zero and y growing downwards -- the same space the renderer lays out in.
    if (ID2D1Factory *factory = detail::GlyphFactory()) {
        ID2D1PathGeometry *path = nullptr;
        ID2D1GeometrySink *sink = nullptr;
        if (SUCCEEDED(factory->CreatePathGeometry(&path)) && path &&
            SUCCEEDED(path->Open(&sink)) && sink) {
            const FLOAT advance = box.w;
            const HRESULT hr = face_->GetGlyphRunOutline(1.0f, &glyph, &advance, nullptr, 1,
                                                         FALSE, FALSE, sink);
            sink->Close();
            sink->Release();
            if (SUCCEEDED(hr)) {
                D2D1_RECT_F bounds{};
                if (SUCCEEDED(path->GetBounds(nullptr, &bounds))) {
                    box.h = bounds.top < 0.0f ? -bounds.top : 0.0f;
                    box.d = bounds.bottom > 0.0f ? bounds.bottom : 0.0f;
                    const float right = bounds.right - box.w;
                    box.right = right > 0.0f ? right : 0.0f;
                }
            }
        }
        if (path) path->Release();
    }

    ink_.emplace(ch, box);
    return box;
}

inline bool MathFace::RawMetrics(wchar_t ch, DWRITE_GLYPH_METRICS *out) {
    if (!face_ || !out) return false;
    UINT32 code = (UINT32)ch;
    UINT16 glyph = 0;
    if (FAILED(face_->GetGlyphIndices(&code, 1, &glyph)) || glyph == 0) return false;
    return SUCCEEDED(face_->GetDesignGlyphMetrics(&glyph, 1, out, FALSE));
}

inline float MathFace::Width(const std::wstring &text, float size) {
    const TextStyle *style = At(size);
    if (!style || !style->format || text.empty()) return 0.0f;
    IDWriteTextLayout *layout = MakeLayout(text, size);
    if (!layout) return 0.0f;
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);
    layout->Release();
    return metrics.widthIncludingTrailingWhitespace;
}

inline IDWriteTextLayout *MathFace::MakeLayout(const std::wstring &text, float size) {
    const TextStyle *style = At(size);
    if (!style || !style->format || text.empty()) return nullptr;
    IDWriteTextLayout *layout = nullptr;
    if (FAILED(dw_->CreateTextLayout(text.c_str(), (UINT32)text.size(), style->format, 100000.0f,
                                     100000.0f, &layout)))
        return nullptr;
    // The format centres a line in the box it is given, which is right for `DrawText` into a rect
    // and wrong here: this layout is drawn at its own origin, so the line has to start at the top.
    layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    return layout;
}

inline bool MathFonts::LoadBuiltin(HMODULE module) {
    auto *dw = micula::CurrentFonts().dw;
    return !FontLicense(module).empty() && !UpstreamNotice(module).empty() &&
        main.LoadResource(module, L"MICULA_MATH_MAIN", dw) &&
        italic.LoadResource(module, L"MICULA_MATH_ITALIC", dw) &&
        ams.LoadResource(module, L"MICULA_MATH_AMS", dw) &&
        size1.LoadResource(module, L"MICULA_MATH_SIZE1", dw) &&
        size2.LoadResource(module, L"MICULA_MATH_SIZE2", dw) &&
        size3.LoadResource(module, L"MICULA_MATH_SIZE3", dw) &&
        size4.LoadResource(module, L"MICULA_MATH_SIZE4", dw);
}

inline bool MathFonts::Load(const std::wstring &dir) {
    IDWriteFactory *dw = micula::CurrentFonts().dw;
    if (!dw) return false;
    const bool loaded =
        main.Load(detail::JoinPath(dir, L"KaTeX_Main-Regular.ttf"), dw) &&
        italic.Load(detail::JoinPath(dir, L"KaTeX_Math-Italic.ttf"), dw) &&
        ams.Load(detail::JoinPath(dir, L"KaTeX_AMS-Regular.ttf"), dw) &&
        size1.Load(detail::JoinPath(dir, L"KaTeX_Size1-Regular.ttf"), dw) &&
        size2.Load(detail::JoinPath(dir, L"KaTeX_Size2-Regular.ttf"), dw) &&
        size3.Load(detail::JoinPath(dir, L"KaTeX_Size3-Regular.ttf"), dw) &&
        size4.Load(detail::JoinPath(dir, L"KaTeX_Size4-Regular.ttf"), dw);
    return loaded;
}

}  // namespace miculaext
