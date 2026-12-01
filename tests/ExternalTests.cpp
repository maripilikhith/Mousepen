#include <windows.h>
#include <fstream>
#include <iostream>
#include "output/ExternalSession.h"
#include "input/RawMouseInput.h"
#include "ui/TipMarker.h"
using namespace mp;
namespace {
ExternalSession session;
TipMarker marker;
HWND receiver{}, other{};
constexpr UINT StopMessage = WM_APP + 10;
int tick{}, down{}, moves{}, up{}, legacy{}, failures{};
int waiting{};
bool padTest{};
bool stopPending{};
int dragDown{}, dragMoves{}, dragUp{};
int hoverMoves{}, hoverAtLift{};
bool heartbeats = true;
uint64_t sequence{};
void check(bool condition, const char *label) {
    std::cout << (condition ? "PASS " : "FAIL ") << label << std::endl;
    if (!condition)
        ++failures;
}
void send(uint16_t buttons = 0, Point delta = {}) {
    // Real Raw Input is delivered on a consumer thread, separate from activation.
    auto sample = Sample{delta, RawMouseInput::now(), ++sequence, 123, buttons, false};
    std::atomic<bool> done{};
    std::thread worker([sample, &done] {
        session.process(sample);
        done = true;
    });
    // Windows can synchronously query the receiver UI during injection.
    while (!done) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message != WM_TIMER) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        Sleep(1);
    }
    worker.join();
}
void start() {
    SetForegroundWindow(receiver);
    POINT point{180, 220};
    ClientToScreen(receiver, &point);
    Settings s;
    s.landing = false;
    s.oneEuro = padTest;
    s.jitter = 0;
    std::wstring error;
    Bounds page{double(point.x - 80), double(point.y - 70), double(point.x + 160),
                double(point.y + 100)};
    const bool started =
        session.start(receiver, {double(point.x), double(point.y)}, s, error, padTest ? &page : nullptr);
    check(started, "start external session");
    if (!error.empty())
        std::wcout << error << std::endl;
    if (!started) {
        KillTimer(receiver, 1);
        session.shutdown();
        PostQuitMessage(1);
    }
}
void testTick() {
    if (stopPending) {
        stopPending = false;
        session.stop();
    }
    if (tick == 0 && GetForegroundWindow() != receiver) {
        if (++waiting > 600) {
            check(false, "receiver must be foreground");
            session.shutdown();
            PostQuitMessage(1);
        }
        return;
    }
    if (heartbeats)
        session.heartbeat();
    ++tick;
    if (padTest) {
        if (tick == 2)
            start();
        if (tick == 2 && session.active())
            check(marker.show(receiver, session.tip()), "page pointer shown");
        if (tick == 3 || tick == 18)
            send(0, {20, 4});
        if (session.active())
            marker.move(session.tip());
        if (tick == 3 || tick == 4 || tick == 12 || tick == 15 || tick == 19) {
            auto tip = session.tip();
            auto w = FindWindowW(L"MousePenTipMarker", nullptr);
            RECT r{};
            GetWindowRect(w, &r);
            POINT center{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
            check(IsWindowVisible(w) && center.x == std::lround(tip.x) && center.y == std::lround(tip.y),
                  "visible marker centered on tip during hover, contact and after lift");
            POINT rim{r.left + 2, center.y};
            POINT cursor{};
            check(GetCursorPos(&cursor) && cursor.x == center.x && cursor.y == center.y,
                  "system pointer stays on the page at the pen tip");
            if (tick == 4)
                check(hoverMoves > 0 && dragDown == 0, "page receives hover before any ink");
            if (tick == 15)
                hoverAtLift = hoverMoves;
            if (tick == 19)
                check(hoverMoves > hoverAtLift && dragDown == 1 && dragUp == 1,
                      "page receives button-up movement between strokes");
            check(GetForegroundWindow() == receiver &&
                      GetAncestor(WindowFromPoint(rim), GA_ROOT) == receiver,
                  "drawing window retains focus and receives input through marker");
        }
        if (tick == 4 || tick == 20)
            send(LeftDown);
        if ((tick > 4 && tick < 14) || (tick > 20 && tick < 30))
            send(0, {6, 3});
        if (tick == 14 || tick == 30)
            send(LeftUp);
        if (tick == 33) {
            marker.hide();
            check(!IsWindowVisible(FindWindowW(L"MousePenTipMarker", nullptr)),
                  "pointer hidden when writing ends");
            check(session.active() && session.error() == 0, "pad remains active after two strokes");
            check(dragDown == 2 && dragMoves > 0 && dragUp == 2,
                  "destination received two completed mouse strokes");
            session.shutdown();
            DestroyWindow(other);
            DestroyWindow(receiver);
            PostQuitMessage(failures ? 1 : 0);
        }
        return;
    }
    if (tick == 5)
        start();
    if (tick == 8) {
        INPUT events[2]{};
        events[0].type = events[1].type = INPUT_MOUSE;
        events[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
        events[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
        events[0].mi.dwExtraInfo = events[1].mi.dwExtraInfo = MouseSuppression::TestTag;
        check(SendInput(2, events, sizeof(INPUT)) == 2, "controlled mouse events sent");
    }
    if (tick == 10) {
        check(session.blocked() >= 2 && legacy == 0,
              "physical-class mouse blocked without leaking click");
        send(LeftDown);
    }
    if (tick > 10 && tick < 20)
        send(0, {12, 4});
    if (tick == 20)
        send(LeftUp);
    if (tick == 23) {
        check(down == 1 && moves > 0 && up == 1,
              "synthetic pen down/move/up delivered through suppression");
        check(session.error() == 0, "worker-thread pen injection has no API error");
        send(LeftDown);
    }
    if (tick == 24) {
        INPUT keys[2]{};
        keys[0].type = keys[1].type = INPUT_KEYBOARD;
        keys[0].ki.wVk = keys[1].ki.wVk = VK_ESCAPE;
        keys[1].ki.dwFlags = KEYEVENTF_KEYUP;
        check(SendInput(2, keys, sizeof(INPUT)) == 2, "Escape key sent");
    }
    if (tick == 28) {
        check(!session.active() && up >= 2, "Escape releases held pen");
        check(session.error() == 0, "Escape cleanup has no API error");
        start();
        send(LeftDown);
        heartbeats = false;
    }
    if (tick == 45) {
        check(!session.active() && up >= 3, "heartbeat expiry releases held pen");
        heartbeats = true;
        start();
        send(LeftDown);
    }
    if (tick == 48)
        SetWindowPos(receiver, nullptr, 70, 70, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    if (tick == 52) {
        check(!session.active(), "target movement stops writing");
        start();
    }
    if (tick == 55) {
        ShowWindow(other, SW_SHOWNORMAL);
        SetForegroundWindow(other);
    }
    if (tick == 60) {
        check(!session.active(), "focus change stops writing");
        SetForegroundWindow(receiver);
        start();
    }
    if (tick == 63)
        SetWindowTextW(receiver, L"Changed tab title");
    if (tick == 68) {
        check(!session.active(), "target title change stops writing");
        start();
        send(RightDown);
    }
    if (tick == 69)
        send(0, {20, 10});
    if (tick == 70)
        send(RightUp);
    if (tick == 71)
        send(LeftDown);
    if (tick == 72)
        send(0, {20, 10});
    if (tick == 73)
        send(LeftUp);
    if (tick == 76) {
        check(session.active() && session.error() == 0, "eraser-to-pen transition has no API error");
        session.shutdown();
        check(session.error() == 0, "shutdown has no API error");
        DestroyWindow(other);
        DestroyWindow(receiver);
        PostQuitMessage(failures ? 1 : 0);
    }
}
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (w == receiver && GetMessageExtraInfo() == MouseDragOutput::tag) {
        if (m == WM_LBUTTONDOWN)
            ++dragDown;
        if (m == WM_MOUSEMOVE && (wp & MK_LBUTTON))
            ++dragMoves;
        if (m == WM_MOUSEMOVE && !(wp & MK_LBUTTON))
            ++hoverMoves;
        if (m == WM_LBUTTONUP)
            ++dragUp;
    }
    if (m == WM_POINTERDOWN || m == WM_POINTERUPDATE || m == WM_POINTERUP) {
        POINTER_PEN_INFO pen{};
        if (GetPointerPenInfo(GET_POINTERID_WPARAM(wp), &pen)) {
            if (m == WM_POINTERDOWN)
                ++down;
            if (m == WM_POINTERUP)
                ++up;
            if (m == WM_POINTERUPDATE && (pen.pointerInfo.pointerFlags & POINTER_FLAG_INCONTACT))
                ++moves;
        }
        return 0;
    }
    if (m == WM_LBUTTONDOWN && GetMessageExtraInfo() == MouseSuppression::TestTag)
        ++legacy;
    if (m == WM_TIMER) {
        testTick();
        return 0;
    }
    if (m == StopMessage) {
        stopPending = true;
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
} // namespace
// Measure just our injected, tagged move. This check neither takes focus nor sends clicks.
namespace {
constexpr ULONG_PTR legacyProbe = (ULONG_PTR{0x1234} << 32) | MouseSuppression::ProbeTag;
ULONG_PTR observedProbe{};
LRESULT CALLBACK observeProbe(int code, WPARAM w, LPARAM l) {
    if (code == HC_ACTION) {
        auto info = reinterpret_cast<const MSLLHOOKSTRUCT *>(l);
        if ((info->flags & LLMHF_INJECTED) && DWORD(info->dwExtraInfo) == DWORD(legacyProbe)) {
            observedProbe = info->dwExtraInfo;
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, w, l);
}
int probeCheck() {
    auto hook = SetWindowsHookExW(WH_MOUSE_LL, observeProbe, GetModuleHandleW(nullptr), 0);
    if (!hook)
        return 2;
    INPUT event{};
    event.type = INPUT_MOUSE;
    event.mi.dx = 1;
    event.mi.dwFlags = MOUSEEVENTF_MOVE;
    event.mi.dwExtraInfo = legacyProbe;
    auto sent = SendInput(1, &event, sizeof(event));
    auto end = GetTickCount64() + 1000;
    while (sent && !observedProbe && GetTickCount64() < end) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        Sleep(1);
    }
    UnhookWindowsHookEx(hook);
    std::cout << std::hex << "Probe sent=" << legacyProbe << " observed=" << observedProbe << std::endl;
    if (!observedProbe)
        return 1;
    MouseSuppression protection;
    if (!protection.initialize(nullptr, WM_APP + 10))
        return 2;
    for (int i = 0; i < 3; ++i) {
        std::wstring error;
        if (!protection.enable(GetForegroundWindow(), error)) {
            std::wcerr << error << std::endl;
            return 1;
        }
        protection.disable();
    }
    std::cout << "Production startup check passed three times." << std::endl;
    return 0;
}
} // namespace
int main(int argc, char **argv) {
    padTest = argc == 2 && std::string(argv[1]) == "--pad-strokes";
    if (argc == 2 && std::string(argv[1]) == "--probe-check")
        return probeCheck();
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW cls{};
    cls.lpfnWndProc = proc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"MousePenExternalTest";
    cls.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&cls);
    receiver =
        CreateWindowW(cls.lpszClassName, L"MousePen external integration test", WS_OVERLAPPEDWINDOW, 60,
                      60, 640, 480, nullptr, nullptr, cls.hInstance, nullptr);
    other = CreateWindowW(cls.lpszClassName, L"MousePen focus test", WS_OVERLAPPEDWINDOW, 100, 100, 640,
                          480, nullptr, nullptr, cls.hInstance, nullptr);
    ShowWindow(receiver, SW_SHOW);
    SetForegroundWindow(receiver);
    check(session.initialize(receiver, StopMessage, true), "hooks and watchdog initialized");
    SetTimer(receiver, 1, 50, nullptr);
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    std::cout << "Pen events " << down << '/' << moves << '/' << up << "; failures " << failures
              << std::endl;
    return failures ? 1 : 0;
}
