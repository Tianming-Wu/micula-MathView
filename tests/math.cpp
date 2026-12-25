#include <micula/markdown_math.h>
#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

int wmain(int argc, wchar_t **argv) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    miculaext::MathFonts faces;
    auto math = micula::MarkdownMathView(faces);
    CHECK(!math(L"x", false));
    CHECK(!faces.Load(L"missing-font-directory"));
    CHECK(!faces.ok());
    if (argc > 1) {
        CHECK(faces.Load(argv[1]));
    } else {
        CHECK(faces.FontLicense().find("Reserved Font Name KaTeX_Main") != std::string_view::npos);
        CHECK(faces.FontLicense().find("PERMISSION & CONDITIONS") != std::string_view::npos);
        CHECK(faces.LoadBuiltin());
        CHECK(faces.LoadBuiltin());
    }
    CHECK(faces.ok());
    CHECK(math(L"x", false));
    CHECK(!math(L"\\unknowncommand", false));
    miculaext::MathView formula(L"\\frac{1}{2}", &faces);
    CHECK(!formula.HasError() && formula.Box().w > 0);
    micula::MarkdownView doc(L"Inline $\\frac{a}{b}$ here.\n\n$$\\sqrt{x}$$", math);
    micula::Spec spec;
    micula::Room room{&micula::CurrentFonts(), &spec, 420};
    doc.rect = micula::Rect(0, 0, room.width, doc.Measure(room).h.size);
    micula::ArrangeSubtree(&doc, *room.fonts);
    CHECK(doc.children.size() == 2);
    CHECK(micula::Height(doc.children.front()->rect) > 24);
    using Microsoft::WRL::ComPtr;
    ComPtr<ID2D1DeviceContext> dc;
    CHECK(micula::Device().d2dDevice);
    CHECK(SUCCEEDED(micula::Device().d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &dc)));
    auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> target, cpu;
    CHECK(SUCCEEDED(dc->CreateBitmap(D2D1::SizeU(420, 180), nullptr, 0, props, &target)));
    dc->SetTarget(target.Get());
    ComPtr<ID2D1SolidColorBrush> brush;
    CHECK(SUCCEEDED(dc->CreateSolidColorBrush(micula::Rgb(0), &brush)));
    auto palette = micula::MakePalette(false);
    micula::Painter painter{dc.Get(), brush.Get(), &micula::CurrentFonts(), &palette};
    dc->BeginDraw();
    dc->Clear(micula::Rgb(0xffffff));
    micula::PaintTree(painter, &doc, 0, 0);
    CHECK(SUCCEEDED(dc->EndDraw()));
    dc->SetTarget(nullptr);
    props.bitmapOptions = D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW;
    CHECK(SUCCEEDED(dc->CreateBitmap(target->GetPixelSize(), nullptr, 0, props, &cpu)));
    CHECK(SUCCEEDED(cpu->CopyFromBitmap(nullptr, target.Get(), nullptr)));
    D2D1_MAPPED_RECT pixels{};
    CHECK(SUCCEEDED(cpu->Map(D2D1_MAP_OPTIONS_READ, &pixels)));
    unsigned ink = 0;
    for (int y = int(doc.children.back()->rect.top); y < 180; ++y)
        for (int x = 160; x < 260; ++x)
            if (pixels.bits[y * pixels.pitch + 4 * x] < 160) ++ink;
    cpu->Unmap();
    CHECK(ink > 30);
    doc.SelectAll();
    CHECK(doc.SelectedText().find(L"$\\frac{a}{b}$") != std::wstring::npos);
}
