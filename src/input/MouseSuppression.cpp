#include "MouseSuppression.h"
namespace mp {
bool MouseSuppression::probe() const {
    INPUT event{};
    event.type = INPUT_MOUSE;
    event.mi.dwFlags = MOUSEEVENTF_MOVE;
    event.mi.dx = 1;
    event.mi.dwExtraInfo = probeTag_;
    return SendInput(1, &event, sizeof(event)) == 1;
}
bool MouseSuppression::initialize(HWND notify, UINT stopMessage, bool testMode) {
    notify_ = notify;
    stopMessage_ = stopMessage;
    testMode_ = testMode;
    ready_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    probeAck_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    // The callback can receive only the low DWORD of dwExtraInfo.
    probeTag_ = ProbeTag ^ (GetCurrentProcessId() * 2654435761u);
    if (!ready_ || !probeAck_)
        return false;
    thread_ = std::thread([this] { run(); });
    return WaitForSingleObject(ready_, 5000) == WAIT_OBJECT_0 && readyOk_;
}
void MouseSuppression::run() {
    instance_ = this;
    threadId_ = GetCurrentThreadId();
    MSG message{};
    PeekMessageW(&message, nullptr, 0, 0, PM_NOREMOVE);
    mouse_ = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, GetModuleHandleW(nullptr), 0);
    keyboard_ = SetWindowsHookExW(WH_KEYBOARD_LL, keyProc, GetModuleHandleW(nullptr), 0);
    probeSeen_ = GetTickCount64();
    readyOk_ = mouse_ && keyboard_;
    SetEvent(ready_);
    if (readyOk_) {
        UINT_PTR timer = SetTimer(nullptr, 0, 100, nullptr);
        while (GetMessageW(&message, nullptr, 0, 0) > 0) {
            if (message.message == WM_TIMER) {
                if (active_ && (!shouldSuppressMouse(true, false, GetForegroundWindow() == target_,
                                                     GetTickCount64(), heartbeat_) ||
                                !healthy())) {
                    disable();
                    PostMessageW(notify_, stopMessage_, 0, 0);
                }
                // Tagged one-count probes are consumed by our hook before reaching apps.
                // Zero-distance moves may be optimized away by Windows.
                if (active_ && healthy())
                    probe();
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        KillTimer(nullptr, timer);
    }
    disable();
    if (mouse_)
        UnhookWindowsHookEx(mouse_);
    if (keyboard_)
        UnhookWindowsHookEx(keyboard_);
    mouse_ = keyboard_ = nullptr;
    readyOk_ = false;
    instance_ = nullptr;
}
bool MouseSuppression::enable(HWND target, std::wstring &error) {
    if (!readyOk_) {
        error = L"Windows could not install MousePen's input hooks.";
        return false;
    }
    if (!IsWindow(target) || GetForegroundWindow() != target) {
        error = L"The drawing window lost focus. Select it and choose the corners again.";
        return false;
    }
    probeSeen_ = 0;
    ResetEvent(probeAck_);
    if (!probe()) {
        error = L"Windows declined the mouse startup check.";
        return false;
    }
    if (WaitForSingleObject(probeAck_, 500) != WAIT_OBJECT_0 || !healthy()) {
        error = L"MousePen did not receive its mouse startup marker.";
        return false;
    }
    if (GetForegroundWindow() != target) {
        error = L"The drawing window changed during startup. Select it and choose the corners again.";
        return false;
    }
    target_ = target;
    heartbeat();
    active_ = true;
    return true;
}
void MouseSuppression::shutdown() {
    disable();
    if (threadId_)
        PostThreadMessageW(threadId_, WM_QUIT, 0, 0);
    if (thread_.joinable())
        thread_.join();
    threadId_ = 0;
    if (ready_) {
        CloseHandle(ready_);
        ready_ = nullptr;
    }
    if (probeAck_) {
        CloseHandle(probeAck_);
        probeAck_ = nullptr;
    }
}
LRESULT CALLBACK MouseSuppression::mouseProc(int code, WPARAM message, LPARAM param) {
    auto self = instance_;
    if (code == HC_ACTION && self) {
        auto info = reinterpret_cast<const MSLLHOOKSTRUCT *>(param);
        if ((info->flags & LLMHF_INJECTED) && DWORD(info->dwExtraInfo) == self->probeTag_) {
            self->probeSeen_ = GetTickCount64();
            SetEvent(self->probeAck_);
            return 1;
        }
        bool injected =
            (info->flags & LLMHF_INJECTED) != 0 || (info->dwExtraInfo & 0xFFFFFF00) == 0xFF515700;
        if (self->testMode_ && info->dwExtraInfo == TestTag)
            injected = false;
        bool match = GetForegroundWindow() == self->target_.load();
        if (shouldSuppressMouse(self->active_, injected, match, GetTickCount64(), self->heartbeat_)) {
            ++self->blocked_;
            return 1;
        }
        if (self->active_ && !match) {
            self->disable();
            PostMessageW(self->notify_, self->stopMessage_, 0, 0);
        }
    }
    return CallNextHookEx(nullptr, code, message, param);
}
LRESULT CALLBACK MouseSuppression::keyProc(int code, WPARAM message, LPARAM param) {
    auto self = instance_;
    if (code == HC_ACTION && self && self->active_) {
        auto info = reinterpret_cast<const KBDLLHOOKSTRUCT *>(param);
        if (info->vkCode == VK_ESCAPE && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)) {
            self->disable();
            PostMessageW(self->notify_, self->stopMessage_, 1, 0);
            return 1;
        }
    }
    return CallNextHookEx(nullptr, code, message, param);
}
} // namespace mp
