#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <wtsapi32.h>
#include <d2d1.h>
#include <d2d1helper.h>
#include <mutex>
#include <atomic>
#include <deque>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <numbers>
#include "core/InkEngine.h"
#include "input/RawMouseInput.h"
#include "output/CanvasOutput.h"
#include "output/SyntheticPenOutput.h"
#include "output/ExternalSession.h"
#include "ui/CanvasRenderer.h"
#include "ui/ControlPanel.h"
#include "ui/FloatingPad.h"
#include "ui/TipMarker.h"
using namespace mp;
namespace {
constexpr UINT FaultMessage = WM_APP + 1, TrayMessage = WM_APP + 2, SmokeMessage = WM_APP + 3,
               SmokeSafetyMessage = WM_APP + 4, ExternalStopMessage = WM_APP + 5;
struct App {
    HWND window{};
    HINSTANCE instance{};
    ControlPanel panel;
    CanvasRenderer renderer;
    Settings settings;
    CanvasOutput canvas;
    InkEngine engine{canvas};
    RawMouseInput input;
    SyntheticPenOutput pen;
    ExternalSession external;
    FloatingPad pad;
    TipMarker marker;
    HWND padTarget{};
    POINT firstCorner{};
    bool padWriting{}, padHotkey{};
    bool padPaused{};
    bool externalReady{}, externalHotkey{};
    std::mutex mutex;
    D2D1_RECT_F canvasRect{}, lensRect{};
    Bounds region{};
    Point anchor{}, calibrationCounts{};
    bool active{}, calibrating{}, selecting{}, selectionDown{}, fullscreen{}, syncing{}, smoke{},
        closing{}, cursorClipped{};
    Point selectStart{};
    RECT previousRect{};
    DWORD previousStyle{};
    double acceptAfter{}, lastInputTime{};
    uint64_t lastDrawRevision{};
    std::deque<std::pair<uint64_t, double>> pendingLatency;
    std::deque<double> latencies;
    double renderMs{};
    std::wstring message =
        L"Show the bottom-right pad, then press F7 at two corners of your Keep drawing.";
    std::filesystem::path folder, settingsPath;
    NOTIFYICONDATAW tray{};
    int penStep{-1}, pointerDowns{}, pointerUps{}, pointerHovers{}, pointerMoves{};
    DWORD penError{};
    bool penTestPassed{};
    Point testPoint{};
    bool rawReady{}, smokeExported{}, renderBenchmark{}, smokeSafetyPassed{}, smokeActivated{};
    int renderFrames{};
    std::vector<double> renderTimings;
    uint64_t demoId{1000000};

