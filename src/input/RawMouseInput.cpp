#include "RawMouseInput.h"
#include "output/MouseDragOutput.h"
namespace mp {
double RawMouseInput::now() {
    static const double frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return double(f.QuadPart);
    }();
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return double(t.QuadPart) / frequency;
}
bool RawMouseInput::start(std::function<void(const Sample &)> sample, std::function<void(int)> fault) {
    onSample_ = std::move(sample);
    onFault_ = std::move(fault);
    wake_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    ready_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!wake_ || !ready_) {
        error_ = GetLastError();
        stop();
        return false;
    }
    running_ = true;
    consumer_ = std::thread([this] { consumeLoop(); });
    receiver_ = std::thread([this] { receiveLoop(); });
    DWORD wait = WaitForSingleObject(ready_, 5000);
    if (wait != WAIT_OBJECT_0 || error_) {
        stop();
        return false;
    }
    return true;
}
void RawMouseInput::stop() {
    running_ = false;
    if (auto w = window_.load())
        PostMessageW(w, WM_CLOSE, 0, 0);
    if (wake_)
        SetEvent(wake_);
    if (receiver_.joinable())
        receiver_.join();
    if (consumer_.joinable())
        consumer_.join();
    if (wake_) {
        CloseHandle(wake_);
        wake_ = nullptr;
    }
    if (ready_) {
        CloseHandle(ready_);
        ready_ = nullptr;
    }
}
void RawMouseInput::receiveLoop() {
    WNDCLASSW cls{};
    cls.lpfnWndProc = proc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"MousePenRawInput";
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        error_ = GetLastError();
        SetEvent(ready_);
        return;
    }
    HWND w = CreateWindowExW(0, cls.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                             cls.hInstance, this);
    window_ = w;
    RAWINPUTDEVICE device{1, 2, RIDEV_INPUTSINK | RIDEV_DEVNOTIFY, w};
    if (!w || !RegisterRawInputDevices(&device, 1, sizeof(device))) {
        error_ = GetLastError();
        SetEvent(ready_);
        if (w)
            DestroyWindow(w);
        window_ = nullptr;
        return;
    }
    SetEvent(ready_);
    MSG msg{};
    while (running_ && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    device.dwFlags = RIDEV_REMOVE;
    device.hwndTarget = nullptr;
    RegisterRawInputDevices(&device, 1, sizeof(device));
    if (IsWindow(w))
        DestroyWindow(w);
    window_ = nullptr;
}
void RawMouseInput::consumeLoop() {
    while (running_) {
        WaitForSingleObject(wake_, 100);
        int fault = fault_.exchange(0);
        if (queue_.takeOverflow())
            fault = 1;
        if (fault) {
            queue_.reset();
            onFault_(fault);
        }
        while (running_) {
            // Check cancellation barriers between samples, including during a long drain.
            if (fault_.load() || queue_.takeOverflow()) {
                queue_.reset();
                onFault_(1);
                fault_ = 0;
                break;
            }
            auto s = queue_.pop();
            if (!s)
                break;
            onSample_(*s);
        }
    }
}
LRESULT CALLBACK RawMouseInput::proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    auto self = reinterpret_cast<RawMouseInput *>(GetWindowLongPtrW(w, GWLP_USERDATA));
    if (m == WM_NCCREATE) {
        self = static_cast<RawMouseInput *>(reinterpret_cast<CREATESTRUCTW *>(lp)->lpCreateParams);
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(w, m, wp, lp);
    if (m == WM_INPUT) {
        RAWINPUT raw{};
        UINT size = sizeof(raw);
        UINT n = GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &raw, &size,
                                 sizeof(RAWINPUTHEADER));
        if (n == UINT(-1)) {
            self->error_ = GetLastError();
            self->fault_ = 3;
            SetEvent(self->wake_);
        } else if (n >= sizeof(RAWINPUTHEADER) && raw.header.dwType == RIM_TYPEMOUSE &&
                   raw.header.hDevice && raw.data.mouse.ulExtraInformation!=MouseDragOutput::tag) {
            const auto &r = raw.data.mouse;
            Sample s{{double(r.lLastX), double(r.lLastY)},
                     now(),
                     ++self->sequence_,
                     reinterpret_cast<uint64_t>(raw.header.hDevice),
                     0,
                     (r.usFlags & MOUSE_MOVE_ABSOLUTE) != 0};
            if (r.usButtonFlags & RI_MOUSE_LEFT_BUTTON_DOWN)
                s.buttons |= LeftDown;
            if (r.usButtonFlags & RI_MOUSE_LEFT_BUTTON_UP)
                s.buttons |= LeftUp;
            if (r.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_DOWN)
                s.buttons |= RightDown;
            if (r.usButtonFlags & RI_MOUSE_RIGHT_BUTTON_UP)
                s.buttons |= RightUp;
            self->queue_.push(s);
            SetEvent(self->wake_);
        }
        // Foreground WM_INPUT cleanup is owned by DefWindowProc.
        return DefWindowProcW(w, m, wp, lp);
    }
    if (m == WM_INPUT_DEVICE_CHANGE && wp == GIDC_REMOVAL) {
        self->fault_ = 2;
        SetEvent(self->wake_);
        return 0;
    }
    if (m == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}
} // namespace mp
