#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <filesystem>
#include <unordered_map>
#include "output/CanvasOutput.h"
namespace mp {
template <class T> class Com {
    T *p_{};

  public:
    ~Com() { reset(); }
    Com() = default;
    Com(const Com &) = delete;
    Com &operator=(const Com &) = delete;
    void reset() {
        if (p_)
            p_->Release();
        p_ = nullptr;
    }
    T **put() {
        reset();
        return &p_;
    }
    T *get() const { return p_; }
    T *operator->() const { return p_; }
    operator bool() const { return p_ != nullptr; }
};
struct View {
    Scene scene;
    Settings settings;
    Point tip{}, anchor{};
    State state{State::Disabled};
    D2D1_RECT_F canvas{}, magnifier{};
    Bounds region{};
    std::wstring status;
    bool calibration{};
    float scale{1};
};
class CanvasRenderer {
    Com<ID2D1Factory> factory_;
    Com<IDWriteFactory> write_;
    Com<IDWriteTextFormat> text_, heading_;
    Com<ID2D1HwndRenderTarget> target_;
    Com<ID2D1SolidColorBrush> brush_;
    Com<ID2D1StrokeStyle> round_;
    struct CachedPath {
        size_t points{};
        Com<ID2D1PathGeometry> path;
    };
    std::unordered_map<uint64_t, CachedPath> paths_;
    bool resources(HWND);
    void text(ID2D1RenderTarget *, ID2D1SolidColorBrush *, const std::wstring &, D2D1_RECT_F,
              bool heading = false);
    void drawPaper(ID2D1RenderTarget *, ID2D1SolidColorBrush *, int, Bounds);
    void drawInk(ID2D1RenderTarget *, ID2D1SolidColorBrush *, const Scene &);

  public:
    bool initialize();
    void resize();
    void scaleText(float scale);
    bool paint(HWND, const View &);
    bool exportPng(const std::filesystem::path &, const Scene &, const Settings &, int width, int height,
                   std::wstring &error);
};
} // namespace mp