    void configure() {
        {
            std::lock_guard lock(mutex);
            engine.configure(settings);
            canvas.configure(settings);
        }
        syncing = true;
        panel.sync(settings);
        syncing = false;
        std::string diagnostic;
        if (!settings.save(settingsPath, diagnostic))
            message = std::wstring(diagnostic.begin(), diagnostic.end());
        InvalidateRect(window, nullptr, FALSE);
    }
    void restore() {
        if (cursorClipped) {
            ClipCursor(nullptr);
            cursorClipped = false;
        }
        if (GetCapture() == window)
            ReleaseCapture();
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        UnregisterHotKey(window, 1);
    }
    void stop(const wchar_t *reason = L"Tablet off. Mouse restored.", bool keepPad = false) {
        marker.hide();
        external.stop();
        padPaused = keepPad;
        if (keepPad)
            pad.hint(reason);
        else
            pad.hide();
        padWriting = false;
        padTarget = nullptr;
        KillTimer(window, 6);
        UnregisterHotKey(window, 10);
        if (keepPad)
            RegisterHotKey(window, 10, MOD_NOREPEAT, VK_ESCAPE);
        KillTimer(window, 4);
        KillTimer(window, 5);
        UnregisterHotKey(window, 9);
        if (penStep >= 0) {
            pen.cancel();
            KillTimer(window, 2);
            penStep = -1;
        }
        {
            std::lock_guard lock(mutex);
            engine.disable();
            calibrating = false;
            active = false;
            acceptAfter = RawMouseInput::now();
        }
        selecting = selectionDown = false;
        restore();
        panel.enabled(false);
        message = reason;
        if (tray.cbSize) {
            wcscpy_s(tray.szTip, L"MousePen OFF - point on a drawing page and press F8");
            Shell_NotifyIconW(NIM_MODIFY, &tray);
        }
        KillTimer(window, 1);
        InvalidateRect(window, nullptr, FALSE);
    }
    void start() {
        if (!rawReady) {
            message = L"Raw Input unavailable. See mousepen-diagnostics.txt.";
            InvalidateRect(window, nullptr, FALSE);
            return;
        }
        stop();
        SetFocus(window);
        if (!RegisterHotKey(window, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_ESCAPE)) {
            message = L"Emergency hotkey Ctrl+Alt+Esc unavailable; tablet mode was not enabled.";
            InvalidateRect(window, nullptr, FALSE);
            return;
        }
        RECT clip{LONG(canvasRect.left), LONG(canvasRect.top), LONG(canvasRect.right),
                  LONG(canvasRect.bottom)};
        MapWindowPoints(window, nullptr, reinterpret_cast<POINT *>(&clip), 2);
        if (!ClipCursor(&clip)) {
            UnregisterHotKey(window, 1);
            message = L"Could not capture writing area.";
            return;
        }
        cursorClipped = true;
        SetCapture(window);
        {
            std::lock_guard lock(mutex);
            acceptAfter = RawMouseInput::now();
            engine.enable({(region.left + region.right) / 2, (region.top + region.bottom) / 2});
            anchor = engine.tip();
            active = true;
        }
        panel.enabled(true);
        message = L"Left: write  |  Right: stroke erase  |  Esc: release  |  C: center view";
        SetTimer(window, 1, 16, nullptr);
        InvalidateRect(window, nullptr, FALSE);
    }
    void layout() {
        if (active || calibrating)
            stop(L"Window changed. Press F2 to resume.");
        RECT client;
        GetClientRect(window, &client);
        float scale = GetDpiForWindow(window) / 96.0f;
        int side = int(286 * scale);
        panel.resize(side, client.bottom);
        renderer.scaleText(scale);
        canvasRect = {side + 24 * scale, 102 * scale,
                      float(std::max(side + 260, int(client.right) - int(24 * scale))),
                      float(std::max(int(250 * scale), int(client.bottom) - int(255 * scale)))};
        lensRect = {canvasRect.left, canvasRect.bottom + 47 * scale, canvasRect.right,
                    client.bottom - 50 * scale};
        region = {0, 0, canvasRect.right - canvasRect.left, canvasRect.bottom - canvasRect.top};
        {
            std::lock_guard lock(mutex);
            engine.setBounds(region);
            anchor = {(region.right) / 2, (region.bottom) / 2};
        }
        renderer.resize();
        InvalidateRect(window, nullptr, FALSE);
    }
    void onSample(const Sample &s) {
        if (external.active()) {
            external.process(s);
            return;
        }
        std::lock_guard lock(mutex);
        if (s.seconds < acceptAfter)
            return;
        if (calibrating) {
            if (!s.absolute)
                calibrationCounts = calibrationCounts + s.delta;
            return;
        }
        auto rev = canvas.revision();
        engine.process(s);
        lastInputTime = s.seconds;
        if (canvas.revision() != rev) {
            pendingLatency.emplace_back(canvas.revision(), s.seconds);
            if (pendingLatency.size() > 8192)
                pendingLatency.pop_front();
        }
        if (active && !engine.enabled())
            PostMessageW(window, FaultMessage, 4, 0);
    }
    void beginCalibration() {
        stop();
        SetFocus(window);
        RECT clip{LONG(canvasRect.left), LONG(canvasRect.top), LONG(canvasRect.right),
                  LONG(canvasRect.bottom)};
        MapWindowPoints(window, nullptr, reinterpret_cast<POINT *>(&clip), 2);
        if (!rawReady || !RegisterHotKey(window, 1, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_ESCAPE)) {
            message = L"Calibration unavailable: input or emergency hotkey is not ready.";
            return;
        }
        if (!ClipCursor(&clip)) {
            UnregisterHotKey(window, 1);
            message = L"Could not capture calibration area.";
            return;
        }
        cursorClipped = true;
        SetCapture(window);
        {
            std::lock_guard lock(mutex);
            acceptAfter = RawMouseInput::now();
            calibrationCounts = {};
            calibrating = true;
        }
        message =
            L"Move mouse 10 cm RIGHT on your desk; Enter saves, Esc cancels. Keep mouse DPI fixed.";
        SetTimer(window, 1, 16, nullptr);
        InvalidateRect(window, nullptr, FALSE);
    }
    void finishCalibration() {
        Point counts;
        {
            std::lock_guard lock(mutex);
            counts = calibrationCounts;
            calibrating = false;
        }
        stop();
        if (std::abs(counts.x) < 100) {
            message = L"Calibration movement was too small. Try a measured 10 cm horizontal movement.";
            return;
        }
        // 1 logical unit = 1/96 inch at 1x. Calibrate counts per physical 10 cm.
        settings.unitsPerCountX = settings.unitsPerCountY = (100.0 / 25.4 * 96.0) / std::abs(counts.x);
        settings.calibrated = true;
        configure();
        message = L"Calibration saved. Press F2 to write; repeat after changing mouse DPI.";
        InvalidateRect(window, nullptr, FALSE);
    }
    void recenter() {
        std::lock_guard lock(mutex);
        if (engine.state() == State::Writing || engine.state() == State::Erasing)
            return;
        anchor = engine.tip();
        InvalidateRect(window, nullptr, FALSE);
    }
    void demo() {
        stop();
        std::lock_guard lock(mutex);
        Settings s = settings;
        s.landing = false;
        s.jitter = 0;
        s.oneEuro = false;
        s.resampling = false;
        s.unitsPerCountX = s.unitsPerCountY = 1;
        s.magnification = 1;
        s.gainX = s.gainY = 1;
        s.penWidth = 2.1;
        canvas.configure(s);
        auto path = [&](const std::vector<Point> &points, int color = 0) {
            if (points.empty())
                return;
            s.color = color;
            canvas.configure(s);
            canvas.begin(++demoId, Tool::Pen, {points.front(), .5});
            for (auto p : points)
                canvas.move({p, .5});
            canvas.end({});
        };
        // Deterministic examples, not a claim about human handwriting quality.
        path({{45, 70}, {60, 92}, {88, 41}}, 2);
        path({{100, 45}, {125, 80}, {98, 103}});
        path({{98, 46}, {126, 45}});
        path({{100, 103}, {128, 103}});
        path({{150, 60}, {180, 90}});
        path({{180, 60}, {150, 90}});
        path({{185, 44}, {195, 39}, {202, 44}, {185, 55}, {203, 55}});
        path({{220, 70}, {245, 70}});
        path({{220, 80}, {245, 80}});
        std::vector<Point> p;
        for (int i = 0; i <= 160; ++i) {
            double t = double(i) / 160 * 2 * std::numbers::pi;
            p.push_back({290 + 24 * std::sin(t), 75 + 35 * std::sin(2 * t)});
        }
        path(p, 2);
        p.clear();
        for (int i = 0; i <= 180; ++i) {
            double t = double(i) / 180 * 2 * std::numbers::pi;
            p.push_back({380 + 35 * std::cos(t), 78 + 35 * std::sin(t)});
        }
        path(p, 4);
        path({{430, 108}, {445, 102}, {450, 95}, {462, 48}, {468, 40}, {481, 40}}, 3);
        path({{45, 175}, {45, 250}, {210, 250}}, 0);
        p.clear();
        for (int i = 0; i <= 160; ++i)
            p.push_back({45. + i, 215 - 25 * std::sin(i / 17.)});
        path(p, 2);
        path({{270, 180}, {390, 180}, {390, 250}, {270, 250}, {270, 180}}, 0);
        path({{390, 215}, {450, 215}, {439, 205}, {450, 215}, {439, 225}}, 4);
        path({{500, 180}, {545, 215}, {500, 250}, {455, 215}, {500, 180}}, 0);
        canvas.configure(settings);
        message = L"Demonstration geometry. Press F2 to try your own mouse handwriting.";
        InvalidateRect(window, nullptr, FALSE);
    }
    void exportCanvas(bool silent = false) {
        stop();
        wchar_t filename[MAX_PATH] = L"MousePen-notes.png";
        std::filesystem::path path = folder / L"MousePen-smoke.png";
        if (!silent) {
            OPENFILENAMEW dialog{};
            dialog.lStructSize = sizeof(dialog);
            dialog.hwndOwner = window;
            dialog.lpstrFilter = L"PNG image\0*.png\0\0";
            dialog.lpstrFile = filename;
            dialog.nMaxFile = MAX_PATH;
            dialog.lpstrDefExt = L"png";
            dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
            if (!GetSaveFileNameW(&dialog))
                return;
            path = filename;
        }
        Scene scene;
        {
            std::lock_guard lock(mutex);
            scene = canvas.snapshot();
        }
        bool ok = renderer.exportPng(path, scene, settings, int(canvasRect.right - canvasRect.left),
                                     int(canvasRect.bottom - canvasRect.top), message);
        if (silent)
            smokeExported = ok;
        InvalidateRect(window, nullptr, FALSE);
    }
    void startPenTest() {
        stop();
        pointerDowns = pointerUps = pointerHovers = pointerMoves = 0;
        penError = 0;
        penTestPassed = false;
        POINT p{LONG(canvasRect.left + 100), LONG(canvasRect.top + 140)};
        ClientToScreen(window, &p);
        testPoint = {double(p.x), double(p.y)};
        penStep = 0;
        SetTimer(window, 2, 60, nullptr);
        message = L"Testing Windows pen hover, tap and stroke on this canvas only.";
    }
    void penTick() {
        if (GetForegroundWindow() != window) {
            stop(L"Pen test cancelled because focus changed.");
            return;
        }
        bool ok = true;
        switch (penStep++) {
        case 0:
            ok = pen.hover(testPoint);
            break;
        case 1:
            ok = pen.begin(1, Tool::Pen, {testPoint, .5});
            break;
        case 2:
            ok = pen.end(testPoint);
            break;
        case 3:
            ok = pen.hover(testPoint + Point{30, 0});
            break;
        case 4:
            ok = pen.begin(2, Tool::Pen, {testPoint + Point{30, 0}, .5});
            break;
        case 5:
        case 6:
        case 7:
        case 8:
            ok = pen.move(
                {testPoint + Point{30 + double(penStep - 5) * 15, double(penStep - 5) * 5}, .5});
            break;
        case 9:
            ok = pen.end(testPoint);
            break;
        default:
            pen.cancel();
            KillTimer(window, 2);
            penStep = -1;
            penTestPassed =
                pointerDowns >= 2 && pointerUps >= 2 && pointerHovers > 0 && pointerMoves > 0;
            message = penTestPassed ? L"Local pen API test passed: hover, tap, move and lift received. "
                                      L"External apps remain untested."
                                    : L"Pen API calls succeeded, but receiver did not confirm every "
                                      L"transition. See diagnostics.";
            writeDiagnostics();
            if (smoke)
                PostMessageW(window, WM_CLOSE, 0, 0);
            break;
        }
        if (!ok) {
            penError = pen.error();
            pen.cancel();
            KillTimer(window, 2);
            penStep = -1;
            message = L"Pen injection failed. Error " + std::to_wstring(penError) +
                      L". Mouse remains available.";
            writeDiagnostics();
            if (smoke)
                PostMessageW(window, WM_CLOSE, 0, 0);
        }
        InvalidateRect(window, nullptr, FALSE);
    }
    void pointer(UINT m, WPARAM wp) {
        if (penStep < 0)
            return;
        POINTER_PEN_INFO info{};
        if (!GetPointerPenInfo(GET_POINTERID_WPARAM(wp), &info))
            return;
        POINT p = info.pointerInfo.ptPixelLocation;
        ScreenToClient(window, &p);
        Point q{p.x - canvasRect.left, p.y - canvasRect.top};
        std::lock_guard lock(mutex);
        if (m == WM_POINTERDOWN) {
            ++pointerDowns;
            canvas.begin(++demoId, Tool::Pen, {q, .5});
        } else if (m == WM_POINTERUP) {
            ++pointerUps;
            canvas.end(q);
        } else if (info.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT) {
            ++pointerMoves;
            canvas.move({q, .5});
        } else
            ++pointerHovers;
    }
    void writeDiagnostics() {
        std::ofstream out(folder / L"mousepen-diagnostics.txt", std::ios::trunc);
        std::lock_guard lock(mutex);
        auto d = engine.diagnostics();
        out << "MousePen 5.4.0 diagnostic snapshot\nRaw Input registered: " << rawReady
            << "\nRaw Input error: " << input.error() << "\nSamples: " << d.received
            << "\nStale: " << d.stale << "\nOther devices: " << d.ignoredDevices
            << "\nAbsolute rejected: " << d.absolute << "\nCancellations: " << d.cancellations
            << "\nOutput failures: " << d.outputFailures << "\nCanvas strokes: " << canvas.strokeCount()
            << "\nCanvas points: " << canvas.pointCount() << "\nLocal pen test passed: " << penTestPassed
            << "\nInjection error: " << penError << "\nPointer hover/down/move/up: " << pointerHovers
            << '/' << pointerDowns << '/' << pointerMoves << '/' << pointerUps
            << "\nSmoke PNG exported: " << smokeExported
            << "\nSmoke emergency restoration: " << smokeSafetyPassed
            << "\nLast render duration ms: " << renderMs << "\nExternal ready: " << externalReady
            << "\nF8 registered: " << externalHotkey << "\nExternal active: " << external.active()
            << "\nExternal samples: " << external.processed()
            << "\nPhysical mouse events suppressed: " << external.blocked()
            << "\nExternal injection error: " << external.error()
            << "\nExternal failed flags: " << external.errorFlags()
            << "\nExternal failed point: " << external.errorPoint().x << ',' << external.errorPoint().y
            << '\n';
        if (!latencies.empty()) {
            std::vector<double> v(latencies.begin(), latencies.end());
            std::sort(v.begin(), v.end());
            out << "Receipt-to-EndDraw p50 ms: " << v[v.size() / 2]
                << "\np95 ms: " << v[size_t((v.size() - 1) * .95)] << "\nMeasured samples: " << v.size()
                << "\n";
        } else
            out << "Receipt-to-render latency: not measured (no physical ink samples).\n";
        out << "EndDraw timing is not hardware-to-photon latency.\n";
    }
    void paint() {
        PAINTSTRUCT ps;
        BeginPaint(window, &ps);
        View v;
        std::deque<std::pair<uint64_t, double>> rendered;
        {
            std::lock_guard lock(mutex);
            v.scene = canvas.snapshot();
            v.tip = engine.tip();
            v.state = engine.state();
            v.anchor = anchor;
            v.calibration = calibrating;
            lastDrawRevision = canvas.revision();
            while (!pendingLatency.empty() && pendingLatency.front().first <= lastDrawRevision) {
                rendered.push_back(pendingLatency.front());
                pendingLatency.pop_front();
            }
        }
        v.settings = settings;
        v.canvas = canvasRect;
        v.magnifier = lensRect;
        v.region = region;
        v.scale = GetDpiForWindow(window) / 96.0f;
        std::wostringstream status;
        status << std::fixed << std::setprecision(3) << L"Gain " << settings.effectiveGainX()
               << L"x  |  " << (settings.calibrated ? L"Calibrated" : L"Uncalibrated") << L"  |  "
               << message;
        v.status = status.str();
        double before = RawMouseInput::now();
        bool ok = renderer.paint(window, v);
        double now = RawMouseInput::now();
        renderMs = (now - before) * 1000;
        if (renderBenchmark && renderFrames > 5)
            renderTimings.push_back(renderMs);
        if (ok)
            for (auto &sample : rendered) {
                latencies.push_back((now - sample.second) * 1000);
                if (latencies.size() > 2048)
                    latencies.pop_front();
            }
        EndPaint(window, &ps);
    }
    void startRenderBenchmark() {
        stop();
        {
            std::lock_guard lock(mutex);
            Settings s = settings;
            s.simulatedPressure = false;
            s.curve = 0;
            canvas.configure(s);
            for (int stroke = 0; stroke < 60; ++stroke) {
                double x = 30 + (stroke % 10) * 50, y = 35 + (stroke / 10) * 45;
                canvas.begin(++demoId, Tool::Pen, {{x, y}, .5});
                for (int i = 1; i < 200; ++i)
                    canvas.move({{x + 25 * std::sin(i * .08), y + 18 * std::sin(i * .16)}, .5});
                canvas.end({});
            }
            canvas.configure(settings);
        }
        renderBenchmark = true;
        renderFrames = 0;
        renderTimings.clear();
        SetTimer(window, 3, 16, nullptr);
    }
    void renderBenchmarkTick() {
        if (++renderFrames <= 65) {
            InvalidateRect(window, nullptr, FALSE);
            UpdateWindow(window);
            return;
        }
        KillTimer(window, 3);
        renderBenchmark = false;
        std::sort(renderTimings.begin(), renderTimings.end());
        std::ofstream out(folder / L"render-benchmark.txt");
        out << "Deterministic 12000-point scene; two views; constant width; cached paths.\n";
        if (!renderTimings.empty())
            out << "Warm frames: " << renderTimings.size()
                << "\nRender p50 ms: " << renderTimings[renderTimings.size() / 2]
                << "\nRender p95 ms: " << renderTimings[size_t((renderTimings.size() - 1) * .95)]
                << '\n';
        out << "Paint/EndDraw timing only. Not input latency or hardware-to-photon latency.\n";
        PostMessageW(window, WM_CLOSE, 0, 0);
    }
    void command(int id, int notification) {
        if (syncing)
            return;
        if (id >= GainX && id <= LandingTolerance && id != Zoom && notification != EN_KILLFOCUS)
            return;
        if (id >= Profile && id <= Curve && notification != CBN_SELCHANGE)
            return;
        if (id >= 200) {
            if (id == Profile) {
                stop();
                int profile = int(SendMessageW(panel.item(Profile), CB_GETCURSEL, 0, 0));
                if (profile < 5)
                    settings.profile(profile);
                configure();
                return;
            }
            stop();
            settings = panel.read(settings);
            configure();
            return;
        }
        switch (id) {
        case ShowPad:
            showPadSetup();
            break;
        case ExternalWrite:
            toggleExternal();
            break;
        case OpenKeep:
            stop();
            ShellExecuteW(window, L"open", L"https://keep.google.com", nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case Enable:
            if (active)
                stop();
            else
                start();
            break;
        case Calibrate:
            beginCalibration();
            break;
        case Undo:
        case Redo:
        case Clear: {
            stop();
            std::lock_guard lock(mutex);
            if (id == Undo)
                canvas.undo();
            else if (id == Redo)
                canvas.redo();
            else
                canvas.clear();
            InvalidateRect(window, nullptr, FALSE);
            break;
        }
        case Export:
            exportCanvas();
            break;
        case Recenter:
            recenter();
            break;
        case Demo:
            demo();
            break;
        case PenTest:
            if (panel.checked(AllowPenTest))
                startPenTest();
            break;
        case Area:
            stop();
            selecting = true;
            message = L"Drag a rectangle inside the output canvas to set writing bounds.";
            SetFocus(window);
            break;
        case ResetArea:
            stop();
            region = {0, 0, canvasRect.right - canvasRect.left, canvasRect.bottom - canvasRect.top};
            {
                std::lock_guard lock(mutex);
                engine.setBounds(region);
            }
            break;
        case Fullscreen:
            stop();
            if (!fullscreen) {
                GetWindowRect(window, &previousRect);
                previousStyle = DWORD(GetWindowLongPtrW(window, GWL_STYLE));
                MONITORINFO mi{sizeof(mi)};
                GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &mi);
                SetWindowLongPtrW(window, GWL_STYLE, previousStyle & ~WS_OVERLAPPEDWINDOW);
                SetWindowPos(window, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                             mi.rcMonitor.right - mi.rcMonitor.left,
                             mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
            } else {
                SetWindowLongPtrW(window, GWL_STYLE, previousStyle);
                SetWindowPos(window, nullptr, previousRect.left, previousRect.top,
                             previousRect.right - previousRect.left,
                             previousRect.bottom - previousRect.top, SWP_FRAMECHANGED | SWP_NOZORDER);
            }
            fullscreen = !fullscreen;
            break;
        }
        InvalidateRect(window, nullptr, FALSE);
    }
    bool key(WPARAM key) {
        if (key == VK_ESCAPE) {
            pen.cancel();
            KillTimer(window, 2);
            penStep = -1;
            stop();
            return true;
        }
        if (key == VK_F2) {
            if (active)
                stop();
            else
                start();
            return true;
        }
        if (key == VK_F11) {
            command(Fullscreen, 0);
            return true;
        }
        if (key == VK_RETURN && calibrating) {
            finishCalibration();
            return true;
        }
        if ((GetKeyState(VK_CONTROL) & 0x8000) && (key == 'Z' || key == 'Y')) {
            command(key == 'Z' ? Undo : Redo, 0);
            return true;
        }
        if (active && key == 'C') {
            recenter();
            return true;
        }
        return false;
    }
    bool preparePad(HMONITOR monitor) {
        if (!padHotkey || !externalReady) {
            message = L"Pad unavailable. Close other MousePen copies and restart.";
            InvalidateRect(window, nullptr, FALSE);
            return false;
        }
        return pad.show(instance, monitor);
    }
    void showPadSetup() {
        stop();
        if (!preparePad(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST)))
            return;
        pad.hint(L"Open a drawing in Keep. Point at the top-left of your writing area and press F7.");
        ShowWindow(window, SW_MINIMIZE);
    }
    void padKey() {
        if (padWriting || external.active()) {
            stop();
            return;
        }
        HWND target = GetForegroundWindow();
        POINT p{};
        GetCursorPos(&p);
        if (target == window) {
            showPadSetup();
            return;
        }
        HWND hit = GetAncestor(WindowFromPoint(p), GA_ROOT);
        if (!padTarget) {
            stop();
            if (!preparePad(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST)))
                return;
            if (hit != target) {
                pad.hint(L"Point on the drawing page, then press F7.");
                return;
            }
            firstCorner = p;
            padTarget = target;
            if (!RegisterHotKey(window, 10, MOD_NOREPEAT, VK_ESCAPE)) {
                stop(L"Esc unavailable. Pad selection canceled.");
                return;
            }
            SetTimer(window, 6, 100, nullptr);
            pad.hint(L"Now point at the opposite corner of the page area and press F7. Keep the "
                     L"rectangle clear of this pad. Esc cancels.");
            return;
        }
        if (target != padTarget) {
            stop();
            return;
        }
        if (hit != target) {
            pad.hint(L"Choose a corner on the page outside this pad. Press F7.");
            return;
        }
        Bounds page{double(std::min(p.x, firstCorner.x)), double(std::min(p.y, firstCorner.y)),
                    double(std::max(p.x, firstCorner.x)), double(std::max(p.y, firstCorner.y))};
        if (page.right - page.left < 20 || page.bottom - page.top < 20 || !pad.map(page)) {
            pad.hint(L"Choose a larger rectangle clear of this pad. Move to the opposite corner and "
                     L"press F7, or press Esc to start over.");
            return;
        }
        Point center{(page.left + page.right) / 2, (page.top + page.bottom) / 2};
        KillTimer(window, 6);
        UnregisterHotKey(window, 10);
        if (!external.start(target, center, settings, message, &page, 1 / pad.scale())) {
            pad.hint(message.c_str());
            padTarget = nullptr;
            return;
        }
        padWriting = true;
        if (!marker.show(target, center)) {
            stop(L"Could not display the page pointer. Press F7 at both corners to retry.", true);
            return;
        }
        pad.update(center);
        SetTimer(window, 4, 16, nullptr);
    }
    void toggleExternal() {
        if (external.active()) {
            stop(L"External writing stopped. Normal mouse restored.");
            return;
        }
        HWND target = GetForegroundWindow();
        POINT tip{};
        GetCursorPos(&tip);
        stop();
        if (!externalReady || !externalHotkey) {
            message = L"External mode unavailable: input protection or F8 registration failed.";
            InvalidateRect(window, nullptr, FALSE);
            return;
        }
        if (target == window) {
            message = L"Open Keep > New note with drawing. Point inside the page and press F8.";
            ShowWindow(window, SW_MINIMIZE);
            return;
        }
        if (external.start(target, {double(tip.x), double(tip.y)}, settings, message)) {
            if (!marker.show(target, {double(tip.x), double(tip.y)})) {
                stop(L"Could not display the page pointer.");
                return;
            }
            SetTimer(window, 4, 16, nullptr);
            RegisterHotKey(window, 9, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'T');
            wchar_t title[160]{};
            GetWindowTextW(target, title, 160);
            std::wstring text = L"MousePen ON - " + std::wstring(title) + L" - Esc / F8 to release";
            wcsncpy_s(tray.szTip, text.c_str(), _TRUNCATE);
            Shell_NotifyIconW(NIM_MODIFY, &tray);
            MessageBeep(MB_OK);
        } else {
            MessageBeep(MB_ICONWARNING);
            wcsncpy_s(tray.szInfo, message.c_str(), _TRUNCATE);
            wcscpy_s(tray.szInfoTitle, L"MousePen");
            tray.uFlags |= NIF_INFO;
            tray.dwInfoFlags = NIIF_INFO;
            Shell_NotifyIconW(NIM_MODIFY, &tray);
            tray.uFlags &= ~NIF_INFO;
        }
        InvalidateRect(window, nullptr, FALSE);
    }
    static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
        auto self = reinterpret_cast<App *>(GetWindowLongPtrW(w, GWLP_USERDATA));
        if (m == WM_NCCREATE) {
            self = static_cast<App *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
            self->window = w;
            SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self)
            return DefWindowProcW(w, m, wp, lp);
        switch (m) {
        case WM_CREATE:
            self->panel.create(w, self->instance, self->settings);
            return 0;
        case WM_SIZE:
            if (self->panel.item(Enable))
                self->layout();
            return 0;
        case WM_DPICHANGED: {
            self->stop();
            RECT *r = reinterpret_cast<RECT *>(lp);
            SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_DISPLAYCHANGE:
            self->stop(L"Display changed. Point on the drawing page and press F8 again.");
            return 0;
        case WM_MOVE:
            if (self->active || self->calibrating)
                self->stop(L"Window moved. Press F2 to resume.");
            break;
        case WM_GETMINMAXINFO: {
            auto p = reinterpret_cast<MINMAXINFO *>(lp);
            p->ptMinTrackSize = {850, 650};
            return 0;
        }
        case WM_PAINT:
            self->paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_COMMAND:
            self->command(LOWORD(wp), HIWORD(wp));
            return 0;
        case WM_HSCROLL:
            if (!self->syncing) {
                HWND source = reinterpret_cast<HWND>(lp);
                if (source == self->panel.item(Zoom) || source == self->panel.item(WritingSpeed)) {
                    self->stop();
                    self->settings = self->panel.read(self->settings);
                    if (source == self->panel.item(WritingSpeed)) {
                        double gain = SendMessageW(source, TBM_GETPOS, 0, 0) / 100.0 *
                                      self->settings.magnification;
                        self->settings.gainX = self->settings.gainY = std::clamp(gain, .05, 4.0);
                        self->settings.linkedAxes = true;
                    }
                    self->configure();
                }
            }
            return 0;
        case WM_TIMER:
            if (wp == 1)
                InvalidateRect(w, nullptr, FALSE);
            if (wp == 2)
                self->penTick();
            if (wp == 3)
                self->renderBenchmarkTick();
            if (wp == 4) {
                self->external.heartbeat();
                if (self->external.active()) {
                    const auto tip = self->external.tip();
                    self->marker.move(tip);
                    if (self->padWriting)
                        self->pad.update(tip);
                }
                if (!self->external.active())
                    KillTimer(w, 4); // Stop notification owns the pad's final visible state.
            }
            if (wp == 6 && GetForegroundWindow() != self->padTarget)
                self->stop();
            if (wp == 5 && !self->external.demoTick())
                KillTimer(w, 5);
            return 0;
        case WM_HOTKEY:
            if (wp == 7)
                self->padKey();
            else if (wp == 8)
                self->toggleExternal();
            else if (wp == 9 && self->external.active()) {
                self->external.beginDemo();
                SetTimer(w, 5, 16, nullptr);
            } else
                self->stop(L"Emergency exit. Mouse restored.");
            return 0;
        case ExternalStopMessage:
            if (self->external.active())
                return 0;
            if (self->padWriting && !wp) {
                auto err = self->external.error();
                std::wstring why =
                    err ? L"Stroke stopped (Windows error " + std::to_wstring(err) + L"). "
                        : L"Writing paused. ";
                why += L"Return to your drawing and press F7 at both corners to resume.";
                self->stop(why.c_str(), true);
            } else if (self->padWriting || !self->padPaused)
                self->stop(L"External writing stopped. Mouse restored.");
            self->writeDiagnostics();
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && (self->active || self->calibrating || self->penStep >= 0))
                self->stop(L"Focus lost. Mouse restored.");
            break;
        case WM_CAPTURECHANGED:
            if (reinterpret_cast<HWND>(lp) != w && (self->active || self->calibrating))
                self->stop(L"Capture lost. Mouse restored.");
            break;
        case WM_CANCELMODE:
            self->stop();
            return 0;
        case WM_WTSSESSION_CHANGE:
            if (wp == WTS_SESSION_LOCK)
                self->stop(L"Session locked. Mouse restored.");
            return 0;
        case WM_QUERYENDSESSION:
            self->stop();
            return TRUE;
        case WM_SETCURSOR:
            if (self->active || self->calibrating) {
                SetCursor(nullptr);
                return TRUE;
            }
            break;
        case WM_CONTEXTMENU:
            if (self->active)
                return 0;
            break;
        case WM_MOUSEWHEEL:
            if (self->active && self->settings.wheelZoom) {
                self->stop();
                self->settings.magnification = std::clamp(
                    self->settings.magnification + (GET_WHEEL_DELTA_WPARAM(wp) > 0 ? .1 : -.1), 1.0,
                    10.0);
                self->configure();
                self->start();
            }
            return 0;
        case WM_LBUTTONDOWN:
            if (self->selecting) {
                self->selectStart = {GET_X_LPARAM(lp) - self->canvasRect.left,
                                     GET_Y_LPARAM(lp) - self->canvasRect.top};
                self->selectionDown = true;
                SetCapture(w);
            }
            return 0;
        case WM_LBUTTONUP:
            if (self->selecting && self->selectionDown) {
                Point p{GET_X_LPARAM(lp) - self->canvasRect.left,
                        GET_Y_LPARAM(lp) - self->canvasRect.top};
                Bounds page{0, 0, self->canvasRect.right - self->canvasRect.left,
                            self->canvasRect.bottom - self->canvasRect.top};
                p = page.clamp(p);
                auto a = page.clamp(self->selectStart);
                Bounds b{std::min(a.x, p.x), std::min(a.y, p.y), std::max(a.x, p.x), std::max(a.y, p.y)};
                self->selecting = self->selectionDown = false;
                ReleaseCapture();
                if (b.valid() && b.right - b.left > 20 && b.bottom - b.top > 20) {
                    self->region = b;
                    std::lock_guard lock(self->mutex);
                    self->engine.setBounds(b);
                    self->anchor = {(b.left + b.right) / 2, (b.top + b.bottom) / 2};
                    self->message = L"Writing region set. Press F2.";
                }
                InvalidateRect(w, nullptr, FALSE);
            }
            return 0;
        case WM_POINTERDOWN:
        case WM_POINTERUPDATE:
        case WM_POINTERUP:
            self->pointer(m, wp);
            return 0;
        case FaultMessage:
            if (self->padWriting)
                self->stop(L"Mouse input interrupted. Point on the drawing and press F7 at both corners "
                           L"to resume.",
                           true);
            else
                self->stop(wp == 1   ? L"Input queue overflow. Tablet disabled; press F2 to restart."
                           : wp == 2 ? L"Mouse removed. Tablet disabled."
                                     : L"Input/output failure. Tablet disabled.");
            self->writeDiagnostics();
            return 0;
        case TrayMessage:
            if (lp == WM_RBUTTONUP || lp == WM_LBUTTONUP) {
                HMENU menu = CreatePopupMenu();
                AppendMenuW(menu, MF_STRING, 1, L"Disable tablet and restore mouse");
                AppendMenuW(menu, MF_STRING, 2, L"Show MousePen");
                AppendMenuW(menu, MF_STRING, 3, L"Exit");
                POINT p;
                GetCursorPos(&p);
                SetForegroundWindow(w);
                int choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, p.x, p.y, 0, w, nullptr);
                DestroyMenu(menu);
                self->stop();
                if (choice == 2) {
                    ShowWindow(w, SW_RESTORE);
                    SetForegroundWindow(w);
                }
                if (choice == 3)
                    PostMessageW(w, WM_CLOSE, 0, 0);
            }
            return 0;
        case SmokeMessage:
            self->demo();
            self->exportCanvas(true);
            self->start();
            self->smokeActivated = self->engine.enabled() && GetCapture() == w;
            PostMessageW(w, WM_HOTKEY, 1, 0);
            PostMessageW(w, SmokeSafetyMessage, 0, 0);
            return 0;
        case SmokeSafetyMessage: {
            RECT clip{};
            GetClipCursor(&clip);
            self->smokeSafetyPassed = self->smokeActivated && !self->engine.enabled() &&
                                      GetCapture() != w &&
                                      clip.left == GetSystemMetrics(SM_XVIRTUALSCREEN) &&
                                      clip.top == GetSystemMetrics(SM_YVIRTUALSCREEN) &&
                                      clip.right == GetSystemMetrics(SM_XVIRTUALSCREEN) +
                                                        GetSystemMetrics(SM_CXVIRTUALSCREEN) &&
                                      clip.bottom == GetSystemMetrics(SM_YVIRTUALSCREEN) +
                                                         GetSystemMetrics(SM_CYVIRTUALSCREEN);
            self->startPenTest();
            return 0;
        }
        case WM_CLOSE:
            if (!self->closing) {
                self->closing = true;
                self->stop();
                self->input.stop();
                self->external.shutdown();
                UnregisterHotKey(w, 8);
                UnregisterHotKey(w, 7);
                self->pen.cancel();
                self->writeDiagnostics();
                std::string d;
                self->settings.save(self->settingsPath, d);
                Shell_NotifyIconW(NIM_DELETE, &self->tray);
                WTSUnRegisterSessionNotification(w);
                DestroyWindow(w);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(w, m, wp, lp);
    }
    bool initialize(HINSTANCE h, bool test, bool benchmark) {
        instance = h;
        smoke = test;
        wchar_t exe[32768];
        GetModuleFileNameW(nullptr, exe, 32768);
        folder = std::filesystem::path(exe).parent_path();
        settingsPath = folder / L"mousepen-settings.json";
        std::string diagnostic;
        settings.load(settingsPath, diagnostic);
        canvas.configure(settings);
        engine.configure(settings);
        if (!renderer.initialize())
            return false;
        WNDCLASSEXW cls{sizeof(cls)};
        cls.lpfnWndProc = proc;
        cls.hInstance = h;
        cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        cls.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        cls.hIconSm = cls.hIcon;
        cls.lpszClassName = L"MousePen5";
        if (!RegisterClassExW(&cls))
            return false;
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int width = std::min(1400, int(work.right - work.left) - 40),
            height = std::min(1000, int(work.bottom - work.top) - 40);
        window = CreateWindowExW(0, cls.lpszClassName, L"MousePen 5.4.0 - Floating Graphics Pad",
                                 WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, work.left + 20, work.top + 20,
                                 width, height, nullptr, nullptr, h, this);
        if (!window)
            return false;
        rawReady = input.start([this](const Sample &s) { onSample(s); },
                               [this](int reason) {
                                   external.stop();
                                   {
                                       std::lock_guard lock(mutex);
                                       engine.disable();
                                       acceptAfter = RawMouseInput::now();
                                   }
                                   PostMessageW(window, FaultMessage, reason, 0);
                               });
        externalReady = rawReady && external.initialize(window, ExternalStopMessage);
        externalHotkey = RegisterHotKey(window, 8, MOD_NOREPEAT, VK_F8);
        padHotkey = RegisterHotKey(window, 7, MOD_NOREPEAT, VK_F7);
        WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
        tray.cbSize = sizeof(tray);
        tray.hWnd = window;
        tray.uID = 1;
        tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
        tray.uCallbackMessage = TrayMessage;
        tray.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
        wcscpy_s(tray.szTip, L"MousePen - Esc / Ctrl+Alt+Esc releases tablet mode");
        Shell_NotifyIconW(NIM_ADD, &tray);
        layout();
        ShowWindow(window, SW_SHOW);
        if (smoke || benchmark) {
            ShowWindow(window, SW_SHOWNORMAL);
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
            SetForegroundWindow(window);
        }
        UpdateWindow(window);
        if (smoke)
            PostMessageW(window, SmokeMessage, 0, 0);
        if (benchmark)
            startRenderBenchmark();
        return true;
    }
};
} // namespace
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(com))
        return 2;
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES | ICC_BAR_CLASSES};
    InitCommonControlsEx(&controls);
    int exitCode = 0;
    {
        App app;
        if (!app.initialize(instance, wcsstr(args, L"--smoke-test") != nullptr,
                            wcsstr(args, L"--render-benchmark") != nullptr)) {
            MessageBoxW(nullptr,
                        L"MousePen could not initialize its native window or Direct2D renderer.",
                        L"MousePen", MB_ICONERROR);
            exitCode = 2;
        } else {
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                if (message.message == WM_KEYDOWN && app.key(message.wParam))
                    continue;
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            if (app.smoke && (!app.smokeExported || !app.penTestPassed || !app.smokeSafetyPassed))
                exitCode = 3;
        }
    }
    CoUninitialize();
    return exitCode;
}
