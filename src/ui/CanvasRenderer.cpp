#include "CanvasRenderer.h"
#include <d2d1helper.h>
#include <sstream>
namespace mp {
static D2D1_POINT_2F pt(Point p) {
    return {float(p.x), float(p.y)};
}
static D2D1_COLOR_F rgb(unsigned rgb, float a = 1) {
    return D2D1::ColorF(rgb, a);
}
static constexpr unsigned colors[] = {0x182640, 0x17202A, 0x2563EB, 0xDC2626, 0x15803D};
bool CanvasRenderer::initialize() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.put())))
        return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown **>(write_.put()))))
        return false;
    if (FAILED(write_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                                        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 13,
                                        L"en-us", text_.put())))
        return false;
    if (FAILED(write_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                                        DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 25,
                                        L"en-us", heading_.put())))
        return false;
    D2D1_STROKE_STYLE_PROPERTIES style = D2D1::StrokeStyleProperties();
    style.startCap = style.endCap = style.dashCap = D2D1_CAP_STYLE_ROUND;
    style.lineJoin = D2D1_LINE_JOIN_ROUND;
    return SUCCEEDED(factory_->CreateStrokeStyle(style, nullptr, 0, round_.put()));
}
bool CanvasRenderer::resources(HWND w) {
    if (target_)
        return true;
    RECT r;
    GetClientRect(w, &r);
    auto props = D2D1::RenderTargetProperties();
    props.dpiX = props.dpiY = 96;
    if (FAILED(factory_->CreateHwndRenderTarget(
            props, D2D1::HwndRenderTargetProperties(w, D2D1::SizeU(r.right, r.bottom)), target_.put())))
        return false;
    return SUCCEEDED(target_->CreateSolidColorBrush(rgb(0x182640), brush_.put()));
}
void CanvasRenderer::resize() {
    brush_.reset();
    target_.reset();
}
void CanvasRenderer::scaleText(float scale) {
    write_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                             DWRITE_FONT_STRETCH_NORMAL, 13 * scale, L"en-us", text_.put());
    write_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
                             DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 25 * scale, L"en-us",
                             heading_.put());
}
void CanvasRenderer::text(ID2D1RenderTarget *rt, ID2D1SolidColorBrush *brush, const std::wstring &s,
                          D2D1_RECT_F r, bool h) {
    rt->DrawText(s.c_str(), UINT32(s.size()), h ? heading_.get() : text_.get(), r, brush);
}
void CanvasRenderer::drawPaper(ID2D1RenderTarget *rt, ID2D1SolidColorBrush *b, int mode, Bounds bounds) {
    b->SetColor(rgb(0xFFFFFF));
    rt->FillRectangle(
        D2D1::RectF(float(bounds.left), float(bounds.top), float(bounds.right), float(bounds.bottom)),
        b);
    b->SetColor(rgb(0xE5EAF1));
    constexpr double spacing = 24;
    double x0 = std::floor(bounds.left / spacing) * spacing,
           y0 = std::floor(bounds.top / spacing) * spacing;
    if (mode == 0 || mode == 1)
        for (double y = y0; y <= bounds.bottom; y += spacing)
            rt->DrawLine(pt({bounds.left, y}), pt({bounds.right, y}), b, .6f);
    if (mode == 0)
        for (double x = x0; x <= bounds.right; x += spacing)
            rt->DrawLine(pt({x, bounds.top}), pt({x, bounds.bottom}), b, .6f);
    if (mode == 2)
        for (double y = y0; y <= bounds.bottom; y += spacing)
            for (double x = x0; x <= bounds.right; x += spacing)
                rt->FillEllipse(D2D1::Ellipse(pt({x, y}), .8f, .8f), b);
}
void CanvasRenderer::drawInk(ID2D1RenderTarget *rt, ID2D1SolidColorBrush *b, const Scene &scene) {
    for (auto &stroke : scene) {
        auto &v = stroke->points;
        if (v.empty())
            continue;
        b->SetColor(rgb(colors[std::clamp(stroke->color, 0, 4)]));
        float firstWidth = float(stroke->width * v[0].pressure * 2);
        rt->FillEllipse(D2D1::Ellipse(pt(v[0].position), firstWidth / 2, firstWidth / 2), b);
        // A single cached path per constant-width stroke avoids thousands of DrawLine calls
        // every frame. Geometry belongs to the factory and is shared by both views/export.
        if (stroke->uniformPressure && v.size() > 1) {
            if (paths_.size() > 8192)
                paths_.clear();
            auto &cached = paths_[stroke->id];
            if (cached.points != v.size() || !cached.path) {
                cached.points = 0;
                Com<ID2D1GeometrySink> sink;
                if (SUCCEEDED(factory_->CreatePathGeometry(cached.path.put())) &&
                    SUCCEEDED(cached.path->Open(sink.put()))) {
                    sink->BeginFigure(pt(v[0].position), D2D1_FIGURE_BEGIN_HOLLOW);
                    for (size_t i = 1; i < v.size(); ++i) {
                        Point a = v[i - 1].position, c = v[i].position,
                              p = i > 1 ? v[i - 2].position : a;
                        bool corner = i > 1 && length(a - p) > 1e-9 && length(c - a) > 1e-9 &&
                                      dot(a - p, c - a) / (length(a - p) * length(c - a)) < .25;
                        if (stroke->curve == 0 || (stroke->corners && corner) || i == 1) {
                            sink->AddLine(pt(c));
                            continue;
                        }
                        Point tangent = (c - p) * (stroke->tension / 6);
                        double span = distance(a, c);
                        if (length(tangent) > span * .45)
                            tangent = tangent * (span * .45 / length(tangent));
                        auto bound = [&](Point q) {
                            return Point{std::clamp(q.x, std::min(a.x, c.x), std::max(a.x, c.x)),
                                         std::clamp(q.y, std::min(a.y, c.y), std::max(a.y, c.y))};
                        };
                        if (stroke->curve == 1)
                            sink->AddQuadraticBezier(
                                D2D1::QuadraticBezierSegment(pt(bound(a + tangent)), pt(c)));
                        else
                            sink->AddBezier(D2D1::BezierSegment(pt(bound(a + tangent)),
                                                                pt(c - (c - a) * .25), pt(c)));
                    }
                    sink->EndFigure(D2D1_FIGURE_END_OPEN);
                    if (SUCCEEDED(sink->Close()))
                        cached.points = v.size();
                    else
                        cached.path.reset();
                }
            }
            if (cached.path && cached.points == v.size()) {
                rt->DrawGeometry(cached.path.get(), b, firstWidth, round_.get());
                continue;
            }
        }
        for (size_t i = 1; i < v.size(); ++i) {
            Point a = v[i - 1].position, c = v[i].position, p = i > 1 ? v[i - 2].position : a;
            float width = float(stroke->width * (v[i - 1].pressure + v[i].pressure));
            bool corner = i > 1 && length(a - p) > 1e-9 && length(c - a) > 1e-9 &&
                          dot(a - p, c - a) / (length(a - p) * length(c - a)) < .25;
            if (stroke->curve == 0 || (stroke->corners && corner) || i == 1) {
                rt->DrawLine(pt(a), pt(c), b, width, round_.get());
                continue;
            }
            Point tangent = (c - p) * (stroke->tension / 6);
            double span = distance(a, c);
            if (length(tangent) > span * .45)
                tangent = tangent * (span * .45 / length(tangent));
            auto bound = [&](Point q) {
                return Point{std::clamp(q.x, std::min(a.x, c.x), std::max(a.x, c.x)),
                             std::clamp(q.y, std::min(a.y, c.y), std::max(a.y, c.y))};
            };
            Com<ID2D1PathGeometry> path;
            Com<ID2D1GeometrySink> sink;
            if (FAILED(factory_->CreatePathGeometry(path.put())) || FAILED(path->Open(sink.put()))) {
                rt->DrawLine(pt(a), pt(c), b, width, round_.get());
                continue;
            }
            sink->BeginFigure(pt(a), D2D1_FIGURE_BEGIN_HOLLOW);
            if (stroke->curve == 1)
                sink->AddQuadraticBezier(D2D1::QuadraticBezierSegment(pt(bound(a + tangent)), pt(c)));
            else
                sink->AddBezier(
                    D2D1::BezierSegment(pt(bound(a + tangent)), pt(c - (c - a) * .25), pt(c)));
            sink->EndFigure(D2D1_FIGURE_END_OPEN);
            if (SUCCEEDED(sink->Close()))
                rt->DrawGeometry(path.get(), b, width, round_.get());
        }
    }
}
bool CanvasRenderer::paint(HWND w, const View &v) {
    if (!resources(w))
        return false;
    auto rt = target_.get();
    auto b = brush_.get();
    auto size = rt->GetSize();
    rt->BeginDraw();
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
    rt->Clear(rgb(0xF3F5F8));
    b->SetColor(rgb(0x182640));
    text(rt, b, L"MousePen 5", {v.canvas.left, 14 * v.scale, size.width - 20, 49 * v.scale}, true);
    b->SetColor(rgb(0x526174));
    text(rt, b, L"Small handwriting. Clean landing. Instant lift.",
         {v.canvas.left, 51 * v.scale, size.width - 20, 73 * v.scale});
    text(rt, b, L"OUTPUT  /  ACTUAL SIZE",
         {v.canvas.left, v.canvas.top - 24, v.canvas.right, v.canvas.top - 3});
    Bounds page{0, 0, v.canvas.right - v.canvas.left, v.canvas.bottom - v.canvas.top};
    rt->PushAxisAlignedClip(v.canvas, D2D1_ANTIALIAS_MODE_ALIASED);
    rt->SetTransform(D2D1::Matrix3x2F::Translation(v.canvas.left, v.canvas.top));
    drawPaper(rt, b, v.settings.paper, page);
    drawInk(rt, b, v.scene);
    if (v.region.left > 0 || v.region.top > 0 || v.region.right < page.right ||
        v.region.bottom < page.bottom) {
        b->SetColor(rgb(0x16A085));
        rt->DrawRectangle(D2D1::RectF(float(v.region.left), float(v.region.top), float(v.region.right),
                                      float(v.region.bottom)),
                          b, 1.5f);
    }
    if (v.state != State::Disabled) {
        b->SetColor(rgb(v.state == State::Erasing ? 0xDC2626 : 0x2563EB));
        float radius = v.state == State::Erasing ? float(v.settings.eraserSize / 2) : 4;
        rt->DrawEllipse(D2D1::Ellipse(pt(v.tip), radius, radius), b, 1);
    }
    double z = v.settings.magnification;
    double lensW = (v.magnifier.right - v.magnifier.left) / z,
           lensH = (v.magnifier.bottom - v.magnifier.top) / z;
    b->SetColor(rgb(0x93A8C5));
    rt->DrawRectangle(D2D1::RectF(float(v.anchor.x - lensW / 2), float(v.anchor.y - lensH / 2),
                                  float(v.anchor.x + lensW / 2), float(v.anchor.y + lensH / 2)),
                      b, .75f);
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
    rt->PopAxisAlignedClip();
    b->SetColor(rgb(0xCBD5E1));
    rt->DrawRectangle(v.canvas, b, 1);
    b->SetColor(rgb(0x526174));
    std::wostringstream label;
    label << L"MAGNIFIED VIEW  /  " << z << L"x  /  C centers view while hovering";
    text(rt, b, label.str(),
         {v.magnifier.left, v.magnifier.top - 24, v.magnifier.right, v.magnifier.top - 3});
    rt->PushAxisAlignedClip(v.magnifier, D2D1_ANTIALIAS_MODE_ALIASED);
    float cx = (v.magnifier.left + v.magnifier.right) / 2,
          cy = (v.magnifier.top + v.magnifier.bottom) / 2;
    rt->SetTransform(
        D2D1::Matrix3x2F::Scale(float(z), float(z)) *
        D2D1::Matrix3x2F::Translation(cx - float(v.anchor.x * z), cy - float(v.anchor.y * z)));
    Bounds lens{v.anchor.x - lensW / 2, v.anchor.y - lensH / 2, v.anchor.x + lensW / 2,
                v.anchor.y + lensH / 2};
    drawPaper(rt, b, v.settings.paper, lens);
    drawInk(rt, b, v.scene);
    if (v.state != State::Disabled) {
        b->SetColor(rgb(0x2563EB));
        rt->DrawEllipse(D2D1::Ellipse(pt(v.tip), 3 / float(z), 3 / float(z)), b, 1 / float(z));
    }
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
    rt->PopAxisAlignedClip();
    b->SetColor(rgb(0xCBD5E1));
    rt->DrawRectangle(v.magnifier, b, 1);
    b->SetColor(rgb(0x526174));
    text(rt, b, v.status, {v.canvas.left, size.height - 32, size.width - 12, size.height - 3});
    if (v.scene.empty()) {
        b->SetColor(rgb(0x8091A6));
        text(rt, b,
             v.calibration
                 ? L"Move your mouse 10 cm to the right, then press Enter."
                 : L"Enable tablet mode (F2), then hold left to write. Esc releases the mouse.",
             {v.canvas.left + 25, v.canvas.top + 30, v.canvas.right - 20, v.canvas.top + 75});
    }
    HRESULT hr = rt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET)
        resize();
    return SUCCEEDED(hr);
}
bool CanvasRenderer::exportPng(const std::filesystem::path &path, const Scene &scene, const Settings &s,
                               int width, int height, std::wstring &error) {
    auto fail = [&](HRESULT hr) {
        error = L"PNG export failed (HRESULT " + std::to_wstring(static_cast<unsigned long>(hr)) + L").";
        return false;
    };
    Com<IWICImagingFactory> wic;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(wic.put()));
    if (FAILED(hr))
        return fail(hr);
    Com<IWICBitmap> bitmap;
    hr = wic->CreateBitmap(std::max(1, width), std::max(1, height), GUID_WICPixelFormat32bppPBGRA,
                           WICBitmapCacheOnLoad, bitmap.put());
    if (FAILED(hr))
        return fail(hr);
    Com<ID2D1RenderTarget> rt;
    auto props = D2D1::RenderTargetProperties();
    props.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
    props.dpiX = props.dpiY = 96;
    hr = factory_->CreateWicBitmapRenderTarget(bitmap.get(), props, rt.put());
    if (FAILED(hr))
        return fail(hr);
    Com<ID2D1SolidColorBrush> b;
    hr = rt->CreateSolidColorBrush(rgb(0), b.put());
    if (FAILED(hr))
        return fail(hr);
    rt->BeginDraw();
    drawPaper(rt.get(), b.get(), s.paper, {0, 0, double(width), double(height)});
    drawInk(rt.get(), b.get(), scene);
    hr = rt->EndDraw();
    if (FAILED(hr))
        return fail(hr);
    Com<IWICStream> stream;
    hr = wic->CreateStream(stream.put());
    if (FAILED(hr))
        return fail(hr);
    hr = stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE);
    if (FAILED(hr))
        return fail(hr);
    Com<IWICBitmapEncoder> encoder;
    hr = wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put());
    if (FAILED(hr))
        return fail(hr);
    hr = encoder->Initialize(stream.get(), WICBitmapEncoderNoCache);
    if (FAILED(hr))
        return fail(hr);
    Com<IWICBitmapFrameEncode> frame;
    hr = encoder->CreateNewFrame(frame.put(), nullptr);
    if (FAILED(hr))
        return fail(hr);
    hr = frame->Initialize(nullptr);
    if (FAILED(hr))
        return fail(hr);
    hr = frame->SetSize(width, height);
    if (FAILED(hr))
        return fail(hr);
    WICPixelFormatGUID format = GUID_WICPixelFormat32bppPBGRA;
    hr = frame->SetPixelFormat(&format);
    if (FAILED(hr))
        return fail(hr);
    hr = frame->WriteSource(bitmap.get(), nullptr);
    if (FAILED(hr))
        return fail(hr);
    hr = frame->Commit();
    if (FAILED(hr))
        return fail(hr);
    hr = encoder->Commit();
    if (FAILED(hr))
        return fail(hr);
    error = L"PNG exported.";
    return true;
}
} // namespace mp
